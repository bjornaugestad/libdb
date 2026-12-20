#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1998, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lockreq.h"
#include "dbinc/db_heap_rid.h"
#include "dbinc/db_retok.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/hash.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"
#include "dbinc/db_am.h"

static int __db_secondary_get(struct db *, DB_TXN *, struct db_dbt *, struct db_dbt *, uint32_t);
static int __dbc_set_priority(DBC *, DB_CACHE_PRIORITY);
static int __dbc_get_priority(DBC *, DB_CACHE_PRIORITY *);

/*
 *	RFC 0015 M5: may the cursor-create path skip dbp->mutex and
 *	__txn_record_fname when a lock-free scan shows this txn already
 *	recorded this logged handle?
 *
 *	On by default.  __txn_record_fname is called under dbp->mutex for every
 *	cursor a transaction opens on a logged handle, but it is a no-op (an
 *	early return) once the txn has recorded that handle -- so the 2nd and
 *	later cursors took the per-handle mutex, contended by every thread
 *	using the handle, only to do nothing (T-4).  M5 does the dedup scan
 *	lock-free first and skips the mutex when it hits.  DB_NO_FNAME_CACHE
 *	restores the always-lock behaviour so the A/B runs on ONE binary with
 *	only a runtime switch varying (the DB_NO_OPTREAD precedent).  Cached in
 *	a process-local static: a pure performance choice with no
 *	region-visible consequence.
 */
static int __db_fname_cache(void)
{
    static int cached = -1;

    if (cached == -1)
        cached = getenv("DB_NO_FNAME_CACHE") != NULL ? 0 : 1;
    return cached;
}

/*
 *	Return the cursor-queue partition index for the calling thread.
 *
 *	Derived from the thread id (not the process id, and not the optional
 *	DB_THREAD_INFO block) -- see DB_CURSOR_PART_PICK in db_am.h for why.
 */
uint32_t __db_cursor_part(struct db *dbp)
{
    pid_t pid;

    db_threadid_t tid = 0;
    dbp->dbenv->thread_id(dbp->dbenv, &pid, &tid);

    /*
     * A db_threadid_t is a scalar (typically pthread_t, i.e. an address):
     * hash it directly.
     */
    return (DB_CURSOR_PART_HASH(tid));
}

/*
 *	Return 1 if any cursor-queue partition of this handle has an active
 *	cursor, else 0.  Used by the (non-hot) paths that must check for
 *	open cursors across all partitions.
 */
int __db_cq_active_any(struct db *dbp)
{
    uint32_t i;

    for (i = 0; i < DB_CURSOR_NPART; i++)
        if (cq_active_first(&dbp->cq_parts[i].active_queue) != NULL)
            return 1;
    return 0;
}

/*
 *	Internal routine to create a cursor.
 */
