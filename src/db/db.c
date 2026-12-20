#include "dbinc/db_lsn.h"
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */
/*
 * Copyright (c) 1990, 1993, 1994, 1995, 1996
 *	Keith Bostic.  All rights reserved.
 */
/*
 * Copyright (c) 1990, 1993, 1994, 1995
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * $Id$
 */

#include "db_config.h"

#include <stddef.h>

#include "db_int.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/db_swap.h"
#include "dbinc/btree.h"
#include "dbinc/fop.h"
#include "dbinc/hash.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"
#include "dbinc/db_am.h"

static int __db_disassociate(struct db *);
static int __db_disassociate_foreign __P((struct db *));

#ifdef CONFIG_TEST
static int __db_makecopy(ENV *, const char *, const char *);
static int __qam_testdocopy(struct db *, const char *);
#endif

/*
 * struct db.C --
 *	This file contains the utility functions for the DBP layer.
 */

/*
 *	Open up a handle on a master database.
 */
int __db_master_open(struct db *subdbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, uint32_t flags,
    int mode, struct db **dbpp)
{
    struct db *dbp;
    int ret;

    *dbpp = NULL;

    /* Open up a handle on the main database. */
    ret = __db_create_internal(&dbp, subdbp->env, 0);
    if (ret != 0)
        return ret;

    /* Set the creation directory. */
    dbp->dirname = subdbp->dirname;

    /*
     * It's always a btree.
     * Run in the transaction we've created.
     * Set the pagesize in case we're creating a new database.
     * Flag that we're creating a database with subdatabases.
     */
    dbp->pgsize = subdbp->pgsize;
    f_set(&dbp->flags, DB_AM_SUBDB);
    f_set(&dbp->flags, f_isset(subdbp->flags, DB_AM_RECOVER | DB_AM_SWAP | DB_AM_ENCRYPT | DB_AM_CHKSUM |
                                   DB_AM_NOT_DURABLE));

    /*
     * If there was a subdb specified, then we only want to apply
     * DB_EXCL to the subdb, not the actual file.  We only got here
     * because there was a subdb specified.
     */
    flags_clear(&flags, DB_EXCL);
    flags_set(&flags, DB_RDWRMASTER);
    if ((ret = __db_open(dbp, ip, txn, name, NULL, DB_BTREE, flags, mode, PGNO_BASE_MD)) != 0)
        goto err;

    /*
     * The items in dbp are initialized from the master file's meta page.
     * Other items such as checksum and encryption are checked when we
     * read the meta-page, so we do not check those here.  However, if
     * the meta-page caused checksumming to be turned on and it wasn't
     * already, set it here.
     */
    if (f_isset(dbp->flags, DB_AM_CHKSUM))
        f_set(&subdbp->flags, DB_AM_CHKSUM);

    /*
     * The user may have specified a page size for an existing file,
     * which we want to ignore.
     */
    subdbp->pgsize = dbp->pgsize;
    *dbpp = dbp;

    if (0) {
err:
        if (!f_isset(dbp->flags, DB_AM_DISCARD))
            (void)__db_close(dbp, txn, DB_NOSYNC);
    }

    return ret;
}

/*
 *	Add/Open/Remove a subdatabase from a master database.
 */
