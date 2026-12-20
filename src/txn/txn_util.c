#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2001, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_lockreq.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"
#include "dbinc/db_am.h"

typedef struct __txn_event TXN_EVENT;
struct __txn_event {
    TXN_EVENT_T op;
    struct {
        struct __txn_event *tqe_next;
        struct __txn_event **tqe_prev;
    } links;
    union {
        struct {
            /* Delayed close. */
            struct db *dbp;
        } c;
        struct {
            /* Delayed remove. */
            char *name;
            uint8_t *fileid;
            int inmem;
        } r;
        struct {
            /* Lock event. */
            struct db_lock lock;
            DB_LOCKER *locker;
            struct db *dbp;
        } t;
    } u;
};

static TXN_EVENT *txn_events_first(const DB_TXN *txn)
{
    return txn->events.tqh_first;
}

static TXN_EVENT *txn_events_next(const TXN_EVENT *elem)
{
    return elem->links.tqe_next;
}

static void txn_events_insert_head(DB_TXN *txn, TXN_EVENT *elem)
{
    elem->links.tqe_next = txn->events.tqh_first;
    if (elem->links.tqe_next != NULL)
        txn->events.tqh_first->links.tqe_prev = &elem->links.tqe_next;
    else
        txn->events.tqh_last = &elem->links.tqe_next;
    txn->events.tqh_first = elem;
    elem->links.tqe_prev = &txn->events.tqh_first;
}

static void txn_events_insert_tail(DB_TXN *txn, TXN_EVENT *elem)
{
    elem->links.tqe_next = NULL;
    elem->links.tqe_prev = txn->events.tqh_last;
    *txn->events.tqh_last = elem;
    txn->events.tqh_last = &elem->links.tqe_next;
}

static void txn_events_remove(DB_TXN *txn, TXN_EVENT *elem)
{
    if (elem->links.tqe_next != NULL)
        elem->links.tqe_next->links.tqe_prev = elem->links.tqe_prev;
    else
        txn->events.tqh_last = elem->links.tqe_prev;
    *elem->links.tqe_prev = elem->links.tqe_next;
}

static struct db *txn_femfs_first(const struct __femfs *head)
{
    return head->tqh_first;
}

static struct db *txn_femfs_next(const struct db *elem)
{
    return elem->felink.tqe_next;
}

static void txn_femfs_insert_tail(struct __femfs *head, struct db *elem)
{
    elem->felink.tqe_next = NULL;
    elem->felink.tqe_prev = head->tqh_last;
    *head->tqh_last = elem;
    head->tqh_last = &elem->felink.tqe_next;
}

static void txn_femfs_remove(struct __femfs *head, struct db *elem)
{
    if (elem->felink.tqe_next != NULL)
        elem->felink.tqe_next->felink.tqe_prev = elem->felink.tqe_prev;
    else
        head->tqh_last = elem->felink.tqe_prev;
    *elem->felink.tqe_prev = elem->felink.tqe_next;
}

#define TXN_TOP_PARENT(txn)                                                                        \
    do {                                                                                           \
        while (txn->parent != NULL)                                                                \
            txn = txn->parent;                                                                     \
    } while (0)


/*
 * Creates a close event that can be added to the [so-called] commit list, so
 * that we can redo a failed struct db handle close once we've aborted the transaction.
 */
int __txn_closeevent(struct __env *env, DB_TXN *txn, struct db *dbp)
{
    int ret;

    TXN_EVENT *e = NULL;
    e = calloc(1, sizeof(TXN_EVENT));
    ret = 0;
    if (e == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(TXN_EVENT)));
        return ret;
    }

    e->u.c.dbp = dbp;
    e->op = TXN_CLOSE;
    TXN_TOP_PARENT(txn);
    txn_events_insert_tail(txn, e);

    return 0;
}

/*
 * Creates a remove event that can be added to the commit list.
 */
int __txn_remevent(struct __env *env, DB_TXN *txn, const char *name, uint8_t *fileid, int inmem)
{
    int ret;

    TXN_EVENT *e = NULL;
    e = calloc(1, sizeof(TXN_EVENT));
    ret = 0;
    if (e == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(TXN_EVENT)));
        return ret;
    }

    ret = __os_strdup(env, name, &e->u.r.name);
    if (ret != 0)
        goto err;

    if (fileid != NULL) {
        e->u.r.fileid = calloc(1, DB_FILE_ID_LEN);
        ret = 0;
        if (e->u.r.fileid == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(DB_FILE_ID_LEN));
            free(e->u.r.name);
            goto err;
        }
        memcpy(e->u.r.fileid, fileid, DB_FILE_ID_LEN);
    }

    e->u.r.inmem = inmem;
    e->op = TXN_REMOVE;
    txn_events_insert_tail(txn, e);

    return 0;