int __db_cursor_int(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, DBTYPE dbtype, db_pgno_t root,
    int flags, DB_LOCKER *locker, DBC **dbcp)
{
    DBC *dbc;
    DBC_INTERNAL *cp;
    struct db_lockreq req;
    db_threadid_t tid;
    int allocated, envlid, ret;
    pid_t pid;

    struct __env *env = dbp->env;
    allocated = envlid = 0;

    /* Pick this thread's cursor-queue partition. */
    uint32_t part = DB_CURSOR_PART_PICK(dbp, ip);
    struct __cq_part *cqp = &dbp->cq_parts[part];

    /*
     * If dbcp is non-NULL it is assumed to point to an area to initialize
     * as a cursor.
     *
     * Take one from the free list if it's available.  Take only the
     * right type.  With off page dups we may have different kinds
     * of cursors on the queue for a single database.
     */
#ifndef HAVE_NO_DB_REFCOUNT
    /*
     * If this DBP is being logged then refcount the log filename
     * relative to this transaction. We do this here under dbp->mutex,
     * which protects the refcount (the cursor queues have their own
     * per-partition mutexes).  We want to avoid calling the function if
     * the transaction handle has a shared parent locker or we are
     * duplicating a cursor.  This includes the case of creating an off
     * page duplicate cursor.  If we knew this cursor will not be used in
     * an update, we could avoid this, but we don't have that information.
     */
    if (txn_is_real(txn) && !flags_isset(flags, DBC_OPD | DBC_DUPLICATE) && !f_isset(dbp->flags, DB_AM_RECOVER) &&
        dbp->log_filename != NULL && !IS_REP_CLIENT(env) &&
        !(__db_fname_cache() && __txn_fname_recorded(env, txn, dbp->log_filename))) {
        if ((dbp->mutex) != MUTEX_INVALID && mutex_lock(env, dbp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        ret = __txn_record_fname(env, txn, dbp->log_filename);
        if ((dbp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbp->mutex) != 0)
            return DB_RUNRECOVERY;
        if (ret != 0)
            return ret;
    }
#endif

    CQ_LOCK(env, cqp);
    for (dbc = cq_free_first(&cqp->free_queue); dbc != NULL;
         dbc = cursorq_next(dbc)) {
        if (dbtype == dbc->dbtype) {
            cq_free_remove(&cqp->free_queue, dbc);
            f_clear(&dbc->flags, ~DBC_OWN_LID);
            break;
        }
    }
    CQ_UNLOCK(env, cqp);

    if (dbc == NULL) {
        dbc = calloc(1, sizeof(DBC));
        ret = 0;
        if (dbc == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(DBC)));
            return ret;
        }
        allocated = 1;
        dbc->flags = 0;
        dbc->part = part;

        dbc->dbp = dbp;
        dbc->dbenv = dbp->dbenv;
        dbc->env = dbp->env;

        /* Set up locking information. */
        if (env_locking_on(env)) {
            /*
             * If we are not threaded, we share a locker ID among
             * all cursors opened in the environment handle,
             * allocating one if this is the first cursor.
             *
             * This relies on the fact that non-threaded struct db handles
             * always have non-threaded environment handles, since
             * we set DB_THREAD on struct db handles created with threaded
             * environment handles.
             */
            if (!DB_IS_THREADED(dbp)) {
                if (env->env_lref == NULL) {
                    if ((ret = __lock_id(env, NULL, &env->env_lref)) != 0)
                        goto err;
                    envlid = 1;
                }
                dbc->lref = env->env_lref;
            }

            /*
             * In CDB, secondary indices should share a lock file
             * ID with the primary;  otherwise we're susceptible
             * to deadlocks.  We also use __db_cursor_int rather
             * than __db_cursor to create secondary update cursors
             * in c_put and c_del; these won't acquire a new lock.
             *
             * !!!
             * Since this is in the one-time cursor allocation
             * code, we need to be sure to destroy, not just
             * close, all cursors in the secondary when we
             * associate.
             */
            if (env_cdb_locking(env) && f_isset(dbp->flags, DB_AM_SECONDARY))
                memcpy(dbc->lock.fileid, dbp->s_primary->fileid, DB_FILE_ID_LEN);
            else
                memcpy(dbc->lock.fileid, dbp->fileid, DB_FILE_ID_LEN);

            if (env_cdb_locking(env)) {
                if (f_isset((env->env_dbenv)->flags, DB_ENV_CDB_ALLDB)) {
                    /*
                     * If we are doing a single lock per
                     * environment, set up the global
                     * lock object just like we do to
                     * single thread creates.
                     */
                    DB_ASSERT(env, sizeof(db_pgno_t) == sizeof(uint32_t));
                    dbc->lock_dbt.size = sizeof(uint32_t);
                    dbc->lock_dbt.data = &dbc->lock.pgno;
                    dbc->lock.pgno = 0;
                } else {
                    dbc->lock_dbt.size = DB_FILE_ID_LEN;
                    dbc->lock_dbt.data = dbc->lock.fileid;
                }
            } else {
                dbc->lock.type = DB_PAGE_LOCK;
                dbc->lock_dbt.size = sizeof(dbc->lock);
                dbc->lock_dbt.data = &dbc->lock;
            }
        }
        /* Init the DBC internal structure. */
#ifdef HAVE_PARTITION
        if (DB_IS_PARTITIONED(dbp)) {
            ret = __partc_init(dbc);
            if (ret != 0)
                goto err;
        } else
#endif
            switch (dbtype) {
            case DB_BTREE:
            case DB_RECNO:
                if ((ret = __bamc_init(dbc, dbtype)) != 0)
                    goto err;
                break;
            case DB_HASH:
                if ((ret = __hamc_init(dbc)) != 0)
                    goto err;
                break;
            case DB_HEAP:
                if ((ret = __heapc_init(dbc)) != 0)
                    goto err;
                break;
            case DB_QUEUE:
                if ((ret = __qamc_init(dbc)) != 0)
                    goto err;
                break;
            case DB_UNKNOWN:
            default:
                ret = __db_unknown_type(env, "struct db->cursor", dbtype);
                goto err;
            }

        cp = dbc->internal;
    }

    /* Refresh the DBC structure. */
    dbc->dbtype = dbtype;
    reset_ret_mem(dbc);
    dbc->set_priority = __dbc_set_priority;
    dbc->get_priority = __dbc_get_priority;
    dbc->priority = dbp->priority;
    dbc->txn_cursors.tqe_next = NULL;
    dbc->txn_cursors.tqe_prev = NULL;

    /*
     * If the struct db handle is not threaded, there is one locker ID for the
     * whole environment.  There should only one family transaction active
     * as well.  This doesn't apply to CDS group transactions, where the
     * cursor can simply use the transaction's locker directly.
     */
    if (!env_cdb_locking(env) && txn != NULL && f_isset(txn->flags, TXN_FAMILY) &&
        (f_isset(dbc->flags, DBC_OWN_LID) || dbc->lref == NULL || envlid)) {
        if (env_locking_on(env)) {
            if (dbc->lref == NULL) {
                if ((ret = __lock_id(env, NULL, &dbc->lref)) != 0)
                    goto err;
                f_set(&dbc->flags, DBC_OWN_LID);
            }
            ret = __lock_addfamilylocker(env, txn->txnid, dbc->lref->id, 1);
            if (ret != 0)
                goto err;
        }
        f_set(&dbc->flags, DBC_FAMILY);
        txn = NULL;
    }

    if ((dbc->txn = txn) != NULL)
        dbc->locker = txn->locker;
    else if (env_locking_on(env)) {
        /*
         * There are certain cases in which we want to create a
         * new cursor with a particular locker ID that is known
         * to be the same as (and thus not conflict with) an
         * open cursor.
         *
         * The most obvious case is cursor duplication;  when we
         * call DBC->dup or __dbc_idup, we want to use the original
         * cursor's locker ID.
         *
         * Another case is when updating secondary indices.  Standard
         * CDB locking would mean that we might block ourself:  we need
         * to open an update cursor in the secondary while an update
         * cursor in the primary is open, and when the secondary and
         * primary are subdatabases or we're using env-wide locking,
         * this is disastrous.
         *
         * In these cases, our caller will pass a nonzero locker
         * ID into this function.  Use this locker ID instead of
         * the default as the locker ID for our new cursor.
         */
        if (locker != NULL)
            dbc->locker = locker;
        else if (flags_isset(flags, DB_RECOVER))
            dbc->locker = NULL;
        else {
            if (dbc->lref == NULL) {
                if ((ret = __lock_id(env, NULL, &dbc->lref)) != 0)
                    goto err;
                f_set(&dbc->flags, DBC_OWN_LID);
            }
            /*
             * If we are threaded then we need to set the
             * proper thread id into the locker.
             */
            if (DB_IS_THREADED(dbp)) {
                env->env_dbenv->thread_id(env->env_dbenv, &pid, &tid);
                __lock_set_thread_id(dbc->lref, pid, tid);
            }
            dbc->locker = dbc->lref;
        }
    }

    /*
     * These fields change when we are used as a secondary index, so
     * if the struct db is a secondary, make sure they're set properly just
     * in case we opened some cursors before we were associated.
     *
     * __dbc_get is used by all access methods, so this should be safe.
     */
    if (f_isset(dbp->flags, DB_AM_SECONDARY))
        dbc->get = dbc->c_get = __dbc_secondary_get_pp;

    /*
     * Don't enable bulk for btrees with record numbering, since avoiding
     * a full search avoids taking write locks necessary to maintain
     * consistent numbering.
     */
    if (flags_isset(flags, DB_CURSOR_BULK) && dbtype == DB_BTREE && !f_isset(dbp->flags, DB_AM_RECNUM))
        f_set(&dbc->flags, DBC_BULK);
    if (flags_isset(flags, DB_CURSOR_TRANSIENT))
        f_set(&dbc->flags, DBC_TRANSIENT);
    if (flags_isset(flags, DBC_OPD))
        f_set(&dbc->flags, DBC_OPD);
    if (f_isset(dbp->flags, DB_AM_RECOVER) || flags_isset(flags, DB_RECOVER))
        f_set(&dbc->flags, DBC_RECOVER);
    if (f_isset(dbp->flags, DB_AM_COMPENSATE))
        f_set(&dbc->flags, DBC_DONTLOCK);
    /*
    * If this database is exclusive then the cursor
    * does not need to get locks.
    */
    if (f2_isset(dbp, DB2_AM_EXCL)) {
        f_set(&dbc->flags, DBC_DONTLOCK);
        if (txn_is_real(txn) && !flags_isset(flags, DBC_OPD | DBC_DUPLICATE)) {
            /*
             * Exclusive databases can only have one active
             * transaction at a time since there are no internal
             * locks to prevent one transaction from reading and
             * writing another's uncommitted changes.
             */
            if (dbp->cur_txn != NULL && dbp->cur_txn != txn) {
                __db_errx(env, DB_STR("0749", "Exclusive database handles can only have one active "
                                              "transaction at a time."));
                ret = EINVAL;
                goto err;
            }
            /* Do not trade a second time. */
            if (dbp->cur_txn != txn) {
                /* Trade the handle lock to the txn locker. */
                memset(&req, 0, sizeof(req));
                req.lock = dbp->handle_lock;
                req.op = DB_LOCK_TRADE;
                ret = __lock_vec(env, txn->locker, 0, &req, 1, 0);
                if (ret != 0)
                    goto err;
                dbp->cur_txn = txn;
                dbp->cur_locker = txn->locker;
                ret = __txn_lockevent(env, txn, dbp, &dbp->handle_lock, dbp->locker);
                if (ret != 0)
                    goto err;
            }
        }
    }
#ifdef HAVE_REPLICATION
    /*
     * If we are replicating from a down rev version then we must
     * use old locking protocols.
     */
    if (env_logging_on(env) &&
        ((LOG *)env->env_lg_handle->reginfo.primary)->persist.version < DB_LOGVERSION_LATCHING)
        f_set(&dbc->flags, DBC_DOWNREV);
#endif

    /* Refresh the DBC internal structure. */
    cp = dbc->internal;
    cp->opd = NULL;
    cp->pdbc = NULL;

    cp->indx = 0;
    cp->page = NULL;
    cp->pgno = PGNO_INVALID;
    cp->root = root;
    cp->stream_start_pgno = cp->stream_curr_pgno = PGNO_INVALID;
    cp->stream_off = 0;

    if (DB_IS_PARTITIONED(dbp)) {
        DBC_PART_REFRESH(dbc);
    } else
        switch (dbtype) {
        case DB_BTREE:
        case DB_RECNO:
            if ((ret = __bamc_refresh(dbc)) != 0)
                goto err;
            break;
        case DB_HEAP:
            if ((ret = __heapc_refresh(dbc)) != 0)
                goto err;
            break;
        case DB_HASH:
        case DB_QUEUE:
            break;
        case DB_UNKNOWN:
        default:
            ret = __db_unknown_type(env, "struct db->cursor", dbp->type);
            goto err;
        }

    /*
     * The transaction keeps track of how many cursors were opened within
     * it to catch application errors where the cursor isn't closed when
     * the transaction is resolved.
     */
    if (txn != NULL)
        ++txn->cursors;
    if (ip != NULL) {
        dbc->thread_info = ip;
#ifndef NDEBUG
        if (dbc->locker != NULL)
            ip->dbth_locker = R_OFFSET(&(env->env_lk_handle->reginfo), dbc->locker);
        else
            ip->dbth_locker = INVALID_ROFF;
#endif
    } else if (txn != NULL)
        dbc->thread_info = txn->thread_info;
    else {
        int enter_ret = env_enter(env, &dbc->thread_info);
        if (enter_ret != 0)
            return enter_ret;
    }

    CQ_LOCK(env, cqp);
    cq_active_insert_tail(&cqp->active_queue, dbc);
    f_set(&dbc->flags, DBC_ACTIVE);
    CQ_UNLOCK(env, cqp);

    *dbcp = dbc;
    return 0;

err:
    if (allocated)
        free(dbc);
    return ret;
}

