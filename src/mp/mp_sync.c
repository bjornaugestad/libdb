#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"
#include "dbinc/os_aio.h"
#include "dbinc/db_page.h"
#include "dbinc/hash.h"

#ifdef HAVE_DST
#include "sim_inject.h" /* DST planted-bug harness. */
#endif

typedef struct {
    DB_MPOOL_HASH *track_hp; /* Hash bucket. */

    roff_t track_off;     /* Page file offset. */
    db_pgno_t track_pgno; /* Page number. */
} BH_TRACK;

static int __bhcmp(const void *, const void *);
static int __memp_close_flush_files(struct __env *, int);
static int __memp_sync_files(struct __env *);

int __memp_walk_files(struct __env *env, MPOOL *mp,
    int (*func)(struct __env *, MPOOLFILE *, void *, uint32_t *, uint32_t), void *arg, uint32_t *countp,
    uint32_t flags)
{
    MPOOLFILE *mfp;
    int i, ret, t_ret;

    DB_MPOOL *dbmp = env->env_mp_handle;
    ret = 0;

    DB_MPOOL_HASH *hp = R_ADDR(dbmp->reginfo, mp->ftab);
    for (i = 0; i < MPOOL_FILE_BUCKETS; i++, hp++) {
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        SH_TAILQ_FOREACH(mfp, &hp->hash_bucket, q, __mpoolfile)
        {
            if ((t_ret = func(env, mfp, arg, countp, flags)) != 0 && ret == 0)
                ret = t_ret;
            if (ret != 0 && !flags_isset(flags, DB_STAT_MEMP_NOERROR))
                break;
        }
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
            return DB_RUNRECOVERY;
        if (ret != 0 && !flags_isset(flags, DB_STAT_MEMP_NOERROR))
            break;
    }
    return ret;
}

/*
 *	Force discard all mpoolfiles. When closing a private environment, we
 *	always want to discard all mpoolfiles to avoid memory leak.
 */
int __memp_discard_all_mpfs(struct __env *env, MPOOL *mp)
{
    int i, ret, t_ret;

    ret = t_ret = 0;
    MPOOLFILE *mfp = NULL;
    DB_MPOOL_HASH *hp = NULL;
    DB_MPOOL *dbmp = env->env_mp_handle;

    hp = R_ADDR(dbmp->reginfo, mp->ftab);
    for (i = 0; i < MPOOL_FILE_BUCKETS; i++, hp++) {
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        while ((mfp = SH_TAILQ_FIRST(&hp->hash_bucket, __mpoolfile)) != NULL) {
            if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if ((t_ret = __memp_mf_discard(dbmp, mfp, 1)) != 0 && ret == 0)
                ret = t_ret;
        }
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
            return DB_RUNRECOVERY;
    }
    return ret;
}

/*
 *	struct __env->memp_sync pre/post processing.
 */
int __memp_sync_pp(DB_ENV *dbenv, struct db_lsn *lsnp)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_mpool_on(env))
        return __env_not_config(env, "memp_sync", DB_INIT_MPOOL);

    /*
     * If no LSN is provided, flush the entire cache (reasonable usage
     * even if there's no log subsystem configured).
     */
    if (lsnp != NULL && !env_logging_on(env))
        return __env_not_config(env, "memp_sync", DB_INIT_LOG);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__memp_sync(env, DB_SYNC_CACHE, lsnp)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->memp_sync.
 */
int __memp_sync(struct __env *env, uint32_t flags, struct db_lsn *lsnp)
{
    int interrupted, ret;

    DB_MPOOL *dbmp = env->env_mp_handle;
    MPOOL *mp = dbmp->reginfo[0].primary;

    /* If we've flushed to the requested LSN, return that information. */
    if (lsnp != NULL) {
        MPOOL_SYSTEM_LOCK(env);
        if (log_compare(lsnp, &mp->lsn) <= 0) {
            *lsnp = mp->lsn;

            MPOOL_SYSTEM_UNLOCK(env);
            return 0;
        }
        MPOOL_SYSTEM_UNLOCK(env);
    }

    if ((ret = __memp_sync_int(env, NULL, 0, flags, NULL, &interrupted)) != 0)
        return ret;

    if (!interrupted && lsnp != NULL) {
        MPOOL_SYSTEM_LOCK(env);
        if (log_compare(lsnp, &mp->lsn) > 0)
            mp->lsn = *lsnp;
        MPOOL_SYSTEM_UNLOCK(env);
    }

    return 0;
}

/*
 *	DB_MPOOLFILE->sync pre/post processing.
 */
int __memp_fsync_pp(DB_MPOOLFILE *dbmfp)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbmfp->env;

    MPF_ILLEGAL_BEFORE_OPEN(dbmfp, "DB_MPOOLFILE->sync");

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__memp_fsync(dbmfp)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	DB_MPOOLFILE->sync.
 */