err:
    free(e);

    return ret;
}

/*
 *	Remove a remove event because the remove has been superceeded,
 * by a create of the same name, for example.
 */
void __txn_remrem(struct __env *env __attribute__((unused)), DB_TXN *txn, const char *name)
{
    TXN_EVENT *e, *next_e;

    for (e = txn_events_first(txn); e != NULL; e = next_e) {
        next_e = txn_events_next(e);
        if (e->op != TXN_REMOVE || strcmp(name, e->u.r.name) != 0)
            continue;
        txn_events_remove(txn, e);
        free(e->u.r.name);
        if (e->u.r.fileid != NULL)
            free(e->u.r.fileid);
        free(e);
    }

    return;
}

/*
 * Add a lockevent to the commit-queue.  The lock event indicates a locker
 * trade.
 */
int __txn_lockevent(struct __env *env, DB_TXN *txn, struct db *dbp, struct db_lock *lock, DB_LOCKER *locker)
{
    int ret;

    if (!env_locking_on(env))
        return 0;

    TXN_EVENT *e = NULL;
    e = calloc(1, sizeof(TXN_EVENT));
    ret = 0;
    if (e == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(TXN_EVENT)));
        return ret;
    }

    e->u.t.locker = locker;
    e->u.t.lock = *lock;
    e->u.t.dbp = dbp;
    if (f2_isset(dbp, DB2_AM_EXCL))
        e->op = TXN_XTRADE;
    else
        e->op = TXN_TRADE;
    /* This event goes on the current transaction, not its parent. */
    txn_events_insert_tail(txn, e);
    dbp->cur_txn = txn;

    return 0;
}

/*
 *	Remove a lock event because the locker is going away.  We can remove
 * by lock (using offset) or by locker_id (or by both).
 */
void __txn_remlock(struct __env *env __attribute__((unused)), DB_TXN *txn, struct db_lock *lock, DB_LOCKER *locker)
{
    TXN_EVENT *e, *next_e;

    for (e = txn_events_first(txn); e != NULL; e = next_e) {
        next_e = txn_events_next(e);
        if ((e->op != TXN_TRADE && e->op != TXN_TRADED && e->op != TXN_XTRADE) ||
            (e->u.t.lock.off != lock->off && e->u.t.locker != locker))
            continue;
        txn_events_remove(txn, e);
        free(e);
    }

    return;
}

/*
 * Process the list of events associated with a transaction.  On commit,
 * apply the events; on abort, just toss the entries.
 */

/*
 * Trade a locker associated with a thread for one that is associated
 * only with the handle. Mark the locker so failcheck will know.
 */
#define DO_TRADE                                                                                   \
    do {                                                                                           \
        memset(&req, 0, sizeof(req));                                                              \
        req.lock = e->u.t.lock;                                                                    \
        req.op = DB_LOCK_TRADE;                                                                    \
        t_ret =                                                                                    \
            __lock_vec(env, txn->parent ? txn->parent->locker : e->u.t.locker, 0, &req, 1, NULL);  \
        if (t_ret == 0) {                                                                          \
            if (txn->parent != NULL) {                                                             \
                e->u.t.dbp->cur_txn = txn->parent;                                                 \
                e->u.t.dbp->cur_locker = txn->parent->locker;                                      \
            } else {                                                                               \
                e->op = TXN_TRADED;                                                                \
                e->u.t.dbp->cur_locker = e->u.t.locker;                                            \
                f_set(&(e->u.t.dbp->cur_locker)->flags, DB_LOCKER_HANDLE_LOCKER);                            \
                if (opcode != TXN_PREPARE)                                                         \
                    e->u.t.dbp->cur_txn = NULL;                                                    \
            }                                                                                      \
        } else if (t_ret == DB_NOTFOUND)                                                           \
            t_ret = 0;                                                                             \
        if (t_ret != 0 && ret == 0)                                                                \
            ret = t_ret;                                                                           \
    } while (0)

