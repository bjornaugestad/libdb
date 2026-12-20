#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h" /* Required for diagnostic code. */
#include "dbinc/mp.h"
#include "dbinc/os_aio.h"
#include "dbinc/log.h"
#include "dbinc/txn.h"

#ifdef HAVE_DST
#include "sim_inject.h" /* DST planted-bug harness. */
#endif

static int __memp_pgwrite(struct __env *, DB_MPOOLFILE *, DB_MPOOL_HASH *, BH *);

/*
 *	Write the page associated with a given buffer header.
 */
int __memp_bhwrite(DB_MPOOL *dbmp, DB_MPOOL_HASH *hp, MPOOLFILE *mfp, BH *bhp, int open_extents)
{
    DB_MPOOLFILE *dbmfp;
    DB_MPREG *mpreg;
    int opened, ret;

    struct __env *env = dbmp->env;
    opened = 0;

    /*
     * If the file has been removed or is a closed temporary file, we're
     * done -- the page-write function knows how to handle the fact that
     * we don't have (or need!) any real file descriptor information.
     */
    if (mfp->deadfile)
        return (__memp_pgwrite(env, NULL, hp, bhp));

    /*
     * Walk the process' DB_MPOOLFILE list and find a file descriptor for
     * the file.  We also check that the descriptor is open for writing.
     */
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    for (dbmfp = dbmfq_first(&dbmp->dbmfq); dbmfp != NULL;
         dbmfp = dbmfq_next(dbmfp)) {
        if (dbmfp->mfp == mfp && !f_isset(dbmfp->flags, MP_READONLY)) {
            ++dbmfp->ref;
            break;
        }
    }
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
        return DB_RUNRECOVERY;

    if (dbmfp != NULL) {
        /*
         * Temporary files may not have been created.  We only handle
         * temporary files in this path, because only the process that
         * created a temporary file will ever flush buffers to it.
         */
        if (dbmfp->fhp == NULL) {
            /* We may not be allowed to create backing files. */
            if (mfp->no_backing_file) {
                --dbmfp->ref;
                return EPERM;
            }

            if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if (dbmfp->fhp == NULL) {
                ret = __db_tmp_open(env, f_isset((env->env_dbenv)->flags, DB_ENV_DIRECT_DB) ? DB_OSO_DIRECT : 0,
                                    &dbmfp->fhp);
            } else
                ret = 0;
            if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
                return DB_RUNRECOVERY;
            if (ret != 0) {
                __db_errx(env, DB_STR("3014", "unable to create temporary backing file"));
                --dbmfp->ref;
                return ret;
            }
        }

        goto pgwrite;
    }

    /*
     * There's no file handle for this file in our process.
     *
     * !!!
     * It's the caller's choice if we're going to open extent files.
     */
    if (!open_extents && f_isset(mfp->flags, MP_EXTENT))
        return EPERM;

    /*
     * !!!
     * Don't try to attach to temporary files.  There are two problems in
     * trying to do that.  First, if we have different privileges than the
     * process that "owns" the temporary file, we might create the backing
     * disk file such that the owning process couldn't read/write its own
     * buffers, e.g., memp_trickle running as root creating a file owned
     * as root, mode 600.  Second, if the temporary file has already been
     * created, we don't have any way of finding out what its real name is,
     * and, even if we did, it was already unlinked (so that it won't be
     * left if the process dies horribly).  This decision causes a problem,
     * however: if the temporary file consumes the entire buffer cache,
     * and the owner doesn't flush the buffers to disk, we could end up
     * with resource starvation, and the memp_trickle thread couldn't do
     * anything about it.  That's a pretty unlikely scenario, though.
     *
     * Note we should never get here when the temporary file in question
     * has already been closed in another process, in which case it should
     * be marked dead.
     */
    if (f_isset(mfp->flags, MP_TEMP) || mfp->no_backing_file)
        return EPERM;

    /*
     * It's not a page from a file we've opened.  If the file requires
     * application-specific input/output processing, see if this process
     * has ever registered information as to how to write this type of
     * file.  If not, there's nothing we can do.
     */
    if (mfp->ftype != 0 && mfp->ftype != DB_FTYPE_SET) {
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        LIST_FOREACH(mpreg, &dbmp->dbregq, q)
        if (mpreg->ftype == mfp->ftype)
            break;
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
            return DB_RUNRECOVERY;
        if (mpreg == NULL)
            return EPERM;
    }

    /*
     * Try and open the file, specifying the known underlying shared area.
     *
     * !!!
     * There's no negative cache, so we may repeatedly try and open files
     * that we have previously tried (and failed) to open.
     */
    ret = __memp_fcreate(env, &dbmfp);
    if (ret != 0)
        return ret;
    /*
     * The open will set MP_FLUSH and so we need to keep
     * a checkpoint from closing this before we finish with it.
     */
    dbmfp->ref++;
    opened = 1;
    if ((ret = __memp_fopen(dbmfp, mfp, NULL, NULL, DB_FLUSH | DB_DURABLE_UNKNOWN, 0,
                            mfp->pagesize)) != 0) {
        dbmfp->ref--;
        (void)__memp_fclose(dbmfp, 0);

        /*
         * Ignore any error if the file is marked dead, assume the file
         * was removed from under us.
         */
        if (!mfp->deadfile)
            return ret;

        dbmfp = NULL;
    }

pgwrite:
    MVCC_MPROTECT(bhp->buf, mfp->pagesize, PROT_READ | PROT_WRITE | PROT_EXEC);
    ret = __memp_pgwrite(env, dbmfp, hp, bhp);
    if (dbmfp == NULL)
        return ret;

    /*
     * Discard our reference, and, if we're the last reference, make sure
     * the file eventually gets closed.
     */
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if (!opened && dbmfp->ref == 1) {
        /*
         * If we are the last reference, then we need to mark
         * this as having been used to flush.  If this dbmf
         * has not been counted as a neutral reference do it.
         *
         * Getting the mfp mutex while holding the dbmp is
         * ok we never do it in the reverse order.
         */
        if (!f_isset(dbmfp->flags, MP_FLUSH)) {
            f_set(&dbmfp->flags, MP_FLUSH);
            if ((dbmfp->mfp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmfp->mfp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if (!f_isset(dbmfp->flags, MP_FOR_FLUSH)) {
                mfp->neutral_cnt++;
                f_set(&dbmfp->flags, MP_FOR_FLUSH);
            }
            if ((dbmfp->mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmfp->mfp->mutex) != 0)
                return DB_RUNRECOVERY;
        }
    } else
        --dbmfp->ref;
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
        return DB_RUNRECOVERY;

    return ret;
}

/*
 *	Read a page from a file.
 */
int __memp_pgread(DB_MPOOLFILE *dbmfp, BH *bhp, int can_create)
{
    size_t len, nr;
    int ret;

    struct __env *env = dbmfp->env;
    MPOOLFILE *mfp = dbmfp->mfp;
    uint32_t pagesize = mfp->pagesize;

    /* We should never be called with a dirty or unlocked buffer. */
    DB_ASSERT(env, !f16_isset((bhp)->flags, BH_DIRTY_CREATE | BH_FROZEN));
    DB_ASSERT(env, can_create || f16_isset((bhp)->flags, BH_TRASH) || !f16_isset((bhp)->flags, BH_DIRTY));
    DB_ASSERT(env, f16_isset((bhp)->flags, BH_EXCLUSIVE));

    /* Mark the buffer as in transition. */
    f16_set(&(bhp)->flags, BH_TRASH);

    /*
     * Temporary files may not yet have been created.  We don't create
     * them now, we create them when the pages have to be flushed.
     */
    nr = 0;
    if (dbmfp->fhp != NULL) {
        if ((ret = __os_io(env, DB_IO_READ, dbmfp->fhp, bhp->pgno, pagesize, 0, pagesize, bhp->buf,
                           &nr)) != 0)
            goto err;
    }

    /*
     * The page may not exist; if it doesn't, nr may well be 0, but we
     * expect the underlying OS calls not to return an error code in
     * this case.
     */
    if (nr < pagesize) {
        /*
         * Don't output error messages for short reads.  In particular,
         * struct db recovery processing may request pages never written to
         * disk or for which only some part have been written to disk,
         * in which case we won't find the page.  The caller must know
         * how to handle the error.
         */
        if (!can_create) {
            ret = DB_PAGE_NOTFOUND;
            goto err;
        }

        /* Clear any bytes that need to be cleared. */
        len = mfp->clear_len == DB_CLEARLEN_NOTSET ? pagesize : mfp->clear_len;
        memset(bhp->buf, 0, len);

#if !defined(NDEBUG) || defined(UMRW)
        /*
         * If we're running in diagnostic mode, corrupt any bytes on
         * the page that are unknown quantities for the caller.
         */
        if (len < pagesize)
            memset(bhp->buf + len, CLEAR_BYTE, pagesize - len);
#endif
        STAT_INC_VERB(env, mpool, page_create, mfp->stat.st_page_create, __memp_fn(dbmfp),
                      bhp->pgno);
    } else
        STAT_INC_VERB(env, mpool, page_in, mfp->stat.st_page_in, __memp_fn(dbmfp), bhp->pgno);

    /* Call any pgin function. */
    ret = mfp->ftype == 0 ? 0 : __memp_pg(dbmfp, bhp->pgno, bhp->buf, 1);

    /*
     * If no errors occurred, the data is now valid, clear the BH_TRASH
     * flag.
     */
    if (ret == 0)
        f16_clear(&(bhp)->flags, BH_TRASH);
err:
    return ret;
}

/*
 *	Everything before the page write: WAL flush, write-ahead verification,
 *	backup coordination, and pgout.  On return *do_iop is set if there is a
 *	page image (c->buf) to write; otherwise the caller skips the I/O and
 *	calls __memp_pgwrite_finish directly.  Returns 0 or an errno.
 */
static int __memp_pgwrite_prep(struct __env *env, DB_MPOOLFILE *dbmfp, DB_MPOOL_HASH *hp, BH *bhp,
    MEMP_PGW *c, int *do_iop)
{
    struct db_lsn lsn;

    memset(c, 0, sizeof(*c));
    c->env = env;
    c->dbmfp = dbmfp;
    c->hp = hp;
    c->bhp = bhp;
    *do_iop = 0;

    /* Another thread could have already written this buffer. */
    if (!f16_isset((bhp)->flags, BH_DIRTY))
        return 0;

    c->mfp = dbmfp == NULL ? NULL : dbmfp->mfp;
    int ret = 0;

    /* We should never be called with a frozen or trashed buffer. */
    DB_ASSERT(env, !f16_isset((bhp)->flags, BH_FROZEN | BH_TRASH));

    /* The underlying file may not exist; finish discards the dirty page. */
    if (c->mfp == NULL || c->mfp->deadfile)
        return 0;

    /* Ensure the page's log records are on disk (WAL). */
    if (env_logging_on(env) && c->mfp->lsn_off != DB_LSN_OFF_NOTSET && !IS_CLIENT_PGRECOVER(env)) {
        memcpy(&lsn, bhp->buf + c->mfp->lsn_off, sizeof(struct db_lsn));
        if (!lsn_is_not_logged(lsn) && (ret = __log_flush(env, &lsn)) != 0)
            return ret;

#ifndef NDEBUG
        if (!lsn_is_not_logged(lsn)) {
            DB_LOG *dblp = env->env_lg_handle;
            LOG *lp = dblp->reginfo.primary;

            if (!lp->db_log_inmemory && log_compare(&lp->s_lsn, &lsn) <= 0) {
                if (lp->mtx_flush != MUTEX_INVALID &&
                    mutex_lock(env, lp->mtx_flush, __FILE__, __LINE__) != 0)
                    return DB_RUNRECOVERY;
                DB_ASSERT(env, f_isset(env->env_dbenv->flags, DB_ENV_NOLOCKING) ||
                    log_compare(&lp->s_lsn, &lsn) > 0);
                if (lp->mtx_flush != MUTEX_INVALID && mutex_unlock(env, lp->mtx_flush) != 0)
                    return DB_RUNRECOVERY;
            }
        }
#endif
    }

#ifndef HAVE_ATOMICFILEREAD
    if (c->mfp->backup_in_progress != 0) {
        if ((c->mfp->mtx_write) != MUTEX_INVALID && mutex_readlock(env, c->mfp->mtx_write, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        if (bhp->pgno >= c->mfp->low_pgno && bhp->pgno <= c->mfp->high_pgno) {
            if ((c->mfp->mtx_write) != MUTEX_INVALID && mutex_unlock(env, c->mfp->mtx_write) != 0)
                return DB_RUNRECOVERY;
            return EAGAIN;
        }
        atomic_inc(&c->mfp->writers);
        c->writers_inced = 1;
        if ((c->mfp->mtx_write) != MUTEX_INVALID && mutex_unlock(env, c->mfp->mtx_write) != 0)
            return DB_RUNRECOVERY;
    } else {
        atomic_inc(&c->mfp->writers);
        c->writers_inced = 1;
    }
#endif

    /*
     * Call any pgout function.  With the page exclusive we reuse it;
     * otherwise copy it so others can read it while we write.
     */
    c->buf = bhp->buf;
    if (c->mfp->ftype != 0) {
        if (f16_isset((bhp)->flags, BH_EXCLUSIVE))
            f16_set(&(bhp)->flags, BH_TRASH);
        else {
            ret = __os_malloc(env, c->mfp->pagesize, &c->buf);
            if (ret != 0) {
                c->buf = NULL;
                return ret;
            }
            memcpy(c->buf, bhp->buf, c->mfp->pagesize);
        }
        ret = __memp_pg(dbmfp, bhp->pgno, c->buf, 0);
        if (ret != 0)
            return ret;
    }

    *do_iop = 1;
    return 0;
}

/*
 *	Everything after the page write: release the backup-writer count and
 *	page-image copy, update statistics on a successful write, and clear
 *	BH_DIRTY/BH_TRASH under the hash-bucket latch.  "did_io" is set if a
 *	write was actually issued; "io_ret" is its result (0 on success).
 */
static int __memp_pgwrite_finish(MEMP_PGW *c, int did_io, int io_ret)
{

    struct __env *env = c->env;
    BH *bhp = c->bhp;
    DB_MPOOL_HASH *hp = c->hp;
    int ret = io_ret;

#ifndef HAVE_ATOMICFILEREAD
    if (c->writers_inced)
        atomic_dec(&c->mfp->writers);
#endif

    if (did_io && ret == 0 && c->mfp != NULL) {
        STAT_INC_VERB(env, mpool, page_out, c->mfp->stat.st_page_out, __memp_fn(c->dbmfp),
                      bhp->pgno);
        if (bhp->pgno > c->mfp->last_flushed_pgno) {
            if ((c->mfp->mutex) != MUTEX_INVALID && mutex_lock(env, c->mfp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if (bhp->pgno > c->mfp->last_flushed_pgno)
                c->mfp->last_flushed_pgno = bhp->pgno;
            if ((c->mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, c->mfp->mutex) != 0)
                return DB_RUNRECOVERY;
        }
    }

    if (c->buf != NULL && c->buf != bhp->buf)
        free(c->buf);

    /*
     * Update the hash bucket statistics, reset the flags.  On success the
     * page is no longer dirty.  We latch the hash bucket because this is
     * the only place the flags are updated holding only a shared latch.
     */
    if (f16_isset((bhp)->flags, BH_DIRTY | BH_TRASH)) {
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        DB_ASSERT(env, !SH_CHAIN_HASNEXT(bhp, vc));
        if (ret == 0 && f16_isset((bhp)->flags, BH_DIRTY)) {
            f16_clear(&(bhp)->flags, BH_DIRTY | BH_DIRTY_CREATE);
            DB_ASSERT(env, atomic_read_relaxed(&hp->hash_page_dirty) > 0);
            atomic_dec(&hp->hash_page_dirty);
        }

        /* put the page back if necessary. */
        if ((ret != 0 || BH_REFCOUNT(bhp) > 1) && f16_isset((bhp)->flags, BH_TRASH)) {
            ret = __memp_pg(c->dbmfp, bhp->pgno, bhp->buf, 1);
            f16_clear(&(bhp)->flags, BH_TRASH);
        }
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
            return DB_RUNRECOVERY;
    }

    return ret;
}

/*
 *	Write a page to a file.
 */
static int __memp_pgwrite(struct __env *env, DB_MPOOLFILE *dbmfp, DB_MPOOL_HASH *hp, BH *bhp)
{
    MEMP_PGW c;
    size_t nw;
    int did_io, do_io, ret;

    ret = __memp_pgwrite_prep(env, dbmfp, hp, bhp, &c, &do_io);
    did_io = 0;
    if (ret == 0 && do_io) {
        did_io = 1;
#if defined(HAVE_DST)
#if DB_DST_BUG(3)
        /*
         * PLANTED BUG LOSTUPDATE (DB_DST_INJECT_BUG=3): skip the page
         * write but report success, so __memp_pgwrite_finish clears
         * BH_DIRTY as if the page reached disk.  A checkpoint then
         * believes this dirty page is durable when it is not; after a
         * crash, recovery trusts the checkpoint and the update is lost.
         * test_sim_ckp_crash's "post-checkpoint committed data survives"
         * invariant fires.  Compiled out of every normal build.
         */
        nw = c.mfp->pagesize;
        ret = 0;
#else
        if ((ret = __os_io(env, DB_IO_WRITE, dbmfp->fhp, bhp->pgno, c.mfp->pagesize, 0,
                           c.mfp->pagesize, c.buf, &nw)) != 0)
            __db_errx(env, DB_STR_A("3015", "%s: write failed for page %lu", "%s %lu"),
                      __memp_fn(dbmfp), (unsigned long)bhp->pgno);
#endif
#else
        if ((ret = __os_io(env, DB_IO_WRITE, dbmfp->fhp, bhp->pgno, c.mfp->pagesize, 0,
                           c.mfp->pagesize, c.buf, &nw)) != 0)
            __db_errx(env, DB_STR_A("3043", "%s: write failed for page %lu", "%s %lu"),
                      __memp_fn(dbmfp), (unsigned long)bhp->pgno);
#endif
    }
    return (__memp_pgwrite_finish(&c, did_io, ret));
}

/*
 *	os_aio completion callback for an async checkpoint write.  Records the
 *	result only; the finish + reference release run in the reaping thread
 *	(via __memp_aio_drain), so no latches are taken in this callback.
 */
static void __memp_aio_writeback_done(struct __env *env __attribute__((unused)), void *cookie, int io_ret)
{

    MEMP_AIO_W *w = cookie;
    w->io_ret = io_ret;
    w->done = 1;
}

/*
 *	Complete one async checkpoint write: run the shared page-write finish,
 *	then release the held file-handle reference (mirrors __memp_bhwrite's
 *	tail; opened is always 0 on the async fast path).
 */
static int __memp_aio_writeback_finish(DB_MPOOL *dbmp, MEMP_AIO_W *w)
{

    struct __env *env = dbmp->env;
    int ret = __memp_pgwrite_finish(&w->ctx, 1, w->io_ret);

    DB_MPOOLFILE *dbmfp = w->dbmfp;
    MPOOLFILE *mfp = dbmfp->mfp;
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if (!w->opened && dbmfp->ref == 1) {
        if (!f_isset(dbmfp->flags, MP_FLUSH)) {
            f_set(&dbmfp->flags, MP_FLUSH);
            if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if (!f_isset(dbmfp->flags, MP_FOR_FLUSH)) {
                mfp->neutral_cnt++;
                f_set(&dbmfp->flags, MP_FOR_FLUSH);
            }
            if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
                return DB_RUNRECOVERY;
        }
    } else
        --dbmfp->ref;
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
        return DB_RUNRECOVERY;
    return ret;
}

/*
 *	Asynchronous variant of __memp_bhwrite for the checkpoint/sync path.
 *	For the common case -- a durable, already-open file handle -- it
 *	prepares the write and submits it via os_aio, holding the buffer pin
 *	(the caller's ref + shared mtx_buf) and a file-handle reference until
 *	completion; *deferredp is set and the caller must later reap via
 *	__memp_aio_drain.  Dead/temporary/extent/unopened/read-only files and
 *	the skip/error cases are handled synchronously here (*deferredp == 0).
 */
int __memp_bhwrite_async(DB_MPOOL *dbmp, DB_MPOOL_HASH *hp, MPOOLFILE *mfp, BH *bhp,
    struct __db_aio_context *aioc, MEMP_AIO_W *w, int *deferredp)
{
    DB_AIO_OP op;
    DB_MPOOLFILE *dbmfp;
    size_t nw;
    int do_io, ret;

    struct __env *env = dbmp->env;
    *deferredp = 0;

    /* Only an already-open durable handle takes the async fast path. */
    if (mfp->deadfile)
        return (__memp_bhwrite(dbmp, hp, mfp, bhp, 1));
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    for (dbmfp = dbmfq_first(&dbmp->dbmfq); dbmfp != NULL;
         dbmfp = dbmfq_next(dbmfp)) {
        if (dbmfp->mfp == mfp && !f_isset(dbmfp->flags, MP_READONLY)) {
            ++dbmfp->ref;
            break;
        }
    }
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
        return DB_RUNRECOVERY;
    if (dbmfp == NULL || dbmfp->fhp == NULL) {
        if (dbmfp != NULL) {
            if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            --dbmfp->ref;
            if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
                return DB_RUNRECOVERY;
        }
        return (__memp_bhwrite(dbmp, hp, mfp, bhp, 1));
    }

    /* Prepare the write (WAL flush + pgout) into the slot's context. */
    ret = __memp_pgwrite_prep(env, dbmfp, hp, bhp, &w->ctx, &do_io);
    if (ret != 0 || !do_io) {
        ret = __memp_pgwrite_finish(&w->ctx, 0, ret);
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        --dbmfp->ref;
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
            return DB_RUNRECOVERY;
        return ret;
    }

    w->bhp = bhp;
    w->dbmfp = dbmfp;
    w->opened = 0;
    w->io_ret = 0;
    w->done = 0;

    op.op = DB_IO_WRITE;
    op.fhp = dbmfp->fhp;
    op.pgno = bhp->pgno;
    op.pagesize = w->ctx.mfp->pagesize;
    op.buf = w->ctx.buf;
    op.cookie = w;
    op.done = __memp_aio_writeback_done;
    ret = __os_aio_submit(env, aioc, &op);
    if (ret != 0) {
        /* Submit failed: complete the write synchronously. */
        ret = __os_io(env, DB_IO_WRITE, dbmfp->fhp, bhp->pgno, op.pagesize, 0, op.pagesize,
                      w->ctx.buf, &nw);
        ret = __memp_pgwrite_finish(&w->ctx, 1, ret);
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        --dbmfp->ref;
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
            return DB_RUNRECOVERY;
        return ret;
    }
    *deferredp = 1;
    return 0;
}

/*
 *	Reap all "n" outstanding async checkpoint writes, run each completion
 *	(BH_DIRTY clear + file-handle release), and release each buffer pin.
 *	Returns the number of writes completed (n).  If any write FAILED, the
 *	first non-zero error is stored through errp (if non-NULL) so the sync
 *	caller can fail the checkpoint exactly as the synchronous path does --
 *	a silently dropped async write is lost data / a false durable frontier.
 *	The failed page is left BH_DIRTY by __memp_pgwrite_finish, so it is not
 *	lost from cache and a later sync retries it.
 *
 *	The caller must hold aioc->mtx_aio, giving it exclusive use of the
 *	context: reaping drains the backend's shared completion queue, so a
 *	second concurrent submitter's completions could otherwise satisfy this
 *	drain's count and we would "complete" our own still-in-flight writes.
 *	We verify that rather than assume it -- every slot must have had its
 *	completion callback run (w->done) before we finish it.  A slot that
 *	comes back undone is a mis-attributed or lost completion: we must NOT
 *	clear BH_DIRTY for it (that is precisely the false durable frontier),
 *	so it is reported as an I/O error, failing this caller's checkpoint.
 */
int __memp_aio_drain(struct __env *env, DB_MPOOL *dbmp, struct __db_aio_context *aioc, MEMP_AIO_W *w, int n,
    int *errp)
{
    int got, j, t_ret;

    /*
     * Reap until every one of our n ops has completed.  A reap that
     * returns 0 with nothing left in flight cannot make progress (a
     * completion was lost); stop rather than spin forever -- the
     * per-slot done check below turns it into an error.
     */
    for (got = 0; got < n;) {
        if ((t_ret = __os_aio_reap(env, aioc, -1, 1)) == 0 && aioc->inflight == 0)
            break;
        got += t_ret;
    }
    for (j = 0; j < n; j++) {
        if (w[j].done)
            t_ret = __memp_aio_writeback_finish(dbmp, &w[j]);
        else {
            /*
             * Never observed with the context's mtx_aio held; this
             * is the assertion that the exclusive-use discipline is
             * actually in force.  Report the write as failed so
             * the page stays dirty and the checkpoint fails.
             */
            DB_ASSERT(env, w[j].done);
            w[j].io_ret = EIO;
            t_ret = __memp_aio_writeback_finish(dbmp, &w[j]);
            if (t_ret == 0)
                t_ret = EIO;
        }
        if (t_ret != 0 && errp != NULL && *errp == 0)
            *errp = t_ret;
        DB_ASSERT(env, atomic_read(&w[j].bhp->ref) > 0);
        atomic_dec(&w[j].bhp->ref);
        if ((w[j].bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, w[j].bhp->mtx_buf) != 0)
            return DB_RUNRECOVERY;
    }
    return n;
}

/*
 *	Call the pgin/pgout routine.
 */
int __memp_pg(DB_MPOOLFILE *dbmfp, db_pgno_t pgno, void *buf, int is_pgin)
{
    struct db_dbt dbt, *dbtp;
    DB_MPREG *mpreg;
    int ftype, ret;

    struct __env *env = dbmfp->env;
    DB_MPOOL *dbmp = env->env_mp_handle;
    MPOOLFILE *mfp = dbmfp->mfp;

    if ((ftype = mfp->ftype) == DB_FTYPE_SET)
        mpreg = dbmp->pg_inout;
    else {
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        LIST_FOREACH(mpreg, &dbmp->dbregq, q)
        if (ftype == mpreg->ftype)
            break;
        if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
            return DB_RUNRECOVERY;
    }
    if (mpreg == NULL)
        return 0;

    if (mfp->pgcookie_len == 0)
        dbtp = NULL;
    else {
        dbt_set(&dbt, R_ADDR(dbmp->reginfo, mfp->pgcookie_off), mfp->pgcookie_len);
        dbtp = &dbt;
    }

    if (is_pgin) {
        if (mpreg->pgin != NULL && (ret = mpreg->pgin(env->env_dbenv, pgno, buf, dbtp)) != 0)
            goto err;
    } else if (mpreg->pgout != NULL && (ret = mpreg->pgout(env->env_dbenv, pgno, buf, dbtp)) != 0)
        goto err;

    return 0;

err:
    __db_errx(env, DB_STR_A("3016", "%s: %s failed for page %lu", "%s %s %lu"), __memp_fn(dbmfp),
              is_pgin ? DB_STR_P("pgin") : DB_STR_P("pgout"), (unsigned long)pgno);
    return ret;
}

/*
 *	Free a bucket header and its referenced data.
 */
int __memp_bhfree(DB_MPOOL *dbmp, REGINFO *infop, MPOOLFILE *mfp, DB_MPOOL_HASH *hp, BH *bhp,
    uint32_t flags)
{
    struct __env *env;
#ifndef NDEBUG
    struct db_lsn vlsn;
#endif
    BH *prev_bhp;
    MPOOL *c_mp;
    int ret, t_ret;
#ifdef DIAG_MVCC
    size_t pagesize;
#endif

    ret = 0;

    /*
     * Assumes the hash bucket is locked and the MPOOL is not.
     */
    env = dbmp->env;
#ifdef DIAG_MVCC
    if (mfp != NULL)
        pagesize = mfp->pagesize;
#endif

    /*
     * If this buffer was wired and is being freed without going through
     * __db_free (e.g. file/env close discard), drop it from the region's
     * wired count.  The wired byte gates this so it is decremented once.
     */
    if (bhp->wired != 0) {
        bhp->wired = 0;
        (void)atomic_dec(&((MPOOL *)infop->primary)->wired_pages);
    }

    DB_ASSERT(env, flags_isset(flags, BH_FREE_UNLOCKED) || (hp != NULL && mutex_lock_satisfied(env, hp->mtx_hash)));
    DB_ASSERT(env, BH_REFCOUNT(bhp) == 1 && !f16_isset((bhp)->flags, BH_DIRTY | BH_FROZEN));
    DB_ASSERT(env, flags_isset(flags, BH_FREE_UNLOCKED) || SH_CHAIN_SINGLETON(bhp, vc) ||
                       (SH_CHAIN_HASNEXT(bhp, vc) &&
                        (SH_CHAIN_NEXTP(bhp, vc, __bh)->td_off == bhp->td_off ||
                         bhp->td_off == INVALID_ROFF || lsn_is_max(*VISIBLE_LSN(env, bhp)) ||
                         BH_OBSOLETE(bhp, hp->old_reader, vlsn))));


    /*
     * Delete the buffer header from the hash bucket queue or the
     * version chain.
     */
    if (hp == NULL)
        goto no_hp;
    prev_bhp = SH_CHAIN_PREV(bhp, vc, __bh);
    if (!SH_CHAIN_HASNEXT(bhp, vc)) {
        if (prev_bhp != NULL)
            SH_TAILQ_INSERT_AFTER(&hp->hash_bucket, bhp, prev_bhp, hq, __bh);
        SH_TAILQ_REMOVE(&hp->hash_bucket, bhp, hq, __bh);
    }
    SH_CHAIN_REMOVE(bhp, vc, __bh);

    /*
     * Remove the reference to this buffer from the transaction that
     * created it, if any.  When the BH_FREE_UNLOCKED flag is set, we're
     * discarding the environment, so the transaction region is already
     * gone.
     */
    if (bhp->td_off != INVALID_ROFF && !flags_isset(flags, BH_FREE_UNLOCKED)) {
        ret = __txn_remove_buffer(env, BH_OWNER(env, bhp), hp->mtx_hash);
        bhp->td_off = INVALID_ROFF;
    }

    /*
     * We're going to use the memory for something else -- it had better be
     * accessible.
     */
no_hp:
    if (mfp != NULL)
        MVCC_MPROTECT(bhp->buf, pagesize, PROT_READ | PROT_WRITE | PROT_EXEC);

    /*
     * Discard the hash bucket's mutex, it's no longer needed, and
     * we don't want to be holding it when acquiring other locks.
     */
    if (!flags_isset(flags, BH_FREE_UNLOCKED))
        do { if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0) return DB_RUNRECOVERY; } while (0);

    /*
     * If we're only removing this header from the chain for reuse, we're
     * done.
     */
    if (flags_isset(flags, BH_FREE_REUSE))
        return ret;

    /*
     * If we're not reusing the buffer immediately, free the buffer for
     * real.
     */
    if (!flags_isset(flags, BH_FREE_UNLOCKED))
        do { if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0) return DB_RUNRECOVERY; } while (0);
    if (flags_isset(flags, BH_FREE_FREEMEM)) {
        ret = __mutex_free(env, &bhp->mtx_buf);
        if (ret != 0)
            return ret;
        MPOOL_REGION_LOCK(env, infop);

        MVCC_BHUNALIGN(bhp);
        __memp_free(infop, bhp);
        c_mp = infop->primary;
        c_mp->pages--;

        MPOOL_REGION_UNLOCK(env, infop);
    }

    if (mfp == NULL)
        return ret;

    /*
     * Decrement the reference count of the underlying MPOOLFILE.
     * If this is its last reference, remove it.
     */
    if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if (--mfp->block_cnt == 0 && mfp->mpf_cnt == 0) {
        if ((t_ret = __memp_mf_discard(dbmp, mfp, 0)) != 0 && ret == 0)
            ret = t_ret;
    } else
        do { if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0) return DB_RUNRECOVERY; } while (0);

    return ret;
}