int __db_master_update(struct db *mdbp, struct db *sdbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *subdb,
    DBTYPE type, mu_action action, const char *newname, uint32_t flags)
{
    DBC *dbc, *ndbc;
    DBT key, data, ndata;
    PAGE *p, *r;
    db_pgno_t t_pgno;
    int modify, ret, t_ret;

    ENV *env = mdbp->env;
    dbc = ndbc = NULL;
    p = NULL;

    /*
     * Open up a cursor.  If this is CDB and we're creating the database,
     * make it an update cursor.
     *
     * Might we modify the master database?  If so, we'll need to lock.
     */
    modify = (!f_isset(mdbp->flags, DB_AM_RDONLY) && (action != MU_OPEN || flags_isset(flags, DB_CREATE))) ? 1 : 0;

    if ((ret = __db_cursor(mdbp, ip, txn, &dbc,
                           (env_cdb_locking(env) && modify) ? DB_WRITECURSOR : 0)) != 0)
        return ret;

    /*
     * Point the cursor at the record.
     *
     * If we're removing or potentially creating an entry, lock the page
     * with DB_RMW.
     *
     * We do multiple cursor operations with the cursor in some cases and
     * subsequently access the data DBT information.  Set DB_DBT_MALLOC so
     * we don't risk modification of the data between our uses of it.
     *
     * !!!
     * We don't include the name's nul termination in the database.
     */
    dbt_init(&key, subdb, strlen(subdb));
    memset(&data, 0, sizeof(data));
    f_set(&(&data)->flags, DB_DBT_MALLOC);

    ret = __dbc_get(dbc, &key, &data, DB_SET | ((STD_LOCKING(dbc) && modify) ? DB_RMW : 0));

    /*
     * What we do next--whether or not we found a record for the
     * specified subdatabase--depends on what the specified action is.
     * Handle ret appropriately as the first statement of each case.
     */
    switch (action) {
    case MU_REMOVE:
        /*
         * We should have found something if we're removing it.  Note
         * that in the common case where the struct db we're asking to remove
         * doesn't exist, we won't get this far;  __db_subdb_remove
         * will already have returned an error from __db_open.
         */
        if (ret != 0)
            goto err;

        /*
         * Delete the subdatabase entry first;  if this fails,
         * we don't want to touch the actual subdb pages.
         */
        ret = __dbc_del(dbc, 0);
        if (ret != 0)
            goto err;

        /*
         * We're handling actual data, not on-page meta-data,
         * so it hasn't been converted to/from opposite
         * endian architectures.  Do it explicitly, now.
         */
        memcpy(&sdbp->meta_pgno, data.data, sizeof(db_pgno_t));
        DB_NTOHL_SWAP(env, &sdbp->meta_pgno);
        if ((ret = __memp_fget(mdbp->mpf, &sdbp->meta_pgno, ip, dbc->txn, DB_MPOOL_DIRTY, &p)) != 0)
            goto err;

        /* Free the root on the master db if it was created. */
        if (page_get_type(p) == P_BTREEMETA && ((BTMETA *)p)->root != PGNO_INVALID) {
            if ((ret = __memp_fget(mdbp->mpf, &((BTMETA *)p)->root, ip, dbc->txn, DB_MPOOL_DIRTY,
                                   &r)) != 0)
                goto err;

            /* Free and put the page. */
            ret = __db_free(dbc, r, 0);
            if (ret != 0) {
                r = NULL;
                goto err;
            }
        }
        /* Free and put the page. */
        ret = __db_free(dbc, p, 0);
        if (ret != 0) {
            p = NULL;
            goto err;
        }
        p = NULL;
        break;
    case MU_RENAME:
        /* We should have found something if we're renaming it. */
        if (ret != 0)
            goto err;

        /*
         * Before we rename, we need to make sure we're not
         * overwriting another subdatabase, or else this operation
         * won't be undoable.  Open a second cursor and check
         * for the existence of newname;  it shouldn't appear under
         * us since we hold the metadata lock.
         */
        if ((ret = __db_cursor(mdbp, ip, txn, &ndbc, env_cdb_locking(env) ? DB_WRITECURSOR : 0)) != 0)
            goto err;
        dbt_set(&key, newname, strlen(newname));

        /*
         * We don't actually care what the meta page of the potentially-
         * overwritten struct db is; we just care about existence.
         */
        memset(&ndata, 0, sizeof(ndata));
        f_set(&(&ndata)->flags, DB_DBT_USERMEM | DB_DBT_PARTIAL);

        if ((ret = __dbc_get(ndbc, &key, &ndata, DB_SET)) == 0) {
            /* A subdb called newname exists.  Bail. */
            ret = EEXIST;
            __db_errx(env, DB_STR_A("0673", "rename: database %s exists", "%s"), newname);
            goto err;
        } else if (ret != DB_NOTFOUND)
            goto err;

        /*
         * Now do the put first; we don't want to lose our only
         * reference to the subdb.  Use the second cursor so the
         * first one continues to point to the old record.
         */
        if ((ret = __dbc_put(ndbc, &key, &data, DB_KEYFIRST)) != 0)
            goto err;
        ret = __dbc_del(dbc, 0);
        if (ret != 0) {
            /*
             * If the delete fails, try to delete the record
             * we just put, in case we're not txn-protected.
             */
            (void)__dbc_del(ndbc, 0);
            goto err;
        }

        break;
    case MU_OPEN:
        /*
         * Get the subdatabase information.  If it already exists,
         * copy out the page number and we're done.
         */
        switch (ret) {
        case 0:
            if (flags_isset(flags, DB_CREATE) && flags_isset(flags, DB_EXCL)) {
                ret = EEXIST;
                goto err;
            }
            memcpy(&sdbp->meta_pgno, data.data, sizeof(db_pgno_t));
            DB_NTOHL_SWAP(env, &sdbp->meta_pgno);
            goto done;
        case DB_NOTFOUND:
            if (flags_isset(flags, DB_CREATE))
                break;
            /*
             * No db_err, it is reasonable to remove a
             * nonexistent db.
             */
            ret = ENOENT;
            goto err;
        default:
            goto err;
        }

        /* Create a subdatabase. */
        if (f_isset(mdbp->flags, DB_AM_RDONLY)) {
            ret = EBADF;
            goto err;
        }
        if ((ret = __db_new(dbc, type == DB_HASH ? P_HASHMETA : P_BTREEMETA, NULL, &p)) != 0)
            goto err;
        sdbp->meta_pgno = page_get_pgno(p);

        /*
         * XXX
         * We're handling actual data, not on-page meta-data, so it
         * hasn't been converted to/from opposite endian architectures.
         * Do it explicitly, now.
         */
        t_pgno = page_get_pgno(p);
        DB_HTONL_SWAP(env, &t_pgno);
        memset(&ndata, 0, sizeof(ndata));
        ndata.data = &t_pgno;
        ndata.size = sizeof(db_pgno_t);
        ret = __dbc_put(dbc, &key, &ndata, 0);
        if (ret != 0)
            goto err;
        f_set(&sdbp->flags, DB_AM_CREATED);
        break;

    case MU_MOVE:
        /* We should have found something if we're moving it. */
        if (ret != 0)
            goto err;
        t_pgno = sdbp->meta_pgno;
        DB_HTONL_SWAP(env, &t_pgno);
        memset(&ndata, 0, sizeof(ndata));
        ndata.data = &t_pgno;
        ndata.size = sizeof(db_pgno_t);
        ret = __dbc_put(dbc, &key, &ndata, 0);
        if (ret != 0)
            goto err;
        mdbp->mpf->mfp->revision++;
    }

err:
done: /*
     * If we allocated a page: if we're successful, mark the page dirty
     * and return it to the cache, otherwise, discard/free it.
     */
    if (p != NULL && (t_ret = __memp_fput(mdbp->mpf, dbc->thread_info, p, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;

    /* Discard the cursor(s) and data. */
    if (data.data != NULL)
        free(data.data);
    if (dbc != NULL && (t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;
    if (ndbc != NULL && (t_ret = __dbc_close(ndbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

int __env_dbreg_setup(struct db *dbp, DB_TXN *txn, const char *fname, const char *dname, uint32_t id)
{
    int ret;

    ENV *env = dbp->env;
    if (dbp->log_filename == NULL
#if !defined(DEBUG_ROP) && !defined(DEBUG_WOP) && defined(NDEBUG)
        && (txn != NULL || f_isset(dbp->flags, DB_AM_RECOVER))
#endif
#if !defined(DEBUG_ROP)
        && !f_isset(dbp->flags, DB_AM_RDONLY)
#endif
    ) {
        if ((ret = __dbreg_setup(dbp, f_isset(dbp->flags, DB_AM_INMEM) ? dname : fname,
                                 f_isset(dbp->flags, DB_AM_INMEM) ? NULL : dname, id)) != 0)
            return ret;

        /*
         * If we're actively logging and our caller isn't a
         * recovery function that already did so, then assign
         * this dbp a log fileid.
         */
        if (DBENV_LOGGING(env) && !f_isset(dbp->flags, DB_AM_RECOVER) &&
            (ret = __dbreg_new_id(dbp, txn)) != 0)
            return ret;
    }
    return 0;
}

/*
 *	Set up the underlying environment during a db_open.
 */
int __env_setup(struct db *dbp, DB_TXN *txn, const char *fname, const char *dname, uint32_t id,
    uint32_t flags)
{
    struct db *ldbp;
    int ret;

    ENV *env = dbp->env;
    DB_ENV *dbenv = env->env_dbenv;

    /*
     * When verifying an in-memory db, we need to pass dname to
     * __env_mpool.  That is the only time fname will be used.
     */
    if (f_isset(dbp->flags, DB_AM_INMEM) && f_isset(dbp->flags, DB_AM_VERIFYING))
        fname = dname;

    /* If we don't yet have an environment, it's time to create it. */
    if (!env_isset_flags(env, ENV_OPEN_CALLED)) {
        /* Make sure we have at least DB_MINCACHE pages in our cache. */
        if (dbenv->mp_gbytes == 0 && dbenv->mp_bytes < dbp->pgsize * DB_MINPAGECACHE &&
            (ret = __memp_set_cachesize(dbenv, 0, dbp->pgsize * DB_MINPAGECACHE, 0)) != 0)
            return ret;

        if ((ret = __env_open(dbenv, NULL,
                              DB_CREATE | DB_INIT_MPOOL | DB_PRIVATE | flags_isset(flags, DB_THREAD), 0)) !=
            0)
            return ret;
    }

    /* Join the underlying cache. */
    if ((!f_isset(dbp->flags, DB_AM_INMEM) || f_isset(dbp->flags, DB_AM_VERIFYING) || dname == NULL) &&
        (ret = __env_mpool(dbp, fname, flags)) != 0)
        return ret;

    /* We may need a per-thread mutex. */
    if (flags_isset(flags, DB_THREAD) &&
        (ret = __mutex_alloc(env, MTX_DB_HANDLE, DB_MUTEX_PROCESS_ONLY, &dbp->mutex)) != 0)
        return ret;

    /*
     * For a threaded handle, allocate the per-partition cursor-queue
     * mutexes too, so concurrent cursor alloc/free spreads across
     * DB_CURSOR_NPART partitions instead of serializing on dbp->mutex.
     * Non-threaded handles leave these MUTEX_INVALID (CQ_LOCK is then a
     * no-op, matching the old unlocked single-queue behavior).
     */
    if (flags_isset(flags, DB_THREAD)) {
        uint32_t cqi;

        for (cqi = 0; cqi < DB_CURSOR_NPART; cqi++)
            if ((ret = __mutex_alloc(env, MTX_DB_HANDLE, DB_MUTEX_PROCESS_ONLY,
                                     &dbp->cq_parts[cqi].mutex)) != 0)
                return ret;
    }

    /*
     * Set up a bookkeeping entry for this database in the log region,
     * if such a region exists.  Note that even if we're in recovery
     * or a replication client, where we won't log registries, we'll
     * still need an FNAME struct, so env_logging_on is the correct macro.
     */
    if (env_logging_on(env) && (!f_isset(dbp->flags, DB_AM_INMEM) || dname == NULL) &&
        (ret = __env_dbreg_setup(dbp, txn, fname, dname, id)) != 0)
        return ret;

    /*
     * Insert ourselves into the ENV's dblist.  We allocate a
     * unique ID to each {fileid, meta page number} pair, and to
     * each temporary file (since they all have a zero fileid).
     * This ID gives us something to use to tell which struct db handles
     * go with which databases in all the cursor adjustment
     * routines, where we don't want to do a lot of ugly and
     * expensive memcmps.
     */
    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_lock(env, env->env_mtx_dblist, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    uint32_t maxid = 0;
    for (ldbp = dblist_first(&env->env_dblist); ldbp != NULL;
         ldbp = dblist_next(ldbp)) {
        /*
         * There are three cases: on-disk database (first clause),
         * named in-memory database (second clause), temporary database
         * (never matches; no clause).
         */
        if (!f_isset(dbp->flags, DB_AM_INMEM)) {
            if (memcmp(ldbp->fileid, dbp->fileid, DB_FILE_ID_LEN) == 0 &&
                ldbp->meta_pgno == dbp->meta_pgno)
                break;
        } else if (dname != NULL) {
            if (f_isset(ldbp->flags, DB_AM_INMEM) && ldbp->dname != NULL &&
                strcmp(ldbp->dname, dname) == 0)
                break;
        }
        if (ldbp->adj_fileid > maxid)
            maxid = ldbp->adj_fileid;
    }

    /*
     * If ldbp is NULL, we didn't find a match. Assign the dbp an
     * adj_fileid one higher than the largest we found, and
     * insert it at the head of the master dbp list.
     *
     * If ldbp is not NULL, it is a match for our dbp.  Give dbp
     * the same ID that ldbp has, and add it after ldbp so they're
     * together in the list.
     */
    if (ldbp == NULL) {
        dbp->adj_fileid = maxid + 1;
        dblist_insert_head(&env->env_dblist, dbp);
    } else {
        dbp->adj_fileid = ldbp->adj_fileid;
        dblist_insert_after(&env->env_dblist, ldbp, dbp);
    }
    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_dblist) != 0)
        return DB_RUNRECOVERY;

    return 0;
}

/*
 *	Set up the underlying environment cache during a db_open.
 */
int __env_mpool(struct db *dbp, const char *fname, uint32_t flags)
{
    DBT pgcookie;
    DB_MPOOLFILE *mpf;
    DB_PGINFO pginfo;
    ENV *env;
    int fidset, ftype, ret;
    int32_t lsn_off;
    uint8_t nullfid[DB_FILE_ID_LEN];
    uint32_t clear_len;

    env = dbp->env;

    /* The LSN is the first entry on a struct db page, byte offset 0. */
    lsn_off = f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LSN_OFF_NOTSET : 0;

    /* It's possible that this database is already open. */
    if (f_isset(dbp->flags, DB_AM_OPEN_CALLED))
        return 0;

    /*
     * If we need to pre- or post-process a file's pages on I/O, set the
     * file type.  If it's a hash file, always call the pgin and pgout
     * routines.  This means that hash files can never be mapped into
     * process memory.  If it's a btree file and requires swapping, we
     * need to page the file in and out.  This has to be right -- we can't
     * mmap files that are being paged in and out.
     */
    switch (dbp->type) {
    case DB_BTREE:
    case DB_HEAP:
    case DB_RECNO:
        ftype = f_isset(dbp->flags, DB_AM_SWAP | DB_AM_ENCRYPT | DB_AM_CHKSUM) ? DB_FTYPE_SET
                                                                        : DB_FTYPE_NOTSET;
        clear_len =
            env_crypto_on(env) ? (dbp->pgsize != 0 ? dbp->pgsize : DB_CLEARLEN_NOTSET) : DB_PAGE_DB_LEN;
        break;
    case DB_HASH:
        ftype = DB_FTYPE_SET;
        clear_len =
            env_crypto_on(env) ? (dbp->pgsize != 0 ? dbp->pgsize : DB_CLEARLEN_NOTSET) : DB_PAGE_DB_LEN;
        break;
    case DB_QUEUE:
        ftype = f_isset(dbp->flags, DB_AM_SWAP | DB_AM_ENCRYPT | DB_AM_CHKSUM) ? DB_FTYPE_SET
                                                                        : DB_FTYPE_NOTSET;

        /*
         * If we came in here without a pagesize set, then we need
         * to mark the in-memory handle as having clear_len not
         * set, because we don't really know the clear length or
         * the page size yet (since the file doesn't yet exist).
         */
        clear_len = dbp->pgsize != 0 ? dbp->pgsize : DB_CLEARLEN_NOTSET;
        break;
    case DB_UNKNOWN:
        /*
         * If we're running in the verifier, our database might
         * be corrupt and we might not know its type--but we may
         * still want to be able to verify and salvage.
         *
         * If we can't identify the type, it's not going to be safe
         * to call __db_pgin--we pretty much have to give up all
         * hope of salvaging cross-endianness.  Proceed anyway;
         * at worst, the database will just appear more corrupt
         * than it actually is, but at best, we may be able
         * to salvage some data even with no metadata page.
         */
        if (f_isset(dbp->flags, DB_AM_VERIFYING)) {
            ftype = DB_FTYPE_NOTSET;
            clear_len = DB_PAGE_DB_LEN;
            break;
        }

        /*
         * This might be an in-memory file and we won't know its
         * file type until after we open it and read the meta-data
         * page.
         */
        if (f_isset(dbp->flags, DB_AM_INMEM)) {
            clear_len = DB_CLEARLEN_NOTSET;
            ftype = DB_FTYPE_NOTSET;
            lsn_off = DB_LSN_OFF_NOTSET;
            break;
        }
        /* FALLTHROUGH */
    default:
        return (__db_unknown_type(env, "struct db->open", dbp->type));
    }

    mpf = dbp->mpf;

    memset(nullfid, 0, DB_FILE_ID_LEN);
    fidset = memcmp(nullfid, dbp->fileid, DB_FILE_ID_LEN);
    if (fidset)
        (void)__memp_set_fileid(mpf, dbp->fileid);

    (void)__memp_set_clear_len(mpf, clear_len);
    (void)__memp_set_ftype(mpf, ftype);
    (void)__memp_set_lsn_offset(mpf, lsn_off);

    pginfo.db_pagesize = dbp->pgsize;
    pginfo.flags = f_isset(dbp->flags, (DB_AM_CHKSUM | DB_AM_ENCRYPT | DB_AM_SWAP));
    pginfo.type = dbp->type;
    pgcookie.data = &pginfo;
    pgcookie.size = sizeof(DB_PGINFO);
    (void)__memp_set_pgcookie(mpf, &pgcookie);

#ifndef DIAG_MVCC
    if (f_isset((env->env_dbenv)->flags, DB_ENV_MULTIVERSION))
#endif
        if (f_isset(dbp->flags, DB_AM_TXN) && dbp->type != DB_QUEUE && dbp->type != DB_UNKNOWN)
            flags_set(&flags, DB_MULTIVERSION);

    if ((ret = __memp_fopen(mpf, NULL, fname, &dbp->dirname,
                            flags_isset(flags, DB_CREATE | DB_DURABLE_UNKNOWN | DB_MULTIVERSION | DB_NOMMAP |
                                     DB_ODDFILESIZE | DB_RDONLY | DB_TRUNCATE) |
                                (f_isset((env->env_dbenv)->flags, DB_ENV_DIRECT_DB) ? DB_DIRECT : 0) |
                                (f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_TXN_NOT_DURABLE : 0),
                            0, dbp->pgsize)) != 0) {
        /*
         * The open didn't work; we need to reset the mpf,
         * retaining the in-memory semantics (if any).
         */
        (void)__memp_fclose(dbp->mpf, 0);
        (void)__memp_fcreate(env, &dbp->mpf);
        if (f_isset(dbp->flags, DB_AM_INMEM))
            MAKE_INMEM(dbp);
        return ret;
    }

    /*
     * Set the open flag.  We use it to mean that the dbp has gone
     * through mpf setup, including dbreg_register.  Also, below,
     * the underlying access method open functions may want to do
     * things like acquire cursors, so the open flag has to be set
     * before calling them.
     */
    f_set(&dbp->flags, DB_AM_OPEN_CALLED);
    if (!fidset && fname != NULL) {
        (void)__memp_get_fileid(dbp->mpf, dbp->fileid);
        dbp->preserve_fid = 1;
    }

    return 0;
}

/*
 *	struct db->close method.
 */
int __db_close(struct db *dbp, DB_TXN *txn, uint32_t flags)
{
    int db_ref, deferred_close, ret, t_ret;

    ENV *env = dbp->env;
    deferred_close = 0;


    /* Refresh the structure and close any underlying resources. */
    ret = __db_refresh(dbp, txn, flags, &deferred_close, 0);

    /*
     * If we've deferred the close because the logging of the close failed,
     * return our failure right away without destroying the handle.
     */
    if (deferred_close)
        return ret;

    /* !!!
     * This code has an apparent race between the moment we read and
     * decrement env->db_ref and the moment we check whether it's 0.
     * However, if the environment is DBLOCAL, the user shouldn't have a
     * reference to the env handle anyway;  the only way we can get
     * multiple dbps sharing a local env is if we open them internally
     * during something like a subdatabase open.  If any such thing is
     * going on while the user is closing the original dbp with a local
     * env, someone's already badly screwed up, so there's no reason
     * to bother engineering around this possibility.
     */
    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_lock(env, env->env_mtx_dblist, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    db_ref = --env->env_db_ref;
    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_dblist) != 0)
        return DB_RUNRECOVERY;
    if (env_isset_flags(env, ENV_DBLOCAL) && db_ref == 0 && (t_ret = __env_close(env->env_dbenv, 0)) != 0 &&
        ret == 0)
        ret = t_ret;

    /* Free the database handle. */
    memset(dbp, CLEAR_BYTE, sizeof(*dbp));
    free(dbp);

    return ret;
}

/*
 *	Refresh the struct db structure, releasing any allocated resources.
 * This does most of the work of closing files now because refresh
 * is what is used during abort processing (since we can't destroy
 * the actual handle) and during abort processing, we may have a
 * fully opened handle.
 */
int __db_refresh(struct db *dbp, DB_TXN *txn, uint32_t flags, int *deferred_closep, int reuse)
{
    struct db *sdbp;
    DBC *dbc;
    DB_FOREIGN_INFO *f_info, *tmp;
    DB_LOCKER *locker;
    DB_LOCKREQ lreq;
    REGENV *renv;
    uint32_t cq_i, save_flags;
    int resync, ret, t_ret;

    ret = 0;

    ENV *env = dbp->env;
    REGINFO *infop = env->env_reginfo;
    if (infop != NULL)
        renv = infop->primary;
    else
        renv = NULL;

    /*
     * If this dbp is not completely open, avoid trapping by trying to
     * sync without an mpool file.
     */
    if (dbp->mpf == NULL)
        flags_set(&flags, DB_NOSYNC);

    /* If never opened, or not currently open, it's easy. */
    if (!f_isset(dbp->flags, DB_AM_OPEN_CALLED))
        goto never_opened;

    /*
     * If we have any secondary indices, disassociate them from us.
     * We don't bother with the mutex here;  it only protects some
     * of the ops that will make us core-dump mid-close anyway, and
     * if you're trying to do something with a secondary *while* you're
     * closing the primary, you deserve what you get.  The disassociation
     * is mostly done just so we can close primaries and secondaries in
     * any order--but within one thread of control.
     */
    LIST_FOREACH(sdbp, &dbp->s_secondaries, s_links)
    {
        LIST_REMOVE(sdbp, s_links);
        if ((t_ret = __db_disassociate(sdbp)) != 0 && ret == 0)
            ret = t_ret;
    }
    if (f_isset(dbp->flags, DB_AM_SECONDARY))
        LIST_REMOVE(dbp, s_links);

    /*
     * Disassociate ourself from any databases using us as a foreign key
     * database by clearing the referring db's pointer.  Reclaim memory.
     */
    f_info = LIST_FIRST(&dbp->f_primaries);
    while (f_info != NULL) {
        tmp = LIST_NEXT(f_info, f_links);
        LIST_REMOVE(f_info, f_links);
        f_info->dbp->s_foreign = NULL;
        free(f_info);
        f_info = tmp;
    }

    if (dbp->s_foreign != NULL && (t_ret = __db_disassociate_foreign(dbp)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * Sync the underlying access method.  Do before closing the cursors
     * because struct db->sync allocates cursors in order to write Recno backing
     * source text files.
     *
     * Sync is slow on some systems, notably Solaris filesystems where the
     * entire buffer cache is searched.  If we're in recovery, don't flush
     * the file, it's not necessary.
     */
    if (!flags_isset(flags, DB_NOSYNC) && !f_isset(dbp->flags, DB_AM_DISCARD | DB_AM_RECOVER) &&
        (t_ret = __db_sync(dbp)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * Go through the active cursors, unregister each cursor from its
     * transaction if any, and call the cursor recycle routine,
     * which resolves pending operations and moves the cursors onto the
     * free list.  Then, walk the free list and call the cursor destroy
     * routine.  Note that any failure on a close is considered "really
     * bad" and we just break out of the loop and force forward.
     */
    resync = 0;
    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++)
        if (cq_active_first(&dbp->cq_parts[cq_i].active_queue) != NULL) {
            resync = 1;
            break;
        }
    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++)
        while ((dbc = cq_active_first(&dbp->cq_parts[cq_i].active_queue)) != NULL) {
            if (dbc->txn != NULL)
                txn_cursors_remove(&(dbc->txn->my_cursors), dbc);

            t_ret = __dbc_close(dbc);
            if (t_ret != 0) {
                if (ret == 0)
                    ret = t_ret;
                break;
            }
        }

    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++)
        while ((dbc = cq_free_first(&dbp->cq_parts[cq_i].free_queue)) != NULL)
            if ((t_ret = __dbc_destroy(dbc)) != 0) {
                if (ret == 0)
                    ret = t_ret;
                break;
            }

    /*
     * Close any outstanding join cursors.  Join cursors destroy themselves
     * on close and have no separate destroy routine.  We don't have to set
     * the resync flag here, because join cursors aren't write cursors.
     */
    while ((dbc = cq_join_first(&dbp->join_queue)) != NULL)
        if ((t_ret = __db_join_close(dbc)) != 0) {
            if (ret == 0)
                ret = t_ret;
            break;
        }

    /*
     * Sync the memory pool, even though we've already called struct db->sync,
     * because closing cursors can dirty pages by deleting items they
     * referenced.
     *
     * Sync is slow on some systems, notably Solaris filesystems where the
     * entire buffer cache is searched.  If we're in recovery, don't flush
     * the file, it's not necessary.
     */
    if (resync && !flags_isset(flags, DB_NOSYNC) && !f_isset(dbp->flags, DB_AM_DISCARD | DB_AM_RECOVER) &&
        (t_ret = __memp_fsync(dbp->mpf)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * If there is a file extension watermark associated with this
     * database, we don't need it any more.
     */
    __txn_remove_fe_watermark(txn, dbp);

never_opened:
    do { if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_lock(env, env->env_mtx_dblist, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
    /*
     * At this point, we haven't done anything to render the struct db handle
     * unusable, at least by a transaction abort.  Take the opportunity
     * now to log the file close if we have initialized the logging
     * information.  If this log fails and we're in a transaction,
     * we have to bail out of the attempted close; we'll need a dbp in
     * order to successfully abort the transaction, and we can't conjure
     * a new one up because we haven't gotten out the dbreg_register
     * record that represents the close.  In this case, we put off
     * actually closing the dbp until we've performed the abort.
     */
    if (!reuse && env_logging_on(dbp->env) && dbp->log_filename != NULL) {
        /*
         * Discard the log file id, if any.  We want to log the close
         * if and only if this is not a recovery dbp or a client dbp,
         * or a dead dbp handle.
         */
        DB_ASSERT(env, renv != NULL);
        if (f_isset(dbp->flags, DB_AM_RECOVER) || IS_REP_CLIENT(env) ||
            dbp->timestamp != renv->rep_timestamp) {
            if ((t_ret = __dbreg_revoke_id(dbp, 0, DB_LOGFILEID_INVALID)) == 0 && ret == 0)
                ret = t_ret;
            if ((t_ret = __dbreg_teardown(dbp)) != 0 && ret == 0)
                ret = t_ret;
        } else {
            if ((t_ret = __dbreg_close_id(dbp, txn, DBREG_CLOSE)) != 0 && txn != NULL) {
                if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_dblist) != 0)
                    return DB_RUNRECOVERY;
                /*
                 * We're in a txn and the attempt to log the
                 * close failed;  let the txn subsystem know
                 * that we need to destroy this dbp once we're
                 * done with the abort, then bail from the
                 * close.
                 *
                 * Note that if the attempt to put off the
                 * close -also- fails--which it won't unless
                 * we're out of heap memory--we're really
                 * screwed.  Panic.
                 */
                ret = __txn_closeevent(env, txn, dbp);
                if (ret != 0)
                    return (__env_panic(env, ret));
                if (deferred_closep != NULL)
                    *deferred_closep = 1;
                return t_ret;
            }
            /*
             * If dbreg_close_id failed and we were not in a
             * transaction, then we need to finish this close
             * because the caller can't do anything with the
             * handle after we return an error.  We rely on
             * dbreg_close_id to mark the entry in some manner
             * so that we do not do a clean shutdown of this
             * environment.  If shutdown isn't clean, then the
             * application *must* run recovery and that will
             * generate the RCLOSE record.
             */
        }
    }

    /* Close any handle we've been holding since the open.  */
    if (dbp->saved_open_fhp != NULL && (t_ret = __os_closehandle(env, dbp->saved_open_fhp)) != 0 &&
        ret == 0)
        ret = t_ret;

    /*
     * Remove this struct db handle from the ENV's dblist, if it's been added.
     *
     * Close our reference to the underlying cache while locked, we don't
     * want to race with a thread searching for our underlying cache link
     * while opening a struct db handle.
     *
     * The struct db handle may not yet have been added to the ENV list, don't
     * blindly call the underlying TAILQ_REMOVE macro.  Explicitly reset
     * the field values to NULL so that we can't call TAILQ_REMOVE twice.
     */
    if (!reuse && (dbp->dblistlinks.tqe_next != NULL || dbp->dblistlinks.tqe_prev != NULL)) {
        dblist_remove(&env->env_dblist, dbp);
        dbp->dblistlinks.tqe_next = NULL;
        dbp->dblistlinks.tqe_prev = NULL;
    }

    /* Close the memory pool file handle. */
    if (dbp->mpf != NULL) {
        if ((t_ret = __memp_fclose(dbp->mpf, f_isset(dbp->flags, DB_AM_DISCARD) ? DB_MPOOL_DISCARD : 0)) !=
                0 &&
            ret == 0)
            ret = t_ret;
        dbp->mpf = NULL;
        if (reuse && (t_ret = __memp_fcreate(env, &dbp->mpf)) != 0 && ret == 0)
            ret = t_ret;
    }

    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_dblist) != 0)
        return DB_RUNRECOVERY;

    /*
     * Call the access specific close function.
     *
     * We do this here rather than in __db_close as we need to do this when
     * aborting an open so that file descriptors are closed and abort of
     * renames can succeed on platforms that lock open files (such as
     * Windows).  In particular, we need to ensure that all the extents
     * associated with a queue are closed so that queue renames can be
     * aborted.
     *
     * It is also important that we do this before releasing the handle
     * lock, because dbremove and dbrename assume that once they have the
     * handle lock, it is safe to modify the underlying file(s).
     *
     * !!!
     * Because of where these functions are called in the struct db handle close
     * process, these routines can't do anything that would dirty pages or
     * otherwise affect closing down the database.  Specifically, we can't
     * abort and recover any of the information they control.
     */
#ifdef HAVE_PARTITION
    if (dbp->p_internal != NULL && (t_ret = __partition_close(dbp, txn, flags)) != 0 && ret == 0)
        ret = t_ret;
#endif
    if ((t_ret = __bam_db_close(dbp)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __ham_db_close(dbp)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __heap_db_close(dbp)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __qam_db_close(dbp, dbp->flags)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * !!!
     * At this point, the access-method specific information has been
     * freed.  From now on, we can use the dbp, but not touch any
     * access-method specific data.
     */

    if (!reuse && dbp->locker != NULL) {
        /* We may have pending trade operations on this dbp. */
        if (txn == NULL)
            txn = dbp->cur_txn;
        if (txn_is_real(txn))
            __txn_remlock(env, txn, &dbp->handle_lock, dbp->locker);

        /* We may be holding the handle lock; release it. */
        lreq.op = DB_LOCK_PUT_ALL;
        lreq.obj = NULL;
        if ((t_ret = __lock_vec(env, dbp->locker, 0, &lreq, 1, NULL)) != 0 && ret == 0)
            ret = t_ret;

        if ((t_ret = __lock_id_free(env, dbp->locker)) != 0 && ret == 0)
            ret = t_ret;
        dbp->locker = NULL;
        lock_init(&dbp->handle_lock);
    }

    /*
     * If this is a temporary file (un-named in-memory file), then
     * discard the locker ID allocated as the fileid.
     */
    if (env_locking_on(env) && f_isset(dbp->flags, DB_AM_INMEM) && !dbp->preserve_fid &&
        *(uint32_t *)dbp->fileid != DB_LOCK_INVALIDID) {
        t_ret = __lock_getlocker(env->env_lk_handle, *(uint32_t *)dbp->fileid, 0, &locker);
        if (t_ret == 0)
            t_ret = __lock_id_free(env, locker);
        if (ret == 0)
            ret = t_ret;
    }

    if (reuse) {
        /*
         * If we are reusing this dbp, then we're done now. Re-init
         * the handle, preserving important flags, and then return.
         * This code is borrowed from __db_init, which does more
         * than we can do here.
         */
        save_flags = f_isset(dbp->flags, DB_AM_INMEM | DB_AM_RDONLY | DB_AM_TXN);

        ret = __bam_db_create(dbp);
        if (ret != 0)
            return ret;
        ret = __ham_db_create(dbp);
        if (ret != 0)
            return ret;
        ret = __heap_db_create(dbp);
        if (ret != 0)
            return ret;
        ret = __qam_db_create(dbp);
        if (ret != 0)
            return ret;

        /* Restore flags */
        dbp->flags = dbp->orig_flags | save_flags;

        if (fld_isset(save_flags, DB_AM_INMEM)) {
            /*
             * If this is inmem, then it may have a fileid
             * even if it was never opened, and we need to
             * clear out that fileid.
             */
            memset(dbp->fileid, 0, sizeof(dbp->fileid));
            MAKE_INMEM(dbp);
        }
        return ret;
    }

    dbp->type = DB_UNKNOWN;

    /*
     * The thread mutex may have been invalidated in __dbreg_close_id if the
     * fname refcount did not go to 0. If not, discard the thread mutex.
     */
    if ((t_ret = __mutex_free(env, &dbp->mutex)) != 0 && ret == 0)
        ret = t_ret;

    /* Discard the per-partition cursor-queue mutexes (if allocated). */
    {
        uint32_t cqi;

        for (cqi = 0; cqi < DB_CURSOR_NPART; cqi++)
            if ((t_ret = __mutex_free(env, &dbp->cq_parts[cqi].mutex)) != 0 && ret == 0)
                ret = t_ret;
    }

    /* Discard any memory allocated for the file and database names. */
    if (dbp->fname != NULL) {
        free(dbp->fname);
        dbp->fname = NULL;
    }
    if (dbp->dname != NULL) {
        free(dbp->dname);
        dbp->dname = NULL;
    }

    /* Discard any memory used to store returned data. */
    if (dbp->my_rskey.data != NULL)
        free(dbp->my_rskey.data);
    if (dbp->my_rkey.data != NULL)
        free(dbp->my_rkey.data);
    if (dbp->my_rdata.data != NULL)
        free(dbp->my_rdata.data);

    /* For safety's sake;  we may refresh twice. */
    memset(&dbp->my_rskey, 0, sizeof(DBT));
    memset(&dbp->my_rkey, 0, sizeof(DBT));
    memset(&dbp->my_rdata, 0, sizeof(DBT));

    /* Clear out fields that normally get set during open. */
    memset(dbp->fileid, 0, sizeof(dbp->fileid));
    dbp->adj_fileid = 0;
    dbp->meta_pgno = 0;
    dbp->cur_locker = NULL;
    dbp->cur_txn = NULL;
    dbp->associate_locker = NULL;
    dbp->open_flags = 0;

    /*
     * If we are being refreshed with a txn specified, then we need
     * to make sure that we clear out the lock handle field, because
     * releasing all the locks for this transaction will release this
     * lock and we don't want close to stumble upon this handle and
     * try to close it.
     */
    if (txn != NULL)
        lock_init(&dbp->handle_lock);

    /* Reset flags to whatever the user configured. */
    dbp->flags = dbp->orig_flags;

    return ret;
}

/*
 *	Destroy the association between a given secondary and its primary.
 */
static int __db_disassociate(struct db *sdbp)
{
    DBC *dbc;
    uint32_t cq_i;
    int ret, t_ret;

    ret = 0;

    sdbp->s_callback = NULL;
    sdbp->s_primary = NULL;
    sdbp->get = sdbp->stored_get;
    sdbp->close = sdbp->stored_close;

    /*
     * Complain, but proceed, if we have any active cursors.  (We're in
     * the middle of a close, so there's really no turning back.)
     */
    if (sdbp->s_refcnt != 1 || __db_cq_active_any(sdbp) || cq_join_first(&sdbp->join_queue) != NULL) {
        __db_errx(sdbp->env,
                  DB_STR("0674",
                         "Closing a primary struct db while a secondary struct db has active cursors is unsafe"));
        ret = EINVAL;
    }
    sdbp->s_refcnt = 0;

    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++)
        while ((dbc = cq_free_first(&sdbp->cq_parts[cq_i].free_queue)) != NULL)
            if ((t_ret = __dbc_destroy(dbc)) != 0 && ret == 0)
                ret = t_ret;

    f_clear(&sdbp->flags, DB_AM_SECONDARY);
    return ret;
}

/*
 *     Destroy the association between a given secondary and its foreign.
 */
static int __db_disassociate_foreign(struct db *sdbp)
{
    DB_FOREIGN_INFO *f_info, *tmp;
    int ret;

    if (sdbp->s_foreign == NULL)
        return 0;
    ret = __os_malloc(sdbp->env, sizeof(DB_FOREIGN_INFO), &tmp);
    if (ret != 0)
        return ret;

    struct db *fdbp = sdbp->s_foreign;
    ret = 0;
    f_info = LIST_FIRST(&fdbp->f_primaries);
    while (f_info != NULL) {
        tmp = LIST_NEXT(f_info, f_links);
        if (f_info->dbp == sdbp) {
            LIST_REMOVE(f_info, f_links);
            free(f_info);
        }
        f_info = tmp;
    }

    return ret;
}

/*
 *	Log a meta-data or root page during a subdatabase create operation.
 */
int __db_log_page(struct db *dbp, DB_TXN *txn, struct db_lsn *lsn, db_pgno_t pgno, PAGE *page)
{
    DBT page_dbt;
    struct db_lsn new_lsn;

    if (!env_logging_on(dbp->env) || txn == NULL)
        return 0;

    memset(&page_dbt, 0, sizeof(page_dbt));
    page_dbt.size = dbp->pgsize;
    page_dbt.data = page;

    int ret = __crdel_metasub_log(dbp, txn, &new_lsn,
                              f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0, pgno,
                              &page_dbt, lsn);

    if (ret == 0)
        page->lsn = new_lsn;
    return ret;
}

/* Find the first matching handle without type-punning queue structs. */
static struct db *dblist_first_match(const struct __dblist *head, struct db *dbp)
{
    struct db *first = dbp;

    while (first->dblistlinks.tqe_prev != &head->tqh_first) {
        struct db *prev = (void *)((char *)first->dblistlinks.tqe_prev -
                            offsetof(struct db, dblistlinks.tqe_next));
        if (prev->adj_fileid != dbp->adj_fileid)
            break;
        first = prev;
    }
    return first;
}

/*
 *	Walk all cursors for a database.
 */
int __db_walk_cursors(struct db *dbp, DBC *my_dbc,
    int (*func)(DBC *, DBC *, uint32_t *, db_pgno_t, uint32_t, void *), uint32_t *countp,
    db_pgno_t pgno, uint32_t indx, void *args)
{
    struct db *ldbp;
    DBC *dbc;

    ENV *env = dbp->env;
    int ret = 0;

    /*
     * SHARED, not exclusive.  mtx_dblist guards the shape of env->env_dblist --
     * the dblistlinks pointers we are about to follow -- and nothing else.
     * The cursor queues each have their own per-partition mutex, and the
     * callback mutates only cursor state, never the handle list.  So this
     * walk is a pure READER of the list, and readers can run concurrently.
     *
     * This is the whole of the P4 fix.  Every B-tree insert reaches here via
     * __bam_iitem -> __bam_ca_di, so taking the list latch exclusively made
     * one environment-wide mutex serialize the entire write path, and the
     * per-partition CQ_LOCKs -- acquired inside it -- bought nothing.
     * Measured: __bam_ca_di was 25.58% of all time at 32 threads, and
     * throughput peaked at 2 threads and fell 49% by 96.
     *
     * Handle lifetime: it is safe to keep reading ldbp after dropping
     * nothing (we hold the latch shared for the whole walk).  A handle is
     * unlinked from dblist in __db_refresh under the SAME latch, which it
     * takes exclusively, so it cannot be unlinked while any reader holds it
     * shared.  See the block comment above the exclusive acquisition there.
     */
    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_readlock(env, env->env_mtx_dblist, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    ldbp = dblist_first_match(&env->env_dblist, dbp);
    for (*countp = 0; ldbp != NULL && ldbp->adj_fileid == dbp->adj_fileid;
         ldbp = dblist_next(ldbp)) {
        uint32_t cq_i;

        for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++) {
            struct __cq_part *cqp = &ldbp->cq_parts[cq_i];

loop:
            CQ_LOCK(env, cqp);
            for (dbc = cq_active_first(&cqp->active_queue); dbc != NULL;
                 dbc = cursorq_next(dbc)) {
                if ((ret = (func)(dbc, my_dbc, countp, pgno, indx, args)) != 0)
                    break;
            }
            /*
             * The callback uses DB_LOCK_NOTGRANTED to say "I had to
             * drop the queue mutex, so the queue may have changed
             * under you -- rescan from the top".  It does NOT mean
             * the mutex is still held: the callback released it and
             * did not retake it, so we must NOT unlock here before
             * looping.  The three callbacks that do this
             * (__bam_ca_dup_func, __bam_ca_undodup_func,
             * __ham_chgpg_recover_func) each have to drop it because
             * they call __db_cursor_int/__dbc_close, which take the
             * partition mutex of the very handle being walked.
             *
             * Those callbacks release the partition mutex via
             * CQ_UNLOCK(DB_CURSOR_PART(dbc)) -- the mutex this loop
             * actually holds.  Before this change they released
             * dbp->mutex, which is the mutex this walk held BEFORE
             * the cursor queues were sharded and which it has not
             * held since; on a DB_THREAD handle that unlocked a
             * mutex the thread did not own and left the partition
             * mutex held across a re-entrant acquisition of itself.
             */
            if (ret == DB_LOCK_NOTGRANTED) {
                ret = 0;
                goto loop;
            }
            CQ_UNLOCK(env, cqp);
            if (ret != 0)
                break;
        }
        if (ret != 0)
            break;
    }
    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_dblist) != 0)
        return DB_RUNRECOVERY;
    return ret;
}

/*
 *	Create the backup file name for a given file.
 */
#undef BACKUP_PREFIX
#define BACKUP_PREFIX "__db."

#undef MAX_INT_TO_HEX
#define MAX_INT_TO_HEX 8

int __db_backup_name(ENV *env, const char *name, DB_TXN *txn, char **backup)
{
    uint32_t id;
    int ret;
    char *p, *retp;

    *backup = NULL;

    /*
     * Part of the name may be a full path, so we need to make sure that
     * we allocate enough space for it, even in the case where we don't
     * use the entire filename for the backup name.
     */
    size_t len = strlen(name) + strlen(BACKUP_PREFIX) + 2 * MAX_INT_TO_HEX + 1;
    ret = __os_malloc(env, len, &retp);
    if (ret != 0)
        return ret;

    /*
     * Create the name.  Backup file names are in one of 2 forms: in a
     * transactional env "__db.TXNID.ID", where ID is a random number,
     * and in any other env "__db.FILENAME".
     *
     * In addition, the name passed may contain an env-relative path.
     * In that case, put the "__db." in the right place (in the last
     * component of the pathname).
     *
     * There are four cases here:
     *	1. simple path w/out transaction
     *	2. simple path + transaction
     *	3. multi-component path w/out transaction
     *	4. multi-component path + transaction
     */
    p = __db_rpath(name);
    if (txn_is_real(txn)) {
        __os_unique_id(env, &id);
        if (p == NULL) /* Case 2. */
            snprintf(retp, len, "%s%x.%x", BACKUP_PREFIX, txn->txnid, id);
        else /* Case 4. */
            snprintf(retp, len, "%.*s%x.%x", (int)(p - name) + 1, name, txn->txnid, id);
    } else {
        if (p == NULL) /* Case 1. */
            snprintf(retp, len, "%s%s", BACKUP_PREFIX, name);
        else /* Case 3. */
            snprintf(retp, len, "%.*s%s%s", (int)(p - name) + 1, name, BACKUP_PREFIX, p + 1);
    }

    *backup = retp;
    return 0;
}

#ifdef CONFIG_TEST
/*
 *	Create a copy of all backup files and our "main" struct db.
 */
int __db_testcopy(env, dbp, name)
ENV *env;
struct db *dbp;
const char *name;
{
    DB_MPOOL *dbmp;
    DB_MPOOLFILE *mpf;

    DB_ASSERT(env, dbp != NULL || name != NULL);

    if (name == NULL) {
        dbmp = env->mp_handle;
        mpf = dbp->mpf;
        name = R_ADDR(dbmp->reginfo, mpf->mfp->path_off);
    }

    if (dbp != NULL && dbp->type == DB_QUEUE)
        return (__qam_testdocopy(dbp, name));
    else
#ifdef HAVE_PARTITION
        if (dbp != NULL && DB_IS_PARTITIONED(dbp))
        return (__part_testdocopy(dbp, name));
    else
#endif
        return (__db_testdocopy(env, name));
}

static int __qam_testdocopy(dbp, name)
struct db *dbp;
const char *name;
{
    DB_THREAD_INFO *ip;
    QUEUE_FILELIST *filelist, *fp;
    int ret;
    char buf[DB_MAXPATHLEN], *dir;

    filelist = NULL;
    if ((ret = __db_testdocopy(dbp->env, name)) != 0)
        return ret;

    /* Call env_enter() to get a valid DB_THREAD_INFO */
    int enter_ret = env_enter(dbp->env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    if (dbp->mpf != NULL && (ret = __qam_gen_filelist(dbp, ip, &filelist)) != 0)
        goto done;

    if (filelist == NULL)
        return 0;
    dir = ((QUEUE *)dbp->q_internal)->dir;
    for (fp = filelist; fp->mpf != NULL; fp++) {
        snprintf(buf, sizeof(buf), QUEUE_EXTENT, dir, name, fp->id);
        if ((ret = __db_testdocopy(dbp->env, buf)) != 0)
            return ret;
    }

done:
    free(filelist);
    return 0;
}

/*
 *	Create a copy of all backup files and our "main" struct db.
 */
int __db_testdocopy(env, name)
ENV *env;
const char *name;
{
    size_t len;
    int dircnt, i, ret;
    char *copy, **namesp, *p, *real_name;

    dircnt = 0;
    copy = NULL;
    namesp = NULL;

    /* Create the real backing file name. */
    if ((ret = __db_appname(env, DB_APP_DATA, name, NULL, &real_name)) != 0)
        return ret;

    /*
     * !!!
     * There are tests that attempt to copy non-existent files.  I'd guess
     * it's a testing bug, but I don't have time to figure it out.  Block
     * the case here.
     */
    if (__os_exists(env, real_name, NULL) != 0) {
        free(real_name);
        return 0;
    }

    /*
     * Copy the file itself.
     *
     * Allocate space for the file name, including adding an ".afterop" and
     * trailing nul byte.
     */
    len = strlen(real_name) + sizeof(".afterop");
    if ((ret = __os_malloc(env, len, &copy)) != 0)
        goto err;
    snprintf(copy, len, "%s.afterop", real_name);
    if ((ret = __db_makecopy(env, real_name, copy)) != 0)
        goto err;

    /*
     * Get the directory path to call __os_dirlist().
     */
    if ((p = __db_rpath(real_name)) != NULL)
        *p = '\0';
    if ((ret = __os_dirlist(env, real_name, 0, &namesp, &dircnt)) != 0)
        goto err;

    /*
     * Walk the directory looking for backup files.  Backup file names in
     * transactional environments are of the form:
     *
     *	BACKUP_PREFIX.TXNID.ID
     */
    for (i = 0; i < dircnt; i++) {
        /* Check for a related backup file name. */
        if (strncmp(namesp[i], BACKUP_PREFIX, sizeof(BACKUP_PREFIX) - 1) != 0)
            continue;
        p = namesp[i] + sizeof(BACKUP_PREFIX);
        p += strspn(p, "0123456789ABCDEFabcdef");
        if (*p != '.')
            continue;
        ++p;
        p += strspn(p, "0123456789ABCDEFabcdef");
        if (*p != '\0')
            continue;

        /*
         * Copy the backup file.
         *
         * Allocate space for the file name, including adding a
         * ".afterop" and trailing nul byte.
         */
        if (real_name != NULL) {
            free(real_name);
            real_name = NULL;
        }
        if ((ret = __db_appname(env, DB_APP_DATA, namesp[i], NULL, &real_name)) != 0)
            goto err;
        if (copy != NULL) {
            free(copy);
            copy = NULL;
        }
        len = strlen(real_name) + sizeof(".afterop");
        if ((ret = __os_malloc(env, len, &copy)) != 0)
            goto err;
        snprintf(copy, len, "%s.afterop", real_name);
        if ((ret = __db_makecopy(env, real_name, copy)) != 0)
            goto err;
    }

err:
    if (namesp != NULL)
        __os_dirfree(namesp, dircnt);
    if (copy != NULL)
        free(copy);
    if (real_name != NULL)
        free(real_name);
    return ret;
}

static int __db_makecopy(env, src, dest)
ENV *env;
const char *src, *dest;
{
    DB_FH *rfhp, *wfhp;
    size_t rcnt, wcnt;
    int ret;
    char *buf;

    rfhp = wfhp = NULL;

    if ((ret = __os_malloc(env, 64 * 1024, &buf)) != 0)
        goto err;

    if ((ret = __os_open(env, src, 0, DB_OSO_RDONLY, DB_MODE_600, &rfhp)) != 0)
        goto err;
    if ((ret = __os_open(env, dest, 0, DB_OSO_CREATE | DB_OSO_TRUNC, DB_MODE_600, &wfhp)) != 0)
        goto err;

    for (;;) {
        if ((ret = __os_read(env, rfhp, buf, sizeof(buf), &rcnt)) != 0)
            goto err;
        if (rcnt == 0)
            break;
        if ((ret = __os_write(env, wfhp, buf, sizeof(buf), &wcnt)) != 0)
            goto err;
    }

    if (0) {
err:
        __db_err(env, ret, "__db_makecopy: %s -> %s", src, dest);
    }

    if (buf != NULL)
        free(buf);
    if (rfhp != NULL)
        (void)__os_closehandle(env, rfhp);
    if (wfhp != NULL)
        (void)__os_closehandle(env, wfhp);
    return ret;
}
#endif

struct db *dblist_next(const struct db *elem)
{
    return elem->dblistlinks.tqe_next;
}

struct db *dblist_first(const struct __dblist *head)
{
    return head->tqh_first;
}

void dblist_insert_head(struct __dblist *head, struct db *elem)
{
    elem->dblistlinks.tqe_next = head->tqh_first;
    if (elem->dblistlinks.tqe_next != NULL)
        head->tqh_first->dblistlinks.tqe_prev = &elem->dblistlinks.tqe_next;
    else
        head->tqh_last = &elem->dblistlinks.tqe_next;
    head->tqh_first = elem;
    elem->dblistlinks.tqe_prev = &head->tqh_first;
}

void dblist_insert_after(struct __dblist *head, struct db *after,
    struct db *elem)
{
    elem->dblistlinks.tqe_next = after->dblistlinks.tqe_next;
    if (elem->dblistlinks.tqe_next != NULL)
        elem->dblistlinks.tqe_next->dblistlinks.tqe_prev = &elem->dblistlinks.tqe_next;
    else
        head->tqh_last = &elem->dblistlinks.tqe_next;
    after->dblistlinks.tqe_next = elem;
    elem->dblistlinks.tqe_prev = &after->dblistlinks.tqe_next;
}

void dblist_remove(struct __dblist *head, struct db *elem)
{
    if (elem->dblistlinks.tqe_next != NULL)
        elem->dblistlinks.tqe_next->dblistlinks.tqe_prev = elem->dblistlinks.tqe_prev;
    else
        head->tqh_last = elem->dblistlinks.tqe_prev;
    *elem->dblistlinks.tqe_prev = elem->dblistlinks.tqe_next;
}

void dblist_init(struct __dblist *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

/*
 * Bulk DBTs store payloads from the beginning of the buffer and a table
 * of native-endian uint32_t words from the end. The cursor points at the
 * next entry (when reading) or the terminator (when writing).
 *
 * The words need not be aligned; use memcpy to access them.
 */
static uint32_t bulk_read_word(const uint8_t *p)
{
    uint32_t value;
    memcpy(&value, p, sizeof(value));
    return value;
}

static void bulk_write_word(uint8_t *p, uint32_t value)
{
    memcpy(p, &value, sizeof(value));
}

void *db_multiple_init(const DBT *dbt)
{
    if (dbt->data == NULL || dbt->ulen < sizeof(uint32_t))
        return NULL;
    return (uint8_t *)dbt->data + dbt->ulen - sizeof(uint32_t);
}

void db_multiple_next(void **pointer, const DBT *dbt, void **data, uint32_t *len)
{
    uint8_t *p = *pointer;

    *data = NULL;
    *len = 0;
    if (p == NULL || bulk_read_word(p) == UINT32_MAX) {
        *pointer = NULL;
        return;
    }

    uint32_t off = bulk_read_word(p);
    *len = bulk_read_word(p - sizeof(uint32_t));
    if (*len != 0 || off != 0)
        *data = (uint8_t *)dbt->data + off;
    *pointer = p - 2 * sizeof(uint32_t);
}

void db_multiple_key_next(void **pointer, const DBT *dbt, void **key,
    uint32_t *keylen, void **data, uint32_t *datalen)
{
    uint8_t *p = *pointer;

    *key = *data = NULL;
    *keylen = *datalen = 0;
    if (p == NULL || bulk_read_word(p) == UINT32_MAX) {
        *pointer = NULL;
        return;
    }

    *key = (uint8_t *)dbt->data + bulk_read_word(p);
    *keylen = bulk_read_word(p - sizeof(uint32_t));
    *data = (uint8_t *)dbt->data + bulk_read_word(p - 2 * sizeof(uint32_t));
    *datalen = bulk_read_word(p - 3 * sizeof(uint32_t));
    *pointer = p - 4 * sizeof(uint32_t);
}

void db_multiple_recno_next(void **pointer, const DBT *dbt, db_recno_t *recno,
    void **data, uint32_t *len)
{
    uint8_t *p = *pointer;

    *recno = 0;
    *data = NULL;
    *len = 0;
    if (p == NULL || bulk_read_word(p) == 0) {
        *pointer = NULL;
        return;
    }

    *recno = bulk_read_word(p);
    *data = (uint8_t *)dbt->data + bulk_read_word(p - sizeof(uint32_t));
    *len = bulk_read_word(p - 2 * sizeof(uint32_t));
    *pointer = p - 3 * sizeof(uint32_t);
}

static void *bulk_write_init(DBT *dbt, uint32_t terminator)
{
    uint8_t *p = db_multiple_init(dbt);
    dbt->flags |= DB_DBT_BULK;
    if (p != NULL)
        bulk_write_word(p, terminator);
    return p;
}

void *db_multiple_write_init(DBT *dbt)
{
    return bulk_write_init(dbt, UINT32_MAX);
}

void *db_multiple_recno_write_init(DBT *dbt)
{
    return bulk_write_init(dbt, 0);
}

/*
 * Find room for metadata, two payloads (one may be empty), and the
 * new terminator. On failure the cursor and buffer remain unchanged.
 */
static bool bulk_reserve_space(const void *pointer, const DBT *dbt,
    size_t words, size_t keylen, size_t datalen, uint32_t *off)
{
    if (pointer == NULL)
        return false;

    const uint8_t *p = pointer;
    const uint8_t *base = dbt->data;
    size_t capacity = (size_t)(p - base);
    size_t metadata = words * sizeof(uint32_t);
    if (capacity < metadata)
        return false;
    capacity -= metadata;

    size_t start = 0;
    if (p != db_multiple_init(dbt)) {
        uint32_t prevlen = bulk_read_word(p + sizeof(uint32_t));
        uint32_t prevoff = bulk_read_word(p + 2 * sizeof(uint32_t));
        if (prevoff > capacity || prevlen > capacity - prevoff)
            return false;
        start = (size_t)prevoff + prevlen;
    }

    if (keylen > capacity - start || datalen > capacity - start - keylen)
        return false;

    *off = (uint32_t)start;
    return true;
}

void db_multiple_reserve_next(void **pointer, DBT *dbt, void **data, size_t len)
{
    uint32_t off;
    *data = NULL;
    if (!bulk_reserve_space(*pointer, dbt, 2, 0, len, &off))
        return;

    uint8_t *p = *pointer;
    *data = (uint8_t *)dbt->data + off;
    bulk_write_word(p, off);
    bulk_write_word(p - sizeof(uint32_t), (uint32_t)len);
    p -= 2 * sizeof(uint32_t);
    bulk_write_word(p, UINT32_MAX);
    *pointer = p;
}

void db_multiple_write_next(void **pointer, DBT *dbt, const void *data, size_t len)
{
    void *dest;
    db_multiple_reserve_next(pointer, dbt, &dest, len);
    if (dest == NULL)
        *pointer = NULL;
    else if (len != 0)
        memcpy(dest, data, len);
}

void db_multiple_key_reserve_next(void **pointer, DBT *dbt, void **key,
    size_t keylen, void **data, size_t datalen)
{
    uint32_t off;
    *key = *data = NULL;
    if (!bulk_reserve_space(*pointer, dbt, 4, keylen, datalen, &off))
        return;

    uint8_t *p = *pointer;
    *key = (uint8_t *)dbt->data + off;
    bulk_write_word(p, off);
    bulk_write_word(p - sizeof(uint32_t), (uint32_t)keylen);

    off += (uint32_t)keylen;
    *data = (uint8_t *)dbt->data + off;
    bulk_write_word(p - 2 * sizeof(uint32_t), off);
    bulk_write_word(p - 3 * sizeof(uint32_t), (uint32_t)datalen);
    p -= 4 * sizeof(uint32_t);
    bulk_write_word(p, UINT32_MAX);
    *pointer = p;
}

void db_multiple_key_write_next(void **pointer, DBT *dbt, const void *key,
    size_t keylen, const void *data, size_t datalen)
{
    void *destkey, *destdata;
    db_multiple_key_reserve_next(pointer, dbt, &destkey, keylen, &destdata, datalen);
    if (destkey == NULL) {
        *pointer = NULL;
        return;
    }
    if (keylen != 0)
        memcpy(destkey, key, keylen);
    if (datalen != 0)
        memcpy(destdata, data, datalen);
}

void db_multiple_recno_reserve_next(void **pointer, DBT *dbt, db_recno_t recno,
    void **data, size_t len)
{
    uint32_t off;
    *data = NULL;
    if (!bulk_reserve_space(*pointer, dbt, 3, 0, len, &off))
        return;

    uint8_t *p = *pointer;
    *data = (uint8_t *)dbt->data + off;
    bulk_write_word(p, recno);
    bulk_write_word(p - sizeof(uint32_t), off);
    bulk_write_word(p - 2 * sizeof(uint32_t), (uint32_t)len);
    p -= 3 * sizeof(uint32_t);
    bulk_write_word(p, 0);
    *pointer = p;
}

void db_multiple_recno_write_next(void **pointer, DBT *dbt, db_recno_t recno,
    const void *data, size_t len)
{
    void *dest;
    db_multiple_recno_reserve_next(pointer, dbt, recno, &dest, len);
    if (dest == NULL)
        *pointer = NULL;
    else if (len != 0)
        memcpy(dest, data, len);
}