int __txn_doevents(struct __env *env, DB_TXN *txn, int opcode, int preprocess)
{
    struct db_lockreq req;
    TXN_EVENT *e, *enext;
    int ret, t_ret;

    ret = 0;

    /*
     * This phase only gets called if we have a phase where we
     * release read locks.  Since not all paths will call this
     * phase, we have to check for it below as well.  So, when
     * we do the trade, we update the opcode of the entry so that
     * we don't try the trade again.
     */
    if (preprocess) {
        for (e = txn_events_first(txn); e != NULL; e = enext) {
            enext = txn_events_next(e);
            /*
             * Move all exclusive handle locks and
             * read handle locks to the handle locker.
             */
            if (!(opcode == TXN_COMMIT && e->op == TXN_XTRADE) &&
                (e->op != TXN_TRADE || lock_is_write(e->u.t.lock.mode)))
                continue;
            DO_TRADE;
            if (txn->parent != NULL) {
                txn_events_remove(txn, e);
                txn_events_insert_head(txn->parent, e);
            }
        }
        return ret;
    }

    /*
     * Prepare should only cause a preprocess, since the transaction
     * isn't over.
     */
    DB_ASSERT(env, opcode != TXN_PREPARE);
    while ((e = txn_events_first(txn)) != NULL) {
        txn_events_remove(txn, e);
        /*
         * Most deferred events should only happen on
         * commits, not aborts or prepares.  The two exceptions are
         * close and xtrade which gets done on commit and abort, but
         * not prepare. If we're not doing operations, then we
         * can just go free resources.
         */
        if (opcode == TXN_ABORT && (e->op != TXN_CLOSE && e->op != TXN_XTRADE))
            goto dofree;
        switch (e->op) {
        case TXN_CLOSE:
            if ((t_ret = __db_close(e->u.c.dbp, NULL, DB_NOSYNC)) != 0 && ret == 0)
                ret = t_ret;
            break;
        case TXN_REMOVE:
            if (txn->parent != NULL)
                txn_events_insert_tail(txn->parent, e);
            else if (e->u.r.fileid != NULL) {
                if ((t_ret = __memp_nameop(env, e->u.r.fileid, NULL, e->u.r.name, NULL,
                                           e->u.r.inmem)) != 0 &&
                    ret == 0)
                    ret = t_ret;
            } else if ((t_ret = __os_unlink(env, e->u.r.name, 0)) != 0 && ret == 0)
                ret = t_ret;
            break;
        case TXN_TRADE:
        case TXN_XTRADE:
            DO_TRADE;
            if (txn->parent != NULL) {
                txn_events_insert_head(txn->parent, e);
                continue;
            }
            /* Fall through */
        case TXN_TRADED:
            /*
             * Downgrade the lock if it is not an exclusive
             * database handle lock.  An exclusive database
             * should not have any locks other than the
             * handle lock.
             */
            if (ret == 0 && !f2_isset(e->u.t.dbp, DB2_AM_EXCL)) {
                if ((t_ret = __lock_downgrade(env, &e->u.t.lock, DB_LOCK_READ, 0)) != 0 && ret == 0)
                    ret = t_ret;
                /* Update the handle lock mode. */
                if (ret == 0 && e->u.t.lock.off == e->u.t.dbp->handle_lock.off &&
                    e->u.t.lock.ndx == e->u.t.dbp->handle_lock.ndx)
                    e->u.t.dbp->handle_lock.mode = DB_LOCK_READ;
            }
            break;
        default:
            /* This had better never happen. */
            DB_ASSERT(env, 0);
        }
dofree:
        /* Free resources here. */
        switch (e->op) {
        case TXN_REMOVE:
            /*
             * On commit a child's remove event was handed to its
             * parent above, and is freed when the parent ends.  On
             * abort the jump here skipped that hand-off: the event
             * is in no list, so it must be freed now.
             */
            if (txn->parent != NULL && opcode != TXN_ABORT)
                continue;
            if (e->u.r.fileid != NULL)
                free(e->u.r.fileid);
            free(e->u.r.name);
            break;
        case TXN_TRADE:
        case TXN_XTRADE:
            if (opcode == TXN_ABORT)
                e->u.t.dbp->cur_txn = NULL;
            break;
        case TXN_CLOSE:
        case TXN_TRADED:
        default:
            break;
        }
        free(e);
    }

    return ret;
}

/*
 *	RFC 0015 M5: has this transaction already recorded this FNAME?  A
 *	lock-free read of the per-transaction td->log_dbs array, used by the
 *	cursor-create path (__db_cursor_int) to skip taking dbp->mutex and
 *	calling __txn_record_fname for the 2nd and later cursor a transaction
 *	opens on the same logged handle.  __txn_record_fname does this same
 *	dedup scan internally, but only after the caller has taken dbp->mutex
 *	-- the mutex every thread using the handle contends on, twice per
 *	cursor (T-4).  The scan reads only td->log_dbs/td->nlog_dbs, which are
 *	written solely by __txn_record_fname/__txn_dref_fname for THIS txn, and
 *	a DB_TXN is used by one thread at a time, so the read needs no lock.
 *	When it returns false the caller still locks and calls
 *	__txn_record_fname, which re-checks under the lock and does the shared
 *	fname->txn_ref increment -- so a stale false is merely the status quo,
 *	never a missed increment.
 */
