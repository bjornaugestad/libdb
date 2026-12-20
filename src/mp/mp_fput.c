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
#include "dbinc/db_env.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"

#ifdef HAVE_DST
#include "sim_buggify.h" /* DST buggify points (--enable-dst only). */
#endif

/*
 *	Should every __memp_fput bump c_mp->put_counter (the pre-RFC-0015-S3
 *	behaviour), rather than only the put that actually releases a buffer
 *	to the allocator?
 *
 *	Off by default: the allocator's give-up heuristic (mp_alloc.c) only
 *	wants to know whether a buffer became reclaimable in this cache region
 *	since it started scanning, and that is exactly a ref-to-reclaimable
 *	drop, not any fput.  Counting only those takes the shared-line write
 *	off the hot multi-pinned read path.  DB_MP_PUT_COUNTER_EAGER restores
 *	the unconditional per-fput bump so the A/B can run on ONE binary with
 *	only a runtime switch varying, following the DB_LOCK_REFRESH_LOCK_MUTEX
 *	(lock.c) and DB_NO_OPTREAD (bt_search.c) precedents.  Cached in a
 *	process-local static: it is a pure performance choice with no
 *	region-visible consequence, so attachers need not agree.
 */
static int __memp_put_counter_eager(void)
{
    static int cached = -1;

    if (cached == -1)
        cached = getenv("DB_MP_PUT_COUNTER_EAGER") != NULL ? 1 : 0;
    return cached;
}

/*
 *	DB_MPOOLFILE->put pre/post processing.
 */