/*
 *	Store a key/data pair.
 */
int __db_put(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    struct db_heap_rid rid;
    DBC *dbc;
    struct db_dbt tdata, tkey;
    void *bulk_kptr, *bulk_ptr;
    db_recno_t recno;
    int ret, t_ret;

    struct __env *env = dbp->env;

    /*
     * See the comment in __db_get() regarding DB_CURSOR_TRANSIENT.
     *
     * Note that the get in the DB_NOOVERWRITE case is safe to do with this
     * flag set;  if it errors in any way other than DB_NOTFOUND, we're
     * going to close the cursor without doing anything else, and if it
     * returns DB_NOTFOUND then it's safe to do a c_put(DB_KEYLAST) even if
     * an access method moved the cursor, since that's not
     * position-dependent.
     */
    uint32_t cursor_flags = DB_WRITELOCK;
    if (flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY))
        cursor_flags |= DB_CURSOR_BULK;
    else
        cursor_flags |= DB_CURSOR_TRANSIENT;
    ret = __db_cursor(dbp, ip, txn, &dbc, cursor_flags);
    if (ret != 0)
        return ret;

    DEBUG_LWRITE(dbc, txn, "struct db->put", key, data, flags);

    set_ret_mem_db(dbc, dbp);

    if (flags == DB_APPEND && !DB_IS_PRIMARY(dbp)) {
        /*
         * If there is an append callback, the value stored in
         * data->data may be replaced and then freed.  To avoid
         * passing a freed pointer back to the user, just operate
         * on a copy of the data struct db_dbt.
         */
        tdata = *data;

        /*
         * Append isn't a normal put operation;  call the appropriate
         * access method's append function.
         */
        switch (dbp->type) {
        case DB_HEAP:
            if ((ret = __heap_append(dbc, key, &tdata)) != 0)
                goto err;
            break;
        case DB_QUEUE:
            if ((ret = __qam_append(dbc, key, &tdata)) != 0)
                goto err;
            break;
        case DB_RECNO:
            if ((ret = __ram_append(dbc, key, &tdata)) != 0)
                goto err;
            break;
        case DB_BTREE:
        case DB_HASH:
        case DB_UNKNOWN:
        default:
            /* The interface should prevent this. */
            DB_ASSERT(env, dbp->type == DB_QUEUE || dbp->type == DB_RECNO);

            ret = __db_ferr(env, "struct db->put", 0);
            goto err;
        }

        /*
         * The append callback, if one exists, may have allocated
         * a new tdata.data buffer.  If so, free it.
         */
        dbt_free_if_needed(&tdata);

        /* No need for a cursor put;  we're done. */
#ifdef HAVE_COMPRESSION
    } else if (DB_IS_COMPRESSED(dbp) && !f_isset(dbp->flags, DB_AM_SECONDARY) && !DB_IS_PRIMARY(dbp) &&
               LIST_FIRST(&dbp->f_primaries) == NULL) {
        ret = __dbc_put(dbc, key, data, flags);
#endif
    } else if (flags_isset(flags, DB_MULTIPLE)) {
        ret = 0;
        memset(&tkey, 0, sizeof(tkey));
        if (dbp->type == DB_QUEUE || dbp->type == DB_RECNO) {
            tkey.data = &recno;
            tkey.size = sizeof(recno);
        }
        memset(&tdata, 0, sizeof(tdata));
        bulk_kptr = db_multiple_init(key);
        bulk_ptr = db_multiple_init(data);
        key->doff = 0;
        while (ret == 0) {
            if (dbp->type == DB_QUEUE || dbp->type == DB_RECNO)
                db_multiple_recno_next(&bulk_kptr, key, &recno, &tdata.data, &tdata.size);
            else
                db_multiple_next(&bulk_kptr, key, &tkey.data, &tkey.size);
            db_multiple_next(&bulk_ptr, data, &tdata.data, &tdata.size);
            if (bulk_kptr == NULL || bulk_ptr == NULL)
                break;
            if (dbp->type == DB_HEAP) {
                memcpy(&rid, tkey.data, sizeof(struct db_heap_rid));
                tkey.data = &rid;
            }
            ret = __dbc_put(dbc, &tkey, &tdata, flags_isset(flags, DB_OPFLAGS_MASK));
            if (ret == 0)
                ++key->doff;
        }
    } else if (flags_isset(flags, DB_MULTIPLE_KEY)) {
        ret = 0;
        memset(&tkey, 0, sizeof(tkey));
        if (dbp->type == DB_QUEUE || dbp->type == DB_RECNO) {
            tkey.data = &recno;
            tkey.size = sizeof(recno);
        }
        memset(&tdata, 0, sizeof(tdata));
        bulk_ptr = db_multiple_init(key);
        while (ret == 0) {
            if (dbp->type == DB_QUEUE || dbp->type == DB_RECNO)
                db_multiple_recno_next(&bulk_ptr, key, &recno, &tdata.data, &tdata.size);
            else
                db_multiple_key_next(&bulk_ptr, key, &tkey.data, &tkey.size, &tdata.data, &tdata.size);
            if (bulk_ptr == NULL)
                break;
            if (dbp->type == DB_HEAP) {
                memcpy(&rid, tkey.data, sizeof(struct db_heap_rid));
                tkey.data = &rid;
            }
            ret = __dbc_put(dbc, &tkey, &tdata, flags_isset(flags, DB_OPFLAGS_MASK));
            if (ret == 0)
                ++key->doff;
        }
    } else
        ret = __dbc_put(dbc, key, data, flags);