int __txn_fname_recorded(struct __env *env, DB_TXN *txn, FNAME *fname)
{
    TXN_DETAIL *td;
    roff_t fname_off, *np, *ldbs;
    uint32_t i;

    if ((td = txn->td) == NULL)
        return 0;
    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_LOG *dblp = env->env_lg_handle;
    fname_off = R_OFFSET(&dblp->reginfo, fname);
    ldbs = R_ADDR(&mgr->reginfo, td->log_dbs);
    for (i = 0, np = ldbs; i < td->nlog_dbs; i++, np++)
        if (*np == fname_off)
            return 1;
    return 0;
}

int __txn_record_fname(struct __env *env, DB_TXN *txn, FNAME *fname)
{
    TXN_DETAIL *td;
    roff_t *np, *ldbs;
    uint32_t i;
    int ret;

    if ((td = txn->td) == NULL)
        return 0;
    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_LOG *dblp = env->env_lg_handle;
    roff_t fname_off = R_OFFSET(&dblp->reginfo, fname);

    /* See if we already have a ref to this struct db handle. */
    ldbs = R_ADDR(&mgr->reginfo, td->log_dbs);
    for (i = 0, np = ldbs; i < td->nlog_dbs; i++, np++)
        if (*np == fname_off)
            return 0;

    if (td->nlog_slots <= td->nlog_dbs) {
        TXN_SYSTEM_LOCK(env);
        ret = __env_alloc(&mgr->reginfo, sizeof(roff_t) * (td->nlog_slots << 1), &np);
        if (ret != 0) {
            TXN_SYSTEM_UNLOCK(env);
            return ret;
        }

        memcpy(np, ldbs, td->nlog_dbs * sizeof(roff_t));
        if (td->nlog_slots > TXN_NSLOTS)
            __env_alloc_free(&mgr->reginfo, ldbs);

        TXN_SYSTEM_UNLOCK(env);
        td->log_dbs = R_OFFSET(&mgr->reginfo, np);
        ldbs = np;
        td->nlog_slots = td->nlog_slots << 1;
    }

    ldbs[td->nlog_dbs] = fname_off;
    td->nlog_dbs++;
    fname->txn_ref++;

    return 0;
}

/*
 *	Either pass the fname to our parent txn or decrement the refcount
 * and close the fileid if it goes to zero.
 */