int __memp_fsync(DB_MPOOLFILE *dbmfp)
{

    MPOOLFILE *mfp = dbmfp->mfp;

    /*
     * If this handle doesn't have a file descriptor that's open for
     * writing, or if the file is a temporary, or if the file hasn't
     * been written since it was flushed, there's no reason to proceed
     * further.
     */
    if (f_isset(dbmfp->flags, MP_READONLY))
        return 0;

    if (f_isset((dbmfp->mfp)->flags, MP_TEMP) || dbmfp->mfp->no_backing_file)
        return 0;

    if (mfp->file_written == 0)
        return 0;

    return (__memp_sync_int(dbmfp->env, dbmfp, 0, DB_SYNC_FILE, NULL, NULL));
}

/*
 *	Return a file descriptor for struct db 1.85 compatibility locking.
 */
int __mp_xxx_fh(DB_MPOOLFILE *dbmfp, DB_FH **fhp)
{
    int ret;

    /*
     * This is a truly spectacular layering violation, intended ONLY to
     * support compatibility for the struct db 1.85 struct db->fd call.
     *
     * Sync the database file to disk, creating the file as necessary.
     *
     * We skip the MP_READONLY and MP_TEMP tests done by memp_fsync(3).
     * The MP_READONLY test isn't interesting because we will either
     * already have a file descriptor (we opened the database file for
     * reading) or we aren't readonly (we created the database which
     * requires write privileges).  The MP_TEMP test isn't interesting
     * because we want to write to the backing file regardless so that
     * we get a file descriptor to return.
     */
    if ((*fhp = dbmfp->fhp) != NULL)
        return 0;

    if ((ret = __memp_sync_int(dbmfp->env, dbmfp, 0, DB_SYNC_FILE, NULL, NULL)) == 0)
        *fhp = dbmfp->fhp;
    return ret;
}

/*
 *	Mpool sync internal function.
 */