err: /* Close the cursor. */
    if (!db_retok_dbput(ret))
        f_set(&dbc->flags, DBC_ERROR);
    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Delete the items referenced by a key.
 */
int __db_del( struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, struct db_dbt *key, uint32_t flags)
{
    struct db_heap_rid rid;
    DBC *dbc;
    struct db_dbt data, tkey;
    void *bulk_ptr;
    db_recno_t recno;
    uint32_t cursor_flags, f_init, f_next;
    int ret, t_ret;

    /* Allocate a cursor. */
    cursor_flags = DB_WRITELOCK;
    if (flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY))
        cursor_flags |= DB_CURSOR_BULK;
    ret = __db_cursor(dbp, ip, txn, &dbc, cursor_flags);
    if (ret != 0)
        return ret;

    DEBUG_LWRITE(dbc, txn, "struct db->del", key, NULL, flags);

#ifdef HAVE_COMPRESSION
    if (DB_IS_COMPRESSED(dbp) && !f_isset(dbp->flags, DB_AM_SECONDARY) && !DB_IS_PRIMARY(dbp) &&
        LIST_FIRST(&dbp->f_primaries) == NULL) {
        f_set(&dbc->flags, DBC_TRANSIENT);
        ret = __dbc_bulk_del(dbc, key, flags);
        goto err;
    }