int __txn_dref_fname(struct __env *env, DB_TXN *txn)
{
    FNAME *fname;
    uint32_t i;

    TXN_DETAIL *td = txn->td;

    if (td->nlog_dbs == 0)
        return 0;

    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_LOG *dblp = env->env_lg_handle;
    int ret = 0;

    TXN_DETAIL *ptd = txn->parent != NULL ? txn->parent->td : NULL;

    roff_t *np = R_ADDR(&mgr->reginfo, td->log_dbs);
    /*
     * The order in which FNAMEs are cleaned up matters.  Cleaning up
     * in the wrong order can result in database handles leaking.  If
     * we are passing the FNAMEs to the parent transaction make sure
     * they are passed in order.  If we are cleaning up the FNAMEs,
     * make sure that is done in reverse order.
     */
    if (ptd != NULL) {
        for (i = 0; i < td->nlog_dbs; i++, np++) {
            fname = R_ADDR(&dblp->reginfo, *np);
            if ((fname->mutex) != MUTEX_INVALID && mutex_lock(env, fname->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            ret = __txn_record_fname(env, txn->parent, fname);
            fname->txn_ref--;
            if ((fname->mutex) != MUTEX_INVALID && mutex_unlock(env, fname->mutex) != 0)
                return DB_RUNRECOVERY;
            if (ret != 0)
                break;
        }
    } else {
        np += td->nlog_dbs - 1;
        for (i = 0; i < td->nlog_dbs; i++, np--) {
            fname = R_ADDR(&dblp->reginfo, *np);
            if ((fname->mutex) != MUTEX_INVALID && mutex_lock(env, fname->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if (fname->txn_ref == 1) {
                if ((fname->mutex) != MUTEX_INVALID && mutex_unlock(env, fname->mutex) != 0)
                    return DB_RUNRECOVERY;
                DB_ASSERT(env, fname->txn_ref != 0);
                ret = __dbreg_close_id_int(env, fname, DBREG_CLOSE, 0);
            } else {
                fname->txn_ref--;
                if ((fname->mutex) != MUTEX_INVALID && mutex_unlock(env, fname->mutex) != 0)
                    return DB_RUNRECOVERY;
            }
            if (ret != 0 && ret != EIO)
                break;
        }
    }

    return ret;
}

/*
 * Common removal routine.  This is called only after verifying that
 * the DB_MPOOLFILE is in the list.
 */
static void __clear_fe_watermark(DB_TXN *txn, struct db *db)
{

    MPOOLFILE *mpf = db->mpf->mfp;
    mpf->fe_watermark = PGNO_INVALID;
    mpf->fe_txnid = 0U;
    mpf->fe_nlws = 0U;
    txn_femfs_remove(&txn->femfs, db);
}

/*
 * Reset the file extension state of MPOOLFILEs involved in this transaction.
 */
void __txn_reset_fe_watermarks(DB_TXN *txn)
{
    struct db *db;

    if (txn->parent) {
        DB_ASSERT(txn->mgrp->env, txn_femfs_first(&txn->femfs) == NULL);
    }

    while ((db = txn_femfs_first(&txn->femfs)))
        __clear_fe_watermark(txn, db);
}

/*
 * Remove a watermark from the transaction's list
 */
void __txn_remove_fe_watermark(DB_TXN *txn, struct db *db)
{
    struct db *db_tmp;

    if (txn == NULL || !f_isset(txn->flags, TXN_BULK))
        return;

    for (db_tmp = txn_femfs_first(&txn->femfs); db_tmp != NULL;
         db_tmp = txn_femfs_next(db_tmp)) {
        if (db_tmp == db) {
            __clear_fe_watermark(txn, db);
            break;
        }
    }
}

/*
 * Add an entry to the transaction's list of
 * file_extension_watermarks, if warranted.  Also, set the watermark
 * page number in the MPOOLFILE.  The metadata lock associated with
 * the mfp must be held when this function is called.
 */
void __txn_add_fe_watermark(DB_TXN *txn, struct db *db, db_pgno_t pgno)
{

    if (txn == NULL || !f_isset(txn->flags, TXN_BULK))
        return;

    MPOOLFILE *mfp = db->mpf->mfp;
    /* If the watermark is already set, there's nothing to do. */
    if (mfp->fe_watermark != PGNO_INVALID) {
#ifndef NDEBUG
        DB_ASSERT(txn->mgrp->env, mfp->fe_txnid == txn->txnid);
#endif
        return;
    }

    /* We can update MPOOLFILE because the metadata lock is held. */
    mfp->fe_watermark = pgno;
    mfp->fe_txnid = txn->txnid;

    txn_femfs_insert_tail(&txn->femfs, db);
}

/*
 * For every extended file in which a log record write was skipped,
 * flush the data pages.  This is called during commit.
 */
int __txn_flush_fe_files(DB_TXN *txn)
{
    struct db *db;
    int ret;

    struct __env *env = txn->mgrp->env;

    DB_ASSERT(env, txn->mgrp != NULL);
    DB_ASSERT(env, env != NULL);

#ifndef NDEBUG
    DB_ASSERT(env, txn->parent == NULL);
#endif

    for (db = txn_femfs_first(&txn->femfs); db != NULL;
         db = txn_femfs_next(db)) {
        if (db->mpf->mfp->fe_nlws > 0 &&
            (ret = __memp_sync_int(env, db->mpf, 0, DB_SYNC_FILE, NULL, NULL)))
            return ret;
    }

    return 0;
}

/*
 * Test whether there is a file extension watermark for the given
 * database, and, if so, whether the given page number is above the
 * watermark.  If this test returns true, then logging of the page's
 * update can be suppressed when the file extension/bulk loading
 * optimization is in force.
 */
int __txn_pg_above_fe_watermark(DB_TXN *txn, MPOOLFILE *mpf, db_pgno_t pgno)
{

    if (txn == NULL || (!f_isset(txn->flags, TXN_BULK)) || mpf->fe_watermark == PGNO_INVALID)
        return 0;

    struct __env *env = txn->mgrp->env;

    int skip = 0;
    TXN_SYSTEM_LOCK(env);
    if (((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->n_hotbackup > 0)
        skip = 1;
    TXN_SYSTEM_UNLOCK(env);
    if (skip)
        return 0;

    /*
     * If the watermark is a valid page number, then the extending
     * transaction should be the current outermost transaction.
     */
    DB_ASSERT(txn->mgrp->env, mpf->fe_txnid == txn->txnid);

    return mpf->fe_watermark <= pgno;
}