int __memp_sync_int(struct __env *env, DB_MPOOLFILE *dbmfp, uint32_t trickle_max, uint32_t flags,
    uint32_t *wrote_totalp, int *interruptedp)
{
    BH *bhp;
    BH_TRACK *bharray;
    DB_MPOOL *dbmp;
    DB_MPOOL_HASH *hp;
    MPOOL *c_mp, *mp;
    MPOOLFILE *mfp;
    db_mutex_t mutex;
    roff_t last_mf_offset;
    uint32_t ar_cnt, ar_max, i, n_cache, remaining, wrote_total;
    int32_t wrote_cnt;
    int filecnt, maxopenfd, required_write, ret, t_ret, trylock_err;
    MEMP_AIO_W aiow[MEMP_AIO_WINDOW]; /* async writeback window */
    int deferred, nflight, use_aio;

    dbmp = env->env_mp_handle;
    mp = dbmp->reginfo[0].primary;
    last_mf_offset = INVALID_ROFF;
    filecnt = wrote_total = 0;
    nflight = 0;

    /*
     * Async writeback requires EXCLUSIVE use of the per-process aio
     * context for the whole span from our first submit to our final
     * drain: our completion window (aiow) lives in this stack frame and
     * is the cookie of our in-flight ops, and a drain reaps whatever the
     * shared completion queue holds.  Two concurrent __memp_sync_int
     * callers sharing one context would cross-reap -- caller A's
     * drain-by-count satisfied by caller B's completions, so A runs the
     * write completion (clear BH_DIRTY, unpin, free the pgout copy) for
     * writes that have not reached the disk.  That is exactly the false
     * durable frontier the async error propagation exists to prevent.
     *
     * So take the context's mtx_aio, and take it with TRYLOCK, never
     * blocking: any caller that does not win it (checkpoint vs trickle vs
     * a DB_SYNC_ALLOC from eviction) falls back to synchronous writeback,
     * which is the reference behaviour and always correct.  Never
     * waiting also means this latch cannot deadlock: it is held across
     * page writes that acquire hp->mtx_hash, bhp->mtx_buf and
     * dbmp->mutex, but since no thread ever sleeps to acquire it, it can
     * never be the blocking edge of a cycle.
     *
     * The latch lives in the aio context, not in DB_MPOOL: env_sig.c
     * hashes sizeof(struct __db_mpool) into the build signature, which
     * __env_region_attach checks, so growing DB_MPOOL would make every
     * existing environment fail to attach (see dbinc/os_aio.h).
     *
     * FIXED (was a ~5% hang in test/c/aio_concurrent_sync "aio" mode).  A
     * deferred async write holds its buffer's pin (ref + shared mtx_buf)
     * until the write is reaped, and the window used to be reaped only
     * when nflight reached MEMP_AIO_WINDOW.  That made the deferred path
     * hold pins across waits, which produced two distinct permanent
     * stalls, both measured with gdb (see test/c/OS-AIO-DEADLOCK-FIX.md):
     *
     *  A) HOLD-AND-BLOCK.  The latch winner blocked in
     *     MUTEX_READLOCK(bhp->mtx_buf) below for a NEW buffer while
     *     holding a partly-full window's pins.  A writer wanted one of
     *     those pinned buffers exclusively (__memp_fget under __bam_split
     *     -> __db_new), so it blocked on that mtx_buf while holding the
     *     PGNO_BASE_MD write lock, and the other writers piled up behind
     *     it in __lock_get_internal.  A true cycle.
     *
     *  B) HOLD-AND-SPIN.  The latch winner never blocked at all: its
     *     remaining tracked buffers were all BH_EXCLUSIVE (held by the
     *     writer that is itself blocked on one of OUR pinned buffers), so
     *     with required_write set it spun the retry loop at the __os_yield
     *     above forever, still holding the window's pins.  No mutex wait
     *     to see in the winner's backtrace -- the winner is RUNNABLE and
     *     the cycle closes through the pins it holds.  This variant is the
     *     more common of the two here (4 of 6 captures).
     *
     * Both are the same defect -- pins held across a wait the pin holder
     * cannot end -- so both need the same rule: NEVER wait while holding
     * deferred pins.  This function now enforces it in two places, and
     * both are needed because there are two waits:
     *
     *   - before the blocking MUTEX_READLOCK(bhp->mtx_buf) below, we
     *     MUTEX_TRY_READLOCK first, and on failure drain the window (which
     *     releases every pin) before blocking.  That kills variant A.
     *   - before the retry-loop __os_yield above, we drain the window.
     *     That kills variant B and, because the drain also lets the
     *     writer's own progress resume, ends the spin.
     *
     * The drain is the completion path, not a shortcut: it reaps the real
     * completions, runs __memp_pgwrite_finish for each, and propagates the
     * first error through "ret", exactly as the full-window drain does.
     * Draining early only shortens the window; it never skips a write, and
     * it never clears BH_DIRTY for a write that has not completed.
     *
     * Side effect worth noting: both blocking MUTEX_READLOCKs of mtx_buf
     * below are now reached only with nflight == 0, so the macro's bare
     * "return (DB_RUNRECOVERY)" can no longer abandon a live window.
     *
     * This was never the cross-reap corruption this latch fixes: lost=0
     * and db_recover + db_verify were clean on every occurrence, whereas
     * the unlatched path SEGVs in __aio_uring_reap.
     */
    use_aio = 0;
    if (dbmp->aio_ctx != NULL && __os_aio_ctx_available(dbmp->aio_ctx) &&
        ((dbmp->aio_ctx->mtx_aio) == MUTEX_INVALID ? 0 : mutex_trylock(env, dbmp->aio_ctx->mtx_aio, __FILE__, __LINE__)) == 0)
        use_aio = 1;

    if (wrote_totalp != NULL)
        *wrote_totalp = 0;
    if (interruptedp != NULL)
        *interruptedp = 0;

    /*
     * If we're flushing the cache, it's a checkpoint or we're flushing a
     * specific file, we really have to write the blocks and we have to
     * confirm they made it to disk.  Otherwise, we can skip a block if
     * it's hard to get.
     */
    required_write =
        flags_isset(flags, DB_SYNC_CACHE | DB_SYNC_CHECKPOINT | DB_SYNC_FILE | DB_SYNC_QUEUE_EXTENT);

    /* Get shared configuration information. */
    MPOOL_SYSTEM_LOCK(env);
    maxopenfd = mp->mp_maxopenfd;
    MPOOL_SYSTEM_UNLOCK(env);

    /* Assume one dirty page per bucket. */
    ar_max = mp->nreg * mp->htab_buckets;
    ret = __os_malloc(env, ar_max * sizeof(BH_TRACK), &bharray);
    if (ret != 0) {
        if (use_aio)
            do { if ((dbmp->aio_ctx->mtx_aio) != MUTEX_INVALID && mutex_unlock(env, dbmp->aio_ctx->mtx_aio) != 0) return DB_RUNRECOVERY; } while (0);
        return ret;
    }

    /*
     * Walk each cache's list of buffers and mark all dirty buffers to be
     * written and all dirty buffers to be potentially written, depending
     * on our flags.
     */
    for (ar_cnt = 0, n_cache = 0; n_cache < mp->nreg; ++n_cache) {
        c_mp = dbmp->reginfo[n_cache].primary;

        hp = R_ADDR(&dbmp->reginfo[n_cache], c_mp->htab);
        for (i = 0; i < c_mp->htab_buckets; i++, hp++) {
            /*
             * We can check for empty buckets before locking as
             * we only care if the pointer is zero or non-zero.
             * We can ignore empty or clean buckets because we
             * only need write buffers that were dirty before
             * we started.
             */
#ifndef NDEBUG
            if (SH_TAILQ_FIRST(&hp->hash_bucket, __bh) == NULL)
#else
            if (atomic_read_relaxed(&hp->hash_page_dirty) == 0)
#endif
                continue;

#ifndef NDEBUG
            int dirty = 0;
#endif
            if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            SH_TAILQ_FOREACH(bhp, &hp->hash_bucket, hq, __bh)
            {
                /* Always ignore clean pages. */
                if (!f16_isset((bhp)->flags, BH_DIRTY))
                    continue;

#ifndef NDEBUG
                dirty++;
#endif
                mfp = R_ADDR(dbmp->reginfo, bhp->mf_offset);

                /*
                 * Ignore in-memory files, unless the file is
                 * specifically being flushed.
                 */
                if (mfp->no_backing_file)
                    continue;
                if (!flags_isset(flags, DB_SYNC_FILE) && f_isset(mfp->flags, MP_TEMP))
                    continue;

                /*
                 * Ignore files that aren't involved in struct db's
                 * transactional operations during checkpoints.
                 */
                if (flags_isset(flags, DB_SYNC_CHECKPOINT) && mfp->lsn_off == DB_LSN_OFF_NOTSET)
                    continue;

                /*
                 * Ignore files that aren't Queue extent files
                 * if we're flushing a Queue file with extents.
                 */
                if (flags_isset(flags, DB_SYNC_QUEUE_EXTENT) && !f_isset(mfp->flags, MP_EXTENT))
                    continue;

                /*
                 * If we're flushing a specific file, see if
                 * this page is from that file.
                 */
                if (dbmfp != NULL && mfp != dbmfp->mfp)
                    continue;

                /* Track the buffer, we want it. */
                bharray[ar_cnt].track_hp = hp;
                bharray[ar_cnt].track_pgno = bhp->pgno;
                bharray[ar_cnt].track_off = bhp->mf_offset;
                ar_cnt++;

                /*
                 * If we run out of space, double and continue.
                 * Don't stop at trickle_max, we want to sort
                 * as large a sample set as possible in order
                 * to minimize disk seeks.
                 */
                if (ar_cnt >= ar_max) {
                    ret = __os_realloc(env, (ar_max * 2) * sizeof(BH_TRACK), &bharray);
                    if (ret != 0)
                        break;
                    ar_max *= 2;
                }
            }

            if (ret != 0)
                goto err;
            /*
             * We are only checking this in diagnostic mode
             * since it requires extra latching to keep the count
             * in sync with the number of bits counted.
             */
            DB_ASSERT(env, dirty == (int)atomic_read_relaxed(&hp->hash_page_dirty));
            if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
                return DB_RUNRECOVERY;

            /* Check if the call has been interrupted. */
            if (flags_isset(flags, DB_SYNC_INTERRUPT_OK) &&
                fld_isset(mp->config_flags, DB_MEMP_SYNC_INTERRUPT)) {
                STAT(++mp->stat.st_sync_interrupted);
                if (interruptedp != NULL)
                    *interruptedp = 1;
                goto err;
            }
        }
    }

    /* If there no buffers to write, we're done. */
    if (ar_cnt == 0)
        goto done;

    /*
     * Write the buffers in file/page order, trying to reduce seeks by the
     * filesystem and, when pages are smaller than filesystem block sizes,
     * reduce the actual number of writes.
     */
    if (ar_cnt > 1)
        qsort(bharray, ar_cnt, sizeof(BH_TRACK), __bhcmp);

    /*
     * If we're trickling buffers, only write enough to reach the correct
     * percentage.
     */
    if (flags_isset(flags, DB_SYNC_TRICKLE) && ar_cnt > trickle_max)
        ar_cnt = trickle_max;

    /*
     * Flush the log.  We have to ensure the log records reflecting the
     * changes on the database pages we're writing have already made it
     * to disk.  We still have to check the log each time we write a page
     * (because pages we are about to write may be modified after we have
     * flushed the log), but in general this will at least avoid any I/O
     * on the log's part.
     */
    if (env_logging_on(env) && (ret = __log_flush(env, NULL)) != 0)
        goto err;

    /*
     * Walk the array, writing buffers.  When we write a buffer, we NULL
     * out its hash bucket pointer so we don't process a slot more than
     * once.
     */
    for (i = wrote_cnt = 0, remaining = ar_cnt; remaining > 0; ++i) {
        if (i >= ar_cnt) {
            i = 0;
            /*
             * We are about to sleep and come back for buffers we
             * could not get this pass.  Deferred async writes hold
             * their buffers' pins, and the reason we could not get
             * those buffers may BE a thread that is itself blocked
             * on one of our pinned buffers (stall variant B, above:
             * the winner spins here forever while a writer waits on
             * a pin we hold).  Reap the window first so we sleep
             * holding nothing.  The drain propagates write errors
             * into ret exactly as the full-window drain does.
             */
            if (nflight > 0) {
                t_ret = __memp_aio_drain(env, dbmp, dbmp->aio_ctx, aiow, nflight, &ret);
                wrote_cnt += t_ret;
                wrote_total += t_ret;
                nflight = 0;
            }
            __os_yield(env, 1, 0);
        }
        if ((hp = bharray[i].track_hp) == NULL)
            continue;

        /* Lock the hash bucket and find the buffer. */
        mutex = hp->mtx_hash;
        if ((mutex) != MUTEX_INVALID && mutex_readlock(env, mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        SH_TAILQ_FOREACH(bhp, &hp->hash_bucket, hq, __bh)
        if (bhp->pgno == bharray[i].track_pgno && bhp->mf_offset == bharray[i].track_off)
            break;

        /*
         * If we can't find the buffer we're done, somebody else had
         * to have written it.
         *
         * If the buffer isn't dirty, we're done, there's no work
         * needed.
         */
        if (bhp == NULL || !f16_isset((bhp)->flags, BH_DIRTY)) {
            if ((mutex) != MUTEX_INVALID && mutex_unlock(env, mutex) != 0)
                return DB_RUNRECOVERY;
            --remaining;
            bharray[i].track_hp = NULL;
            continue;
        }

        /*
         * If the buffer is locked by another thread, ignore it, we'll
         * come back to it.
         */
        if (f16_isset((bhp)->flags, BH_EXCLUSIVE)) {
            if ((mutex) != MUTEX_INVALID && mutex_unlock(env, mutex) != 0)
                return DB_RUNRECOVERY;
            if (!required_write) {
                --remaining;
                bharray[i].track_hp = NULL;
            }
            continue;
        }

        /* Pin the buffer into memory. */
        atomic_inc(&bhp->ref);
        if ((mutex) != MUTEX_INVALID && mutex_unlock(env, mutex) != 0)
            return DB_RUNRECOVERY;
        /*
         * Do not block here while holding deferred pins (stall variant
         * A, above).  Try first; if the latch is busy and we are
         * holding a partly-full window, reap it -- releasing every pin
         * we hold -- and only then block.  After the drain the thread
         * we would have deadlocked against can proceed, so the blocking
         * acquire below is safe: we hold no buffer hostage.
         */
        if (nflight > 0 && (t_ret = ((bhp->mtx_buf) == MUTEX_INVALID ? 0 : mutex_try_readlock(env, bhp->mtx_buf, __FILE__, __LINE__))) != 0) {
            /*
             * Busy, or a failchk error.  EITHER WAY reap the window
             * first: we must not wait while holding pins, and no
             * async write may outlive this frame -- the err label
             * asserts nflight == 0 because aiow and w->ctx are stack
             * state, so an error exit with a live window would let a
             * completion write through a dead frame.
             */
            trylock_err = t_ret == DB_LOCK_NOTGRANTED ? 0 : t_ret;
            t_ret = __memp_aio_drain(env, dbmp, dbmp->aio_ctx, aiow, nflight, &ret);
            wrote_cnt += t_ret;
            wrote_total += t_ret;
            nflight = 0;
            if (trylock_err != 0) {
                atomic_dec(&bhp->ref);
                if (ret == 0)
                    ret = trylock_err;
                goto err;
            }
            if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_readlock(env, bhp->mtx_buf, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
        } else if (nflight == 0)
            do { if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_readlock(env, bhp->mtx_buf, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
        DB_ASSERT(env, !f16_isset((bhp)->flags, BH_EXCLUSIVE));

        /*
         * When swapping the hash bucket mutex for the buffer mutex,
         * we may have raced with an MVCC update.  In that case, we
         * no longer have the most recent version, and need to retry
         * (the buffer header we have pinned will no longer be marked
         * dirty, so we can't just write it).
         */
        if (SH_CHAIN_HASNEXT(bhp, vc)) {
            atomic_dec(&bhp->ref);
            if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
                return DB_RUNRECOVERY;
            continue;
        }

        /*
         * If we've switched files, check to see if we're configured
         * to close file descriptors.
         */
        if (maxopenfd != 0 && bhp->mf_offset != last_mf_offset) {
            if (++filecnt >= maxopenfd) {
                filecnt = 0;
                if ((t_ret = __memp_close_flush_files(env, 1)) != 0 && ret == 0)
                    ret = t_ret;
            }
            last_mf_offset = bhp->mf_offset;
        }

        /*
         * If the buffer is dirty, we write it.  We only try to
         * write the buffer once.
         */
        deferred = 0;
        if (f16_isset((bhp)->flags, BH_DIRTY)) {
            mfp = R_ADDR(dbmp->reginfo, bhp->mf_offset);
            if (use_aio)
                t_ret = __memp_bhwrite_async(dbmp, hp, mfp, bhp, dbmp->aio_ctx, &aiow[nflight],
                                             &deferred);
            else
                t_ret = __memp_bhwrite(dbmp, hp, mfp, bhp, 1);
            if (deferred)
                ++nflight;
            else if (t_ret == 0) {
                ++wrote_cnt;
                ++wrote_total;
            } else {
                /* The buffer is being backed up, try again. */
                if (t_ret == EAGAIN) {
                    atomic_dec(&bhp->ref);
                    if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
                        return DB_RUNRECOVERY;
                    continue;
                }
                if (ret == 0)
                    ret = t_ret;
                __db_errx(env, DB_STR_A("3027", "%s: unable to flush page: %lu", "%s %lu"),
                          __memp_fns(dbmp, mfp), (unsigned long)bhp->pgno);
            }
        }

        /* we disposed of this buffer. */
        --remaining;
        bharray[i].track_hp = NULL;

        /*
         * Discard our buffer reference.  For a deferred async write
         * the pin (ref + shared mtx_buf) is held until the write
         * completes; drain the window when it is full.
         */
        if (!deferred) {
            DB_ASSERT(env, atomic_read(&bhp->ref) > 0);
            atomic_dec(&bhp->ref);
            if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
                return DB_RUNRECOVERY;
        } else if (nflight >= MEMP_AIO_WINDOW) {
            t_ret = __memp_aio_drain(env, dbmp, dbmp->aio_ctx, aiow, nflight, &ret);
            wrote_cnt += t_ret;
            wrote_total += t_ret;
            nflight = 0;
        }

        /* Check if the call has been interrupted. */
        if (flags_isset(flags, DB_SYNC_INTERRUPT_OK) && fld_isset(mp->config_flags, DB_MEMP_SYNC_INTERRUPT)) {
            STAT(++mp->stat.st_sync_interrupted);
            if (interruptedp != NULL)
                *interruptedp = 1;
            if (nflight > 0) {
                wrote_total += __memp_aio_drain(env, dbmp, dbmp->aio_ctx, aiow, nflight, &ret);
                nflight = 0;
            }
            goto err;
        }

        /*
         * Sleep after some number of writes to avoid disk saturation.
         * Don't cache the max writes value, an application shutting
         * down might reset the value in order to do a fast flush or
         * checkpoint.
         */
        if (!flags_isset(flags, DB_SYNC_SUPPRESS_WRITE) &&
            !fld_isset(mp->config_flags, DB_MEMP_SUPPRESS_WRITE) && mp->mp_maxwrite != 0 &&
            wrote_cnt >= mp->mp_maxwrite) {
            wrote_cnt = 0;
            __os_yield(env, 0, (unsigned long)mp->mp_maxwrite_sleep);
        }
    }

done: /*
     * Drain any async writes still in flight before forcing pages to
     * disk: the fsync below must follow all completed writes.  A failed
     * async write sets ret (via the drain), so required_write's fsync is
     * skipped and the checkpoint fails -- matching the synchronous path,
     * where a page-write error already left ret non-zero.
     */
    if (nflight > 0) {
        wrote_total += __memp_aio_drain(env, dbmp, dbmp->aio_ctx, aiow, nflight, &ret);
        nflight = 0;
    }

    /*
     * If a write is required, we have to force the pages to disk.  We
     * don't do this as we go along because we want to give the OS as
     * much time as possible to lazily flush, and because we have to flush
     * files that might not even have had dirty buffers in the cache, so
     * we have to walk the files list.
     */
    if (ret == 0 && required_write) {
        if (dbmfp == NULL)
            ret = __memp_sync_files(env);
#if defined(HAVE_DST)
#if DB_DST_BUG(7)
        /*
         * PLANTED BUG SYNCSKIP (DB_DST_INJECT_BUG=7): a single-file
         * sync (db->sync / checkpoint of one file) WRITES the dirty
         * pages but SKIPS the fsync, then reports success.  The
         * pages reached the file via pwrite, but the durable frontier
         * never advances, so a power loss (write-back crash) drops
         * them.  With no log to redo (a non-txn env), the flushed
         * records are gone after the crash; test_sim_ckp_crash's
         * "every synced record survives" invariant fires.  Compiled
         * out of every normal build.
         */
        else
            ret = 0;
#else
        else
            ret = __os_fsync(env, dbmfp->fhp);
#endif
#else
        else
            ret = __os_fsync(env, dbmfp->fhp);
#endif
    }

    /* If we've opened files to flush pages, close them. */
    if ((t_ret = __memp_close_flush_files(env, 0)) != 0 && ret == 0)
        ret = t_ret;

err:
    free(bharray);
    /*
     * Every exit path passes here, and no async write may outlive this
     * frame: aiow (the ops' cookie) and w->ctx (holding the pgout page
     * copy and the mfp writer count) are stack state, so a completion
     * running after we return would write through a dead frame.  The
     * drains above cover the normal and interrupt paths; this assert
     * catches any future early-exit that forgets one.
     */
    DB_ASSERT(env, nflight == 0);
    if (use_aio)
        do { if ((dbmp->aio_ctx->mtx_aio) != MUTEX_INVALID && mutex_unlock(env, dbmp->aio_ctx->mtx_aio) != 0) return DB_RUNRECOVERY; } while (0);
    if (wrote_totalp != NULL)
        *wrote_totalp = wrote_total;

    return ret;
}

static int __memp_sync_file(struct __env *env, MPOOLFILE *mfp, void *argp, uint32_t *countp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    DB_MPOOLFILE *dbmfp;
    int ret, t_ret;


    if (!mfp->file_written || mfp->no_backing_file || mfp->deadfile || f_isset(mfp->flags, MP_TEMP))
        return 0;
    /*
     * Pin the MPOOLFILE structure into memory, and release the
     * region mutex allowing us to walk the linked list.  We'll
     * re-acquire that mutex to move to the next entry in the list.
     *
     * This works because we only need to flush current entries,
     * we don't care about new entries being added, and the linked
     * list is never re-ordered, a single pass is sufficient.  It
     * requires MPOOLFILE structures removed before we get to them
     * be flushed to disk, but that's nothing new, they could have
     * been removed while checkpoint was running, too.
     *
     * Once we have the MPOOLFILE lock, re-check the MPOOLFILE is
     * not being discarded.  (A thread removing the MPOOLFILE
     * will: hold the MPOOLFILE mutex, set deadfile, drop the
     * MPOOLFILE mutex and then acquire the region MUTEX to walk
     * the linked list and remove the MPOOLFILE structure.  Make
     * sure the MPOOLFILE wasn't marked dead while we waited for
     * the mutex.
     */
    if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if (!mfp->file_written || mfp->deadfile) {
        if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
            return DB_RUNRECOVERY;
        return 0;
    }
    ++mfp->mpf_cnt;
    ++mfp->neutral_cnt;
    if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
        return DB_RUNRECOVERY;

    /*
     * Look for an already open, writable handle (fsync doesn't
     * work on read-only Windows handles).
     */
    DB_MPOOL *dbmp = env->env_mp_handle;
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    for (dbmfp = dbmfq_first(&dbmp->dbmfq); dbmfp != NULL;
         dbmfp = dbmfq_next(dbmfp)) {
        if (dbmfp->mfp != mfp || f_isset(dbmfp->flags, MP_READONLY))
            continue;
        /*
         * We don't want to hold the mutex while calling sync.
         * Increment the DB_MPOOLFILE handle ref count to pin
         * it into memory.
         */
        ++dbmfp->ref;
        break;
    }
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
        return DB_RUNRECOVERY;

    /* If we don't find a handle we can use, open one. */
    if (dbmfp == NULL) {
        ret = __memp_mf_sync(dbmp, mfp, 1);
        if (ret != 0) {
            __db_err(env, ret, DB_STR_A("3028", "%s: unable to flush", "%s"),
                     (char *)R_ADDR(dbmp->reginfo, mfp->path_off));
        }
    } else
        ret = __os_fsync(env, dbmfp->fhp);

    /*
     * Re-acquire the MPOOLFILE mutex, we need it to modify the
     * reference count.
     */
    if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;

    /*
     * If we wrote the file and there are no other references (or there
     * is a single reference, and it's the one we opened to write
     * buffers during checkpoint), clear the file_written flag.  We
     * do this so that applications opening thousands of files don't
     * loop here opening and flushing those files during checkpoint.
     *
     * The danger here is if a buffer were to be written as part of
     * a checkpoint, and then not be flushed to disk.  This cannot
     * happen because we only clear file_written when there are no
     * other users of the MPOOLFILE in the system, and, as we hold
     * the region lock, no possibility of another thread of control
     * racing with us to open a MPOOLFILE.
     */
    if (mfp->mpf_cnt == 1 || (mfp->mpf_cnt == 2 && dbmfp != NULL && f_isset(dbmfp->flags, MP_FLUSH))) {
        mfp->file_written = 0;

        /*
         * We may be the last reference for a MPOOLFILE, as we
         * weren't holding the MPOOLFILE mutex when flushing
         * it's buffers to disk.  If we can discard it, set
         * a flag to schedule a clean-out pass.   (Not likely,
         * I mean, what are the chances that there aren't any
         * buffers in the pool?  Regardless, it might happen.)
         */
        if (mfp->mpf_cnt == 1 && mfp->block_cnt == 0)
            *(int *)argp = 1;
    }

    /*
     * If we found the file we must close it in case we are the last
     * reference to the dbmfp.  NOTE: since we have incremented
     * mfp->mpf_cnt this cannot be the last reference to the mfp.
     * This is important since we are called with the hash bucket
     * locked.  The mfp will get freed via the cleanup pass.
     */
    if (dbmfp != NULL && (t_ret = __memp_fclose(dbmfp, DB_MPOOL_NOLOCK)) != 0 && ret == 0)
        ret = t_ret;

    --mfp->mpf_cnt;
    DB_ASSERT(env, mfp->neutral_cnt != 0);
    --mfp->neutral_cnt;

    /* Unlock the MPOOLFILE. */
    if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
        return DB_RUNRECOVERY;
    return ret;
}

/*
 *	Sync all the files in the environment, open or not.
 */
static int __memp_sync_files(struct __env *env)
{
    MPOOLFILE *mfp, *next_mfp;
    int i, need_discard_pass, ret;

    DB_MPOOL *dbmp = env->env_mp_handle;
    MPOOL *mp = dbmp->reginfo[0].primary;
    need_discard_pass = ret = 0;

    ret = __memp_walk_files(env, mp, __memp_sync_file, &need_discard_pass, 0, DB_STAT_MEMP_NOERROR);

    /*
     * We may need to do a last pass through the MPOOLFILE list -- if we
     * were the last reference to an MPOOLFILE, we need to clean it out.
     */
    if (!need_discard_pass)
        return ret;

    DB_MPOOL_HASH *hp = R_ADDR(dbmp->reginfo, mp->ftab);
    for (i = 0; i < MPOOL_FILE_BUCKETS; i++, hp++) {
retry:
        do { if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
        for (mfp = SH_TAILQ_FIRST(&hp->hash_bucket, __mpoolfile); mfp != NULL; mfp = next_mfp) {
            next_mfp = SH_TAILQ_NEXT(mfp, q, __mpoolfile);
            /*
             * Do a fast check -- we can check for zero/non-zero
             * without a mutex on the MPOOLFILE.  If likely to
             * succeed, lock the MPOOLFILE down and look for real.
             */
            if (mfp->deadfile || mfp->block_cnt != 0 || mfp->mpf_cnt != 0)
                continue;

            if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if (!mfp->deadfile && mfp->block_cnt == 0 && mfp->mpf_cnt == 0) {
                if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
                    return DB_RUNRECOVERY;
                (void)__memp_mf_discard(dbmp, mfp, 0);
                goto retry;
            } else
                do { if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0) return DB_RUNRECOVERY; } while (0);
        }
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
            return DB_RUNRECOVERY;
    }
    return ret;
}

/*
 *	Flush an MPOOLFILE, when no currently open handle is available.
 */
int __memp_mf_sync(DB_MPOOL *dbmp, MPOOLFILE *mfp, int locked)
{
    DB_FH *fhp;
    DB_MPOOL_HASH *hp = NULL;
    MPOOL *mp;
    int ret, t_ret;
    char *rpath;

    struct __env *env = dbmp->env;

    /*
     * We need to be holding the hash lock: we're using the path name
     * and __memp_nameop might try and rename the file.
     */
    if (!locked) {
        mp = dbmp->reginfo[0].primary;
        hp = R_ADDR(dbmp->reginfo, mp->ftab);
        hp += FNBUCKET(R_ADDR(dbmp->reginfo, mfp->fileid_off), DB_FILE_ID_LEN);
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
    }

    if ((ret = __db_appname(env, DB_APP_DATA, R_ADDR(dbmp->reginfo, mfp->path_off), NULL,
                            &rpath)) == 0) {
        ret = __os_open(env, rpath, 0, 0, 0, &fhp);
        if (ret == 0) {
            ret = __os_fsync(env, fhp);
            if ((t_ret = __os_closehandle(env, fhp)) != 0 && ret == 0)
                ret = t_ret;
        }
        free(rpath);
    }

    if (hp != NULL && hp->mtx_hash != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
        return DB_RUNRECOVERY;

    return ret;
}

/*
 *	Close files opened only to flush buffers.
 */
static int __memp_close_flush_files(struct __env *env, int dosync)
{
    DB_MPOOLFILE *dbmfp;
    MPOOLFILE *mfp;
    int ret;

    DB_MPOOL *dbmp = env->env_mp_handle;

    /*
     * The routine exists because we must close files opened by sync to
     * flush buffers.  There are two cases: first, extent files have to
     * be closed so they may be removed when empty.  Second, regular
     * files have to be closed so we don't run out of descriptors (for
     * example, an application partitioning its data into databases
     * based on timestamps, so there's a continually increasing set of
     * files).
     *
     * We mark files opened in the __memp_bhwrite() function with the
     * MP_FLUSH flag.  Here we walk through our file descriptor list,
     * and, if a file was opened by __memp_bhwrite(), we close it.
     */
retry:
    do { if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
    for (dbmfp = dbmfq_first(&dbmp->dbmfq); dbmfp != NULL;
         dbmfp = dbmfq_next(dbmfp)) {
        if (f_isset(dbmfp->flags, MP_FLUSH)) {
            f_clear(&dbmfp->flags, MP_FLUSH);
            if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
                return DB_RUNRECOVERY;
            if (dosync) {
                /*
                     * If we have the only open handle on the file,
                     * clear the dirty flag so we don't re-open and
                     * sync it again when discarding the MPOOLFILE
                     * structure.  Clear the flag before the sync
                     * so can't race with a thread writing the file.
                     */
                mfp = dbmfp->mfp;
                if (mfp->mpf_cnt == 1) {
                    if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
                        return DB_RUNRECOVERY;
                    if (mfp->mpf_cnt == 1)
                        mfp->file_written = 0;
                    if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
                        return DB_RUNRECOVERY;
                }
                ret = __os_fsync(env, dbmfp->fhp);
                if (ret != 0)
                    return ret;
            }
            if ((ret = __memp_fclose(dbmfp, DB_FLUSH)) != 0)
                return ret;
            goto retry;
        }
    }
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
        return DB_RUNRECOVERY;

    return 0;
}

static int __bhcmp(const void *p1, const void *p2)
{

    const BH_TRACK *bhp1 = p1;
    const BH_TRACK *bhp2 = p2;

    /* Sort by file (shared memory pool offset). */
    if (bhp1->track_off < bhp2->track_off)
        return -1;
    if (bhp1->track_off > bhp2->track_off)
        return 1;

    /*
     * !!!
     * Defend against badly written quicksort code calling the comparison
     * function with two identical pointers (e.g., WATCOM C++ (Power++)).
     */
    if (bhp1->track_pgno < bhp2->track_pgno)
        return -1;
    if (bhp1->track_pgno > bhp2->track_pgno)
        return 1;
    return 0;
}