#endif

    /*
     * Walk a cursor through the key/data pairs, deleting as we go.  Set
     * the DB_DBT_USERMEM flag, as this might be a threaded application
     * and the flags checking will catch us.  We don't actually want the
     * keys or data, set DB_DBT_ISSET.  We rely on __dbc_get to clear
     * this.
     */
    memset(&data, 0, sizeof(data));
    f_set(&(&data)->flags, DB_DBT_USERMEM);
    tkey = *key;

    f_init = flags_isset(flags, DB_MULTIPLE_KEY) ? DB_GET_BOTH : DB_SET;
    f_next = DB_NEXT_DUP;

    /*
     * If locking (and we haven't already acquired CDB locks), set the
     * read-modify-write flag.
     */
    if (STD_LOCKING(dbc)) {
        f_init |= DB_RMW;
        f_next |= DB_RMW;
    }

    if (flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY)) {
        if (dbp->type == DB_QUEUE || dbp->type == DB_RECNO) {
            memset(&tkey, 0, sizeof(tkey));
            tkey.data = &recno;
            tkey.size = sizeof(recno);
        }
        bulk_ptr = db_multiple_init(key);
        /* We return the number of keys deleted in doff. */
        key->doff = 0;
bulk_next:
        if (dbp->type == DB_QUEUE || dbp->type == DB_RECNO)
            db_multiple_recno_next(&bulk_ptr, key, &recno, &data.data, &data.size);
        else if (flags_isset(flags, DB_MULTIPLE))
            db_multiple_next(&bulk_ptr, key, &tkey.data, &tkey.size);
        else
            db_multiple_key_next(&bulk_ptr, key, &tkey.data, &tkey.size, &data.data, &data.size);
        if (bulk_ptr == NULL)
            goto err;
        if (dbp->type == DB_HEAP) {
            memcpy(&rid, tkey.data, sizeof(struct db_heap_rid));
            tkey.data = &rid;
        }
    }

    /* We're not interested in the data -- do not return it. */
    f_set(&(&tkey)->flags, DB_DBT_ISSET);
    f_set(&(&data)->flags, DB_DBT_ISSET);

    /*
     * Optimize the simple cases.  For all AMs if we don't have secondaries
     * and are not a secondary and we aren't a foreign database and there
     * are no dups then we can avoid a bunch of overhead.  For queue we
     * don't need to fetch the record since we delete by direct calculation
     * from the record number.
     *
     * Hash permits an optimization in struct db->del: since on-page duplicates are
     * stored in a single HKEYDATA structure, it's possible to delete an
     * entire set of them at once, and as the HKEYDATA has to be rebuilt
     * and re-put each time it changes, this is much faster than deleting
     * the duplicates one by one.  Thus, if not pointing at an off-page
     * duplicate set, and we're not using secondary indices (in which case
     * we'd have to examine the items one by one anyway), let hash do this
     * "quick delete".
     *
     * !!!
     * Note that this is the only application-executed delete call in
     * Berkeley struct db that does not go through the __dbc_del function.
     * If anything other than the delete itself (like a secondary index
     * update) has to happen there in a particular situation, the
     * conditions here should be modified not to use these optimizations.
     * The ordinary AM-independent alternative will work just fine;
     * it'll just be slower.
     */
    if (!f_isset(dbp->flags, DB_AM_SECONDARY) && !DB_IS_PRIMARY(dbp) &&
        LIST_FIRST(&dbp->f_primaries) == NULL) {
#ifdef HAVE_QUEUE
        if (dbp->type == DB_QUEUE) {
            ret = __qam_delete(dbc, &tkey, flags);
            goto next;
        }
#endif

        /* Fetch the first record. */
        ret = __dbc_get(dbc, &tkey, &data, f_init);
        if (ret != 0)
            goto err;

#ifdef HAVE_HASH
        /*
         * Hash "quick delete" removes all on-page duplicates.  We
         * can't do that if deleting specific key/data pairs.
         */
        if (dbp->type == DB_HASH && !flags_isset(flags, DB_MULTIPLE_KEY)) {
            DBC *sdbc = dbc;
#ifdef HAVE_PARTITION
            if (f_isset(dbc->flags, DBC_PARTITIONED))
                sdbc = ((PART_CURSOR *)dbc->internal)->sub_cursor;
#endif
            if (sdbc->internal->opd == NULL) {
                ret = __ham_quick_delete(sdbc);
                goto next;
            }
        }
#endif

        if (!f_isset(dbp->flags, DB_AM_DUP)) {
            ret = dbc->am_del(dbc, 0);
            goto next;
        }
    } else if ((ret = __dbc_get(dbc, &tkey, &data, f_init)) != 0)
        goto err;

    /* Walk through the set of key/data pairs, deleting as we go. */
    for (;;) {
        ret = __dbc_del(dbc, flags);
        if (ret != 0)
            break;
        /*
         * With DB_MULTIPLE_KEY, the application has specified the
         * exact records they want deleted.  We don't need to walk
         * through a set of duplicates.
         */
        if (flags_isset(flags, DB_MULTIPLE_KEY))
            break;

        f_set(&(&tkey)->flags, DB_DBT_ISSET);
        f_set(&(&data)->flags, DB_DBT_ISSET);
        ret = __dbc_get(dbc, &tkey, &data, f_next);
        if (ret != 0) {
            if (ret == DB_NOTFOUND)
                ret = 0;
            break;
        }
    }