int __memp_fput_pp(DB_MPOOLFILE *dbmfp, void *pgaddr, DB_CACHE_PRIORITY priority, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret, t_ret;

    struct __env *env = dbmfp->env;

    if (flags != 0)
        return (__db_ferr(env, "DB_MPOOLFILE->put", 0));

    MPF_ILLEGAL_BEFORE_OPEN(dbmfp, "DB_MPOOLFILE->put");

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    ret = __memp_fput(dbmfp, ip, pgaddr, priority);
    if (IS_ENV_REPLICATED(env) && (t_ret = __op_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    return ret;
}

/*
 *	DB_MPOOLFILE->put.
 */
int __memp_fput(DB_MPOOLFILE *dbmfp, DB_THREAD_INFO *ip, void *pgaddr, DB_CACHE_PRIORITY priority)
{
    BH *bhp;
    DB_ENV *dbenv;
    DB_MPOOL *dbmp;
    DB_MPOOL_HASH *hp;
    struct __env *env;
    MPOOL *c_mp;
    MPOOLFILE *mfp;
    PIN_LIST *list, *lp;
    REGINFO *infop, *reginfo;
    roff_t b_ref;
    int region;
    int ret;
    uint32_t warmth;
    char buf[DB_THREADID_STRLEN];

    env = dbmfp->env;
    dbenv = env->env_dbenv;
    dbmp = env->env_mp_handle;
    mfp = dbmfp->mfp;
    bhp = (BH *)((uint8_t *)pgaddr - SSZA(BH, buf));
    ret = 0;

    /*
     * If this is marked dummy, we are using it to unpin a buffer for
     * another thread.
     */
    if (f_isset(dbmfp->flags, MP_DUMMY))
        goto unpin;

    /*
     * If we're mapping the file, there's nothing to do.  Because we can
     * stop mapping the file at any time, we have to check on each buffer
     * to see if the address we gave the application was part of the map
     * region.
     */
    if (dbmfp->addr != NULL && pgaddr >= dbmfp->addr &&
        (uint8_t *)pgaddr <= (uint8_t *)dbmfp->addr + dbmfp->len)
        return 0;

    DB_ASSERT(env, env_is_recovering(env) || bhp->pgno <= mfp->last_pgno || f16_isset((bhp)->flags, BH_FREED) ||
                       !SH_CHAIN_SINGLETON(bhp, vc));
#ifndef NDEBUG
    /*
     * Decrement the per-file pinned buffer count (mapped pages aren't
     * counted).
     */
    MPOOL_SYSTEM_LOCK(env);
    if (dbmfp->pinref == 0) {
        MPOOL_SYSTEM_UNLOCK(env);
        __db_errx(env, DB_STR_A("3011", "%s: more pages returned than retrieved", "%s"),
                  __memp_fn(dbmfp));
        return (__env_panic(env, EACCES));
    }
    --dbmfp->pinref;
    MPOOL_SYSTEM_UNLOCK(env);
#endif

unpin:
    infop = &dbmp->reginfo[bhp->region];
    c_mp = infop->primary;
    hp = R_ADDR(infop, c_mp->htab);
    hp = &hp[bhp->bucket];

    /*
     * Check for a reference count going to zero.  This can happen if the
     * application returns a page twice.
     */
    if (atomic_read(&bhp->ref) == 0) {
        __db_errx(env, DB_STR_A("3012", "%s: page %lu: unpinned page returned", "%s %lu"),
                  __memp_fn(dbmfp), (unsigned long)bhp->pgno);
        DB_ASSERT(env, atomic_read(&bhp->ref) != 0);
        return (__env_panic(env, EACCES));
    }

    /*
     * Note the activity so allocation won't decide to quit.  The allocator
     * only snapshots this once it is already aggressive and compares it to
     * see whether a buffer became reclaimable meanwhile (mp_alloc.c), so
     * the signal we owe it is "did someone free a buffer in this region",
     * not "did someone call fput".  Bumping it on the ref-to-reclaimable
     * drop below (and nowhere else) keeps that exact meaning while taking
     * the shared-line write off every multi-pinned put -- the hot read
     * path, where the buffer stays pinned and never becomes a candidate.
     * RFC 0015 S3.  DB_MP_PUT_COUNTER_EAGER restores the per-fput bump.
     */
    if (__memp_put_counter_eager())
        ++c_mp->put_counter;

    if (ip != NULL) {
        reginfo = env->env_reginfo;
        list = R_ADDR(reginfo, ip->dbth_pinlist);
        region = (int)(infop - dbmp->reginfo);
        b_ref = R_OFFSET(infop, bhp);
        for (lp = list; lp < &list[ip->dbth_pinmax]; lp++)
            if (lp->b_ref == b_ref && lp->region == region)
                break;

        if (lp == &list[ip->dbth_pinmax]) {
            __db_errx(env,
                      DB_STR_A("3013", "__memp_fput: pinned buffer not found for thread %s", "%s"),
                      dbenv->thread_id_string(dbenv, ip->dbth_pid, ip->dbth_tid, buf));
            return (__env_panic(env, EINVAL));
        }

        lp->b_ref = INVALID_ROFF;
        ip->dbth_pincount--;
    }

    /*
     * Mark the file dirty.
     */
    if (f16_isset((bhp)->flags, BH_EXCLUSIVE) && f16_isset((bhp)->flags, BH_DIRTY)) {
        DB_ASSERT(env, atomic_read_relaxed(&hp->hash_page_dirty) > 0);
        mfp->file_written = 1;
    }

    /*
     * If more than one reference to the page we're done.  Ignore the
     * discard flags (for now) and leave the buffer's priority alone.
     * We are doing this a little early as the remaining ref may or
     * may not be a write behind.  If it is we set the priority
     * here, if not it will get set again later.  We might race
     * and miss setting the priority which would leave it wrong
     * for a while.
     */
    DB_ASSERT(env, atomic_read(&bhp->ref) != 0);
    if (atomic_dec(&bhp->ref) > 1 ||
        (atomic_read(&bhp->ref) == 1 && !f16_isset((bhp)->flags, BH_DIRTY))) {
        /*
         * __memp_pgwrite only has a shared lock while it clears
         * the BH_DIRTY bit. If we only have a shared latch then
         * we can't touch the flags bits.
         */
        if (f16_isset((bhp)->flags, BH_EXCLUSIVE))
            bh_clear_exclusive(bhp);
        if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
            return DB_RUNRECOVERY;
        return 0;
    }

    /*
     * This put released the buffer's last retaining reference, so it just
     * became a candidate for the allocator -- the one event the allocator's
     * give-up heuristic cares about.  Record it here, per cache region.
     * (Skipped when DB_MP_PUT_COUNTER_EAGER already bumped it above.)
     */
    if (!__memp_put_counter_eager())
        ++c_mp->put_counter;

    /* The buffer should not be accessed again. */
#ifdef DIAG_MVCC
    do { if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
    if (BH_REFCOUNT(bhp) == 0)
        MVCC_MPROTECT(bhp->buf, mfp->pagesize, 0);
    if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
        return DB_RUNRECOVERY;
#endif

    /*
     * CLOCK warmth update.  Warmth encodes access frequency: each access
     * climbs the buffer one step toward a cap derived from the access
     * priority hint, and the eviction hand decrements warmth as it sweeps.
     * A frequently-accessed (hot) buffer climbs to its cap and then stays
     * there with no further store (the climb is read-first), so the hot
     * read path is free of shared writes; a buffer touched once by a scan
     * only reaches warmth 1 and is aged out well before the hot set.  We
     * don't lock the warmth; a benign race only mis-warms a buffer briefly.
     */
    if (priority == DB_PRIORITY_VERY_LOW || mfp->priority == MPOOL_PRI_VERY_LOW)
        bhp->priority = MPOOL_CLOCK_VERY_LOW;
#ifdef HAVE_DST
    /*
     * BUGGIFY mp.evict_cold: pin this buffer at the COLDEST warmth
     * regardless of its access hint, so the CLOCK hand evicts it first.
     * Legal-but-pessimal: warmth is a pure eviction-ORDER hint (it never
     * affects what a page contains or whether it is written back before
     * reuse -- that is the dirty/latch machinery), so forcing a buffer
     * cold only makes the cache churn harder and re-read more often,
     * exercising the read-back path.  Never a correctness change.
     */
    else if (DB_BUGGIFY(BUGGIFY_MP_EVICT_COLD))
        bhp->priority = MPOOL_CLOCK_VERY_LOW;
#endif
    else if (priority == DB_PRIORITY_HIGH || priority == DB_PRIORITY_VERY_HIGH) {
        /* Explicit high-priority hint pins the buffer at the ceiling. */
        if (bhp->priority < MPOOL_CLOCK_MAX)
            bhp->priority = MPOOL_CLOCK_MAX;
    } else {

        uint32_t cap = (priority == DB_PRIORITY_LOW || mfp->priority == MPOOL_PRI_LOW) ? MPOOL_CLOCK_LOW
                                                                              : MPOOL_CLOCK_MAX;
        if (f16_isset((bhp)->flags, BH_DIRTY) && cap <= MPOOL_CLOCK_MAX - MPOOL_CLOCK_DIRTY_BOOST)
            cap += MPOOL_CLOCK_DIRTY_BOOST;
        warmth = bhp->priority;
        if (warmth < cap)
            bhp->priority = warmth + 1;
    }

    /*
     * __memp_pgwrite only has a shared lock while it clears the
     * BH_DIRTY bit. If we only have a shared latch then we can't
     * touch the flags bits.
     */
    if (f16_isset((bhp)->flags, BH_EXCLUSIVE))
        bh_clear_exclusive(bhp);
    if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
        return DB_RUNRECOVERY;

    return ret;
}

/*
 *	Unpin buffers pinned by a thread.
 */
int __memp_unpin_buffers(struct __env *env, DB_THREAD_INFO *ip)
{
    BH *bhp;
    DB_MPOOLFILE dbmf;
    PIN_LIST *list, *lp;
    REGINFO *rinfop, *reginfo;
    int ret;

    memset(&dbmf, 0, sizeof(dbmf));
    dbmf.env = env;
    dbmf.flags = MP_DUMMY;
    DB_MPOOL *dbmp = env->env_mp_handle;
    reginfo = env->env_reginfo;

    list = R_ADDR(reginfo, ip->dbth_pinlist);
    for (lp = list; lp < &list[ip->dbth_pinmax]; lp++) {
        if (lp->b_ref == INVALID_ROFF)
            continue;
        rinfop = &dbmp->reginfo[lp->region];
        bhp = R_ADDR(rinfop, lp->b_ref);
        dbmf.mfp = R_ADDR(dbmp->reginfo, bhp->mf_offset);
        if ((ret = __memp_fput(&dbmf, ip, (uint8_t *)bhp + SSZA(BH, buf),
                               DB_PRIORITY_UNCHANGED)) != 0)
            return ret;
    }
    return 0;
}

/*
 *	Mark a resident buffer as non-evictable ("wired").  Used for B-tree
 *	internal/root pages so the Stage 1 optimistic descent can read them
 *	without the frame being reclaimed under it.  The set is a plain
 *	monotonic store to a dedicated byte (not the flags word), safe to do
 *	while the caller holds only a shared buffer latch; the byte is reset to
 *	0 wherever a buffer header is (re)initialized.
 *
 *	If wiredp is non-NULL it is set to 1 iff the frame is wired (and so
 *	guaranteed resident) on return -- either newly wired here or already
 *	wired -- and 0 otherwise (an mmap'd page, or the per-region cap was
 *	reached).  Callers that cache the frame address for later lock-free
 *	reads MUST only do so when *wiredp is 1; a non-wired frame is evictable
 *	and its address may dangle.
 */
int __memp_wire(DB_MPOOLFILE *dbmfp, void *pgaddr, int *wiredp)
{

    if (wiredp != NULL)
        *wiredp = 0;

    /*
     * A memory-mapped (read-only) file hands back a pointer into the mmap
     * region, not a buffer frame, so the BH back-computation below would be
     * a wild pointer.  Such pages are never in the buffer pool and never
     * evicted, so there is nothing to wire (and nothing that can dangle).
     */
    if (dbmfp->addr != NULL && pgaddr >= dbmfp->addr &&
        (uint8_t *)pgaddr <= (uint8_t *)dbmfp->addr + dbmfp->len)
        return 0;

    BH *bhp = (BH *)((uint8_t *)pgaddr - SSZA(BH, buf));
    if (bhp->wired != 0) {
        if (wiredp != NULL)
            *wiredp = 1;
        return 0;
    }

    /*
     * Cap wiring at MPOOL_WIRED_MAX_PCT of the region's buffers so wiring
     * can never starve the cache.  Over the cap this is a no-op (the frame
     * stays evictable and the descent uses a normal pin).  The count is
     * approximate under races, which is fine for a cap.  Compute the limit
     * as (pages * PCT) / 100 so it does not round down to zero for caches
     * smaller than 100 buffers.
     */
    struct __env *env = dbmfp->env;
    DB_MPOOL *dbmp = env->env_mp_handle;
    MPOOL *c_mp = dbmp->reginfo[bhp->region].primary;
    int64_t limit = (int64_t)c_mp->pages * MPOOL_WIRED_MAX_PCT / 100;
    if (atomic_read_relaxed(&c_mp->wired_pages) >= limit)
        return 0;

    bhp->wired = 1;
    (void)atomic_inc(&c_mp->wired_pages);
    if (wiredp != NULL)
        *wiredp = 1;
    return 0;
}

/*
 *	Clear the wired mark on a buffer (e.g. when its page is freed) so the
 *	frame becomes evictable again.  Safe on mmap'd pages (no-op).
 */
int __memp_unwire(DB_MPOOLFILE *dbmfp, void *pgaddr)
{

    if (dbmfp->addr != NULL && pgaddr >= dbmfp->addr &&
        (uint8_t *)pgaddr <= (uint8_t *)dbmfp->addr + dbmfp->len)
        return 0;

    BH *bhp = (BH *)((uint8_t *)pgaddr - SSZA(BH, buf));
    if (bhp->wired == 0)
        return 0;

    bhp->wired = 0;
    struct __env *env = dbmfp->env;
    DB_MPOOL *dbmp = env->env_mp_handle;
    MPOOL *c_mp = dbmp->reginfo[bhp->region].primary;
    (void)atomic_dec(&c_mp->wired_pages);
    return 0;
}