next:
    if (ret == 0 && flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY)) {
        ++key->doff;
        goto bulk_next;
    }
err: /* Discard the cursor. */
    if (!db_retok_key_op(ret))
        f_set(&dbc->flags, DBC_ERROR);
    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Flush the database cache.
 */
int __db_sync(struct db *dbp)
{
    int ret, t_ret;

    ret = 0;

    /* If the database was read-only, we're done. */
    if (f_isset(dbp->flags, DB_AM_RDONLY))
        return 0;

    /* If it's a Recno tree, write the backing source text file. */
    if (dbp->type == DB_RECNO)
        ret = __ram_writeback(dbp);

    /* If the database was never backed by a database file, we're done. */
    if (f_isset(dbp->flags, DB_AM_INMEM))
        return ret;
#ifdef HAVE_PARTITION
    if (DB_IS_PARTITIONED(dbp))
        ret = __partition_sync(dbp);
    else
#endif
        if (dbp->type == DB_QUEUE)
        ret = __qam_sync(dbp);
    else
        /* Flush any dirty pages from the cache to the backing file. */
        if ((t_ret = __memp_fsync(dbp->mpf)) != 0 && ret == 0)
            ret = t_ret;

    return ret;
}

/*
 *	Associate another database as a secondary index to this one.
 */
int __db_associate(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, struct db *sdbp,
    int (*callback)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *), uint32_t flags)
{
    DBC *pdbc, *sdbc;
    struct db_dbt key, data, skey, *tskeyp;
    int build, ret, t_ret;

    struct __env *env = dbp->env;
    pdbc = sdbc = NULL;
    ret = 0;

    memset(&skey, 0, sizeof(struct db_dbt));
    uint32_t nskey = 0;
    tskeyp = NULL;

    /*
     * Check to see if the secondary is empty -- and thus if we should
     * build it -- before we link it in and risk making it show up in other
     * threads.  Do this first so that the databases remain unassociated on
     * error.
     */
    build = 0;
    if (flags_isset(flags, DB_CREATE)) {
        fld_set(&(sdbp->s_assoc_flags), DB_ASSOC_CREATE);

        ret = __db_cursor(sdbp, ip, txn, &sdbc, 0);
        if (ret != 0)
            goto err;

        /*
         * We don't care about key or data;  we're just doing
         * an existence check.
         */
        memset(&key, 0, sizeof(struct db_dbt));
        memset(&data, 0, sizeof(struct db_dbt));
        f_set(&(&key)->flags, DB_DBT_PARTIAL | DB_DBT_USERMEM);
        f_set(&(&data)->flags, DB_DBT_PARTIAL | DB_DBT_USERMEM);
        if ((ret = __dbc_get(sdbc, &key, &data, (STD_LOCKING(sdbc) ? DB_RMW : 0) | DB_FIRST)) ==
            DB_NOTFOUND) {
            build = 1;
            ret = 0;
        }

        if (ret != 0)
            f_set(&sdbc->flags, DBC_ERROR);
        if ((t_ret = __dbc_close(sdbc)) != 0 && ret == 0)
            ret = t_ret;

        /* Reset for later error check. */
        sdbc = NULL;

        if (ret != 0)
            goto err;
    }

    /*
     * Set up the database handle as a secondary.
     */
    sdbp->s_callback = callback;
    sdbp->s_primary = dbp;

    sdbp->stored_get = sdbp->get;
    sdbp->get = __db_secondary_get;

    sdbp->stored_close = sdbp->close;
    sdbp->close = __db_secondary_close_pp;

    f_set(&sdbp->flags, DB_AM_SECONDARY);

    if (flags_isset(flags, DB_IMMUTABLE_KEY))
        fld_set(&(sdbp->s_assoc_flags), DB_ASSOC_IMMUTABLE_KEY);

    /*
     * Add the secondary to the list on the primary.  Do it here
     * so that we see any updates that occur while we're walking
     * the primary.
     */
    if ((dbp->mutex) != MUTEX_INVALID && mutex_lock(env, dbp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;

    /* See __db_s_next for an explanation of secondary refcounting. */
    DB_ASSERT(env, sdbp->s_refcnt == 0);
    sdbp->s_refcnt = 1;
    LIST_INSERT_HEAD(&dbp->s_secondaries, sdbp, s_links);
    if ((dbp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbp->mutex) != 0)
        return DB_RUNRECOVERY;

    if (build) {
        /*
         * We loop through the primary, putting each item we
         * find into the new secondary.
         *
         * If we're using CDB, opening these two cursors puts us
         * in a bit of a locking tangle:  CDB locks are done on the
         * primary, so that we stay deadlock-free, but that means
         * that updating the secondary while we have a read cursor
         * open on the primary will self-block.  To get around this,
         * we force the primary cursor to use the same locker ID
         * as the secondary, so they won't conflict.  This should
         * be harmless even if we're not using CDB.
         */
        if ((ret = __db_cursor(sdbp, ip, txn, &sdbc,
                               env_cdb_locking(sdbp->env) ? DB_WRITECURSOR : 0)) != 0)
            goto err;
        if ((ret = __db_cursor_int(dbp, ip, txn, dbp->type, PGNO_INVALID, 0, sdbc->locker,
                                   &pdbc)) != 0)
            goto err;

        /* Lock out other threads, now that we have a locker. */
        dbp->associate_locker = sdbc->locker;

        memset(&key, 0, sizeof(struct db_dbt));
        memset(&data, 0, sizeof(struct db_dbt));
        while ((ret = __dbc_get(pdbc, &key, &data, DB_NEXT)) == 0) {
            ret = callback(sdbp, &key, &data, &skey);
            if (ret != 0) {
                if (ret == DB_DONOTINDEX)
                    continue;
                goto err;
            }
            if (f_isset((&skey)->flags, DB_DBT_MULTIPLE)) {
#ifndef NDEBUG
                __db_check_skeyset(sdbp, &skey);
#endif
                nskey = skey.size;
                tskeyp = (struct db_dbt *)skey.data;
            } else {
                nskey = 1;
                tskeyp = &skey;
            }
            SWAP_IF_NEEDED(sdbp, &key);
            for (; nskey > 0; nskey--, tskeyp++) {
                if ((ret = __dbc_put(sdbc, tskeyp, &key, DB_UPDATE_SECONDARY)) != 0)
                    goto err;
                dbt_free_if_needed(tskeyp);
            }
            SWAP_IF_NEEDED(sdbp, &key);
            dbt_free_if_needed(&skey);
        }
        if (ret == DB_NOTFOUND)
            ret = 0;
    }

err:
    if (sdbc != NULL && (t_ret = __dbc_close(sdbc)) != 0 && ret == 0)
        ret = t_ret;

    if (pdbc != NULL && (t_ret = __dbc_close(pdbc)) != 0 && ret == 0)
        ret = t_ret;

    dbp->associate_locker = NULL;

    for (; nskey > 0; nskey--, tskeyp++)
        dbt_free_if_needed(tskeyp);
    dbt_free_if_needed(&skey);

    return ret;
}

/*
 *	This wrapper function for struct db->pget() is the struct db->get() function
 *	on a database which has been made into a secondary index.
 */
static int __db_secondary_get(struct db *sdbp, DB_TXN *txn, struct db_dbt *skey, struct db_dbt *data, uint32_t flags)
{
    DB_ASSERT(sdbp->env, f_isset(sdbp->flags, DB_AM_SECONDARY));
    return (__db_pget_pp(sdbp, txn, skey, NULL, data, flags));
}

/*
 *	Wrapper function for struct db->close() which we use on secondaries to
 *	manage refcounting and make sure we don't close them underneath
 *	a primary that is updating.
 */
int __db_secondary_close(struct db *sdbp, uint32_t flags)
{
    int doclose;

    /*
     * If the opening transaction is rolled back then the db handle
     * will have already been refreshed, we just need to call
     * __db_close to free the data.
     */
    if (!f_isset(sdbp->flags, DB_AM_OPEN_CALLED)) {
        doclose = 1;
        goto done;
    }
    doclose = 0;
    struct db *primary = sdbp->s_primary;
    struct __env *env = primary->env;

    if ((primary->mutex) != MUTEX_INVALID && mutex_lock(env, primary->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    /*
     * Check the refcount--if it was at 1 when we were called, no
     * thread is currently updating this secondary through the primary,
     * so it's safe to close it for real.
     *
     * If it's not safe to do the close now, we do nothing;  the
     * database will actually be closed when the refcount is decremented,
     * which can happen in either __db_s_next or __db_s_done.
     */
    DB_ASSERT(env, sdbp->s_refcnt != 0);
    if (--sdbp->s_refcnt == 0) {
        LIST_REMOVE(sdbp, s_links);
        /* We don't want to call close while the mutex is held. */
        doclose = 1;
    }
    if ((primary->mutex) != MUTEX_INVALID && mutex_unlock(env, primary->mutex) != 0)
        return DB_RUNRECOVERY;

    /*
     * sdbp->close is this function;  call the real one explicitly if
     * need be.
     */
done:
    return (doclose ? __db_close(sdbp, NULL, flags) : 0);
}

/*
 *	Associate this database (fdbp) as a foreign constraint to another
 *	database (pdbp).  That is, dbp's keys appear as foreign key values in
 *	pdbp.
 */
int __db_associate_foreign(struct db *fdbp, struct db *pdbp,
    int (*callback)(struct db *, const struct db_dbt *, struct db_dbt *, const struct db_dbt *, int *), uint32_t flags)
{
    DB_FOREIGN_INFO *f_info;

    struct __env *env = fdbp->env;
    int ret = 0;

    ret = __os_malloc(env, sizeof(DB_FOREIGN_INFO), &f_info);
    if (ret != 0) {
        return ret;
    }
    memset(f_info, 0, sizeof(DB_FOREIGN_INFO));

    f_info->dbp = pdbp;
    f_info->callback = callback;

    /*
     * It might be wise to filter this, but for now the flags only
     * set the delete action type.
     */
    fld_set(&(f_info->flags), flags);

    /*
     * Add f_info to the foreign database's list of primaries.  That is to
     * say, fdbp->f_primaries lists all databases for which fdbp is a
     * foreign constraint.
     */
    if ((fdbp->mutex) != MUTEX_INVALID && mutex_lock(env, fdbp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    LIST_INSERT_HEAD(&fdbp->f_primaries, f_info, f_links);
    if ((fdbp->mutex) != MUTEX_INVALID && mutex_unlock(env, fdbp->mutex) != 0)
        return DB_RUNRECOVERY;

    /*
    * Associate fdbp as pdbp's foreign db, for referential integrity
    * checks.  We don't allow the foreign db to be changed, because we
    * currently have no way of removing pdbp from the old foreign db's list
    * of primaries.
    */
    if (pdbp->s_foreign != NULL)
        return EINVAL;
    pdbp->s_foreign = fdbp;

    return ret;
}

static int __dbc_set_priority(DBC *dbc, DB_CACHE_PRIORITY priority)
{
    dbc->priority = priority;
    return 0;
}

static int __dbc_get_priority(DBC *dbc, DB_CACHE_PRIORITY *priority)
{
    if (dbc->priority == DB_PRIORITY_UNCHANGED)
        return (__memp_get_priority(dbc->dbp->mpf, priority));
    else
        *priority = dbc->priority;

    return 0;
}
