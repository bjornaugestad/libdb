/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2006, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

static int __memp_add_bucket(DB_MPOOL *);
static int __memp_add_region(DB_MPOOL *);
static int __memp_map_regions(DB_MPOOL *);
static int __memp_merge_buckets(DB_MPOOL *, uint32_t, uint32_t, uint32_t);
static int __memp_remove_bucket(DB_MPOOL *);
static int __memp_remove_region(DB_MPOOL *);

int __memp_get_bucket(ENV *env, MPOOLFILE *mfp, db_pgno_t pgno, REGINFO **infopp,
    DB_MPOOL_HASH **hpp, uint32_t *bucketp)
{
    DB_MPOOL *dbmp;
    DB_MPOOL_HASH *hp;
    MPOOL *c_mp, *mp;
    REGINFO *infop;
    roff_t mf_offset;
    uint32_t bucket, nbuckets, new_bucket, new_nbuckets, region;
    uint32_t *regids;
    int ret;

    dbmp = env->env_mp_handle;
    mf_offset = R_OFFSET(dbmp->reginfo, mfp);
    mp = dbmp->reginfo[0].primary;
    ret = 0;

    for (;;) {
        nbuckets = mp->nbuckets;
        MP_BUCKET(mf_offset, pgno, nbuckets, bucket);

        /*
         * Once we work out which region we are looking in, we have to
         * check that we have that region mapped, and that the version
         * we have matches the ID in the main mpool region.  Otherwise
         * we have to go and map in any regions that don't match and
         * retry.
         */
        region = NREGION(mp, bucket);
        regids = R_ADDR(dbmp->reginfo, mp->regids);

        for (;;) {
            infop = *infopp = &dbmp->reginfo[region];
            c_mp = infop->primary;

            /* If we have the correct region mapped, we're done. */
            if (c_mp != NULL && regids[region] == infop->id)
                break;
            if ((ret = __memp_map_regions(dbmp)) != 0)
                return ret;
        }

        /* If our caller wants the hash bucket, lock it here. */
        if (hpp != NULL) {
            hp = R_ADDR(infop, c_mp->htab);
            hp = &hp[bucket - region * mp->htab_buckets];

            if ((hp->mtx_hash) != MUTEX_INVALID && mutex_readlock(env, hp->mtx_hash, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;

            /*
             * Check that we still have the correct region mapped.
             */
            if (regids[region] != infop->id) {
                if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
                    return DB_RUNRECOVERY;
                continue;
            }

            /*
             * Now that the bucket is locked, we need to check that
             * the cache has not been resized while we waited.
             */
            new_nbuckets = mp->nbuckets;
            if (nbuckets != new_nbuckets) {
                MP_BUCKET(mf_offset, pgno, new_nbuckets, new_bucket);

                if (new_bucket != bucket) {
                    if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
                        return DB_RUNRECOVERY;
                    continue;
                }
            }

            *hpp = hp;
        }

        break;
    }

    if (bucketp != NULL)
        *bucketp = bucket - region * mp->htab_buckets;
    return ret;
}

static int __memp_merge_buckets(DB_MPOOL *dbmp, uint32_t new_nbuckets, uint32_t old_bucket,
    uint32_t new_bucket)
{
    BH *alloc_bhp, *bhp, *current_bhp, *new_bhp, *next_bhp;
    DB_LSN vlsn;
    DB_MPOOL_HASH *new_hp, *old_hp;
    ENV *env;
    MPOOL *mp, *new_mp, *old_mp;
    MPOOLFILE *mfp;
    REGINFO *new_infop, *old_infop;
    uint32_t bucket, high_mask, new_region, old_region;
    int ret;

    env = dbmp->env;
    mp = dbmp->reginfo[0].primary;
    new_bhp = NULL;
    ret = 0;

    MP_MASK(new_nbuckets, high_mask);

    old_region = NREGION(mp, old_bucket);
    old_infop = &dbmp->reginfo[old_region];
    old_mp = old_infop->primary;
    old_hp = R_ADDR(old_infop, old_mp->htab);
    old_hp = &old_hp[old_bucket - old_region * mp->htab_buckets];

    new_region = NREGION(mp, new_bucket);
    new_infop = &dbmp->reginfo[new_region];
    new_mp = new_infop->primary;
    new_hp = R_ADDR(new_infop, new_mp->htab);
    new_hp = &new_hp[new_bucket - new_region * mp->htab_buckets];

    /*
     * Before merging, we need to check that there are no old buffers left
     * in the target hash bucket after a previous split.
     */
free_old:
    do { if ((new_hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, new_hp->mtx_hash, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
    SH_TAILQ_FOREACH(bhp, &new_hp->hash_bucket, hq, __bh)
    {
        MP_BUCKET(bhp->mf_offset, bhp->pgno, mp->nbuckets, bucket);

        if (bucket != new_bucket) {
            /*
             * There is no way that an old buffer can be locked
             * after a split, since everyone will look for it in
             * the new hash bucket.
             */
            DB_ASSERT(env, !f16_isset((bhp)->flags, BH_DIRTY) && atomic_read(&bhp->ref) == 0);
            atomic_inc(&bhp->ref);
            mfp = R_ADDR(dbmp->reginfo, bhp->mf_offset);
            if ((ret = __memp_bhfree(dbmp, new_infop, mfp, new_hp, bhp, BH_FREE_FREEMEM)) != 0) {
                if ((new_hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, new_hp->mtx_hash) != 0)
                    return DB_RUNRECOVERY;
                return ret;
            }

            /*
             * The free has modified the list of buffers and
             * dropped the mutex.  We need to start again.
             */
            goto free_old;
        }
    }
    if ((new_hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, new_hp->mtx_hash) != 0)
        return DB_RUNRECOVERY;

    /*
     * Before we begin, make sure that all of the buffers we care about are
     * not in use and not frozen.  We do this because we can't drop the old
     * hash bucket mutex once we start moving buffers around.
     */
retry:
    do { if ((old_hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, old_hp->mtx_hash, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
    SH_TAILQ_FOREACH(bhp, &old_hp->hash_bucket, hq, __bh)
    {
        MP_HASH_BUCKET(MP_HASH(bhp->mf_offset, bhp->pgno), new_nbuckets, high_mask, bucket);

        if (bucket == new_bucket && atomic_read(&bhp->ref) != 0) {
            if ((old_hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, old_hp->mtx_hash) != 0)
                return DB_RUNRECOVERY;
            __os_yield(env, 0, 0);
            goto retry;
        } else if (bucket == new_bucket && f16_isset((bhp)->flags, BH_FROZEN)) {
            atomic_inc(&bhp->ref);
            /*
             * We need to drop the hash bucket mutex to avoid
             * self-blocking when we allocate a new buffer.
             */
            if ((old_hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, old_hp->mtx_hash) != 0)
                return DB_RUNRECOVERY;
            if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_lock(env, bhp->mtx_buf, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            bh_set_exclusive(bhp);
            if (BH_OBSOLETE(bhp, old_hp->old_reader, vlsn))
                alloc_bhp = NULL;
            else {
                mfp = R_ADDR(dbmp->reginfo, bhp->mf_offset);
                if ((ret = __memp_alloc(dbmp, old_infop, mfp, 0, NULL, &alloc_bhp)) != 0)
                    goto err;
            }
            /*
             * But we need to lock the hash bucket again before
             * thawing the buffer.  The call to __memp_bh_thaw
             * will unlock the hash bucket mutex.
             */
            if ((old_hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, old_hp->mtx_hash, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            if (f16_isset((bhp)->flags, BH_THAWED)) {
                ret = __memp_bhfree(dbmp, old_infop, NULL, NULL, alloc_bhp,
                                    BH_FREE_FREEMEM | BH_FREE_UNLOCKED);
            } else
                ret = __memp_bh_thaw(dbmp, old_infop, old_hp, bhp, alloc_bhp);

            /*
             * We've dropped the mutex in order to thaw, so we need
             * to go back to the beginning and check that all of
             * the buffers we care about are still unlocked and
             * unreferenced.
             */
err:
            atomic_dec(&bhp->ref);
            bh_clear_exclusive(bhp);
            if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
                return DB_RUNRECOVERY;
            if (ret != 0)
                return ret;
            goto retry;
        }
    }

    /*
     * We now know that all of the buffers we care about are unlocked and
     * unreferenced.  Go ahead and copy them.
     */
    SH_TAILQ_FOREACH(bhp, &old_hp->hash_bucket, hq, __bh)
    {
        MP_HASH_BUCKET(MP_HASH(bhp->mf_offset, bhp->pgno), new_nbuckets, high_mask, bucket);
        mfp = R_ADDR(dbmp->reginfo, bhp->mf_offset);

        /*
         * We ignore buffers that don't hash to the new bucket.  We
         * could also ignore clean buffers which are not part of a
         * multiversion chain as long as they have a backing file.
         */
        if (bucket != new_bucket ||
            (!f16_isset((bhp)->flags, BH_DIRTY) && SH_CHAIN_SINGLETON(bhp, vc) && !mfp->no_backing_file))
            continue;

        for (current_bhp = bhp, next_bhp = NULL; current_bhp != NULL;
             current_bhp = SH_CHAIN_PREV(current_bhp, vc, __bh), next_bhp = alloc_bhp) {
            /* Allocate in the new region. */
            if ((ret = __memp_alloc(dbmp, new_infop, mfp, 0, NULL, &alloc_bhp)) != 0)
                break;

            alloc_bhp->ref = current_bhp->ref;
            alloc_bhp->priority = current_bhp->priority;
            alloc_bhp->pgno = current_bhp->pgno;
            alloc_bhp->mf_offset = current_bhp->mf_offset;
            alloc_bhp->flags = current_bhp->flags;
            alloc_bhp->td_off = current_bhp->td_off;

            /*
             * We've duplicated the buffer, so now we need to
             * update reference counts, including the counts in the
             * per-MPOOLFILE and the transaction detail (for MVCC
             * buffers).
             */
            if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            ++mfp->block_cnt;
            if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
                return DB_RUNRECOVERY;

            if (alloc_bhp->td_off != INVALID_ROFF &&
                (ret = __txn_add_buffer(env,
                                        R_ADDR(&env->env_tx_handle->reginfo, alloc_bhp->td_off))) != 0)
                break;

            memcpy(alloc_bhp->buf, bhp->buf, mfp->pagesize);

            /*
             * We build up the MVCC chain first, then insert the
             * head (stored in new_bhp) once.
             */
            if (next_bhp == NULL) {
                SH_CHAIN_INIT(alloc_bhp, vc);
                new_bhp = alloc_bhp;
            } else
                SH_CHAIN_INSERT_BEFORE(next_bhp, alloc_bhp, vc, __bh);
        }

        DB_ASSERT(env, new_hp->mtx_hash != old_hp->mtx_hash);
        if ((new_hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, new_hp->mtx_hash, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        SH_TAILQ_INSERT_TAIL(&new_hp->hash_bucket, new_bhp, hq);
        if (f16_isset((new_bhp)->flags, BH_DIRTY))
            atomic_inc(&new_hp->hash_page_dirty);

        if (f16_isset((bhp)->flags, BH_DIRTY)) {
            f16_clear(&(bhp)->flags, BH_DIRTY);
            atomic_dec(&old_hp->hash_page_dirty);
        }
        if ((new_hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, new_hp->mtx_hash) != 0)
            return DB_RUNRECOVERY;
    }

    if (ret == 0)
        mp->nbuckets = new_nbuckets;
    if ((old_hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, old_hp->mtx_hash) != 0)
        return DB_RUNRECOVERY;

    return ret;
}

static int __memp_add_bucket(DB_MPOOL *dbmp)
{
    ENV *env;
    MPOOL *mp;
    uint32_t high_mask, new_bucket, old_bucket;

    env = dbmp->env;
    mp = dbmp->reginfo[0].primary;

    new_bucket = mp->nbuckets;
    /* We should always be adding buckets to the last region. */
    DB_ASSERT(env, NREGION(mp, new_bucket) == mp->nreg - 1);
    MP_MASK(mp->nbuckets, high_mask);
    old_bucket = new_bucket & (high_mask >> 1);

    /*
     * With fixed-sized regions, the new region is always smaller than the
     * existing total cache size, so buffers always need to be copied.  If
     * we implement variable region sizes, it's possible that we will be
     * splitting a hash bucket in the new region.  Catch that here.
     */
    DB_ASSERT(env, NREGION(mp, old_bucket) != NREGION(mp, new_bucket));

    return (__memp_merge_buckets(dbmp, mp->nbuckets + 1, old_bucket, new_bucket));
}

static int __memp_add_region(DB_MPOOL *dbmp)
{
    ENV *env;
    MPOOL *mp;
    REGINFO *infop;
    int ret;
    roff_t cache_size, reg_size;
    u_int i;
    uint32_t *regids;

    env = dbmp->env;
    mp = dbmp->reginfo[0].primary;
    cache_size = (roff_t)mp->gbytes * GIGABYTE + mp->bytes;

    /* All cache regions are the same size. */
    reg_size = dbmp->reginfo[0].rp->size;
    ret = 0;

    infop = &dbmp->reginfo[mp->nreg];
    infop->env = env;
    infop->type = REGION_TYPE_MPOOL;
    infop->id = INVALID_REGION_ID;
    infop->flags = REGION_CREATE_OK;
    if ((ret = __env_region_attach(env, infop, reg_size, reg_size)) != 0)
        return ret;
    if ((ret = __memp_init(env, dbmp, mp->nreg, mp->htab_buckets, mp->max_nreg)) != 0)
        return ret;
    cache_size += reg_size;
    mp->gbytes = (uint32_t)(cache_size / GIGABYTE);
    mp->bytes = (uint32_t)(cache_size % GIGABYTE);
    regids = R_ADDR(dbmp->reginfo, mp->regids);
    regids[mp->nreg++] = infop->id;

    for (i = 0; i < mp->htab_buckets; i++)
        if ((ret = __memp_add_bucket(dbmp)) != 0)
            break;

    return ret;
}

static int __memp_remove_bucket(DB_MPOOL *dbmp)
{
    ENV *env;
    MPOOL *mp;
    uint32_t high_mask, new_bucket, old_bucket;

    env = dbmp->env;
    mp = dbmp->reginfo[0].primary;

    old_bucket = mp->nbuckets - 1;

    /* We should always be removing buckets from the last region. */
    DB_ASSERT(env, NREGION(mp, old_bucket) == mp->nreg - 1);
    MP_MASK(mp->nbuckets - 1, high_mask);
    new_bucket = old_bucket & (high_mask >> 1);

    return (__memp_merge_buckets(dbmp, mp->nbuckets - 1, old_bucket, new_bucket));
}

static int __memp_remove_region(DB_MPOOL *dbmp)
{
    DB_MPOOL_HASH *hp;
    ENV *env;
    MPOOL *mp;
    REGINFO *infop;
    int ret;
    roff_t cache_size, reg_size;
    u_int i;

    env = dbmp->env;
    mp = dbmp->reginfo[0].primary;
    reg_size = dbmp->reginfo[0].rp->size;
    cache_size = (roff_t)mp->gbytes * GIGABYTE + mp->bytes;
    ret = 0;

    if (mp->nreg == 1) {
        __db_errx(env, DB_STR("3019", "cannot remove the last cache"));
        return EINVAL;
    }

    for (i = 0; i < mp->htab_buckets; i++)
        if ((ret = __memp_remove_bucket(dbmp)) != 0)
            return ret;

    /*
     * Detach from the region then destroy it.  Live cache regions occupy
     * reginfo[0 .. nreg-1], so the last one -- the region being removed --
     * is at index nreg-1.  (The add path uses reginfo[nreg] because it is
     * initializing the next, not-yet-counted slot before incrementing nreg;
     * removal is the mirror and must index the last LIVE region, else it
     * detaches/munmaps a stale slot one past the end -> SIGSEGV.)
     */
    infop = &dbmp->reginfo[mp->nreg - 1];
    if (env_isset_flags(env, ENV_PRIVATE)) {
        hp = R_ADDR(infop, ((MPOOL *)infop->primary)->htab);
        for (i = 0; i < env->env_dbenv->mp_mtxcount; i++)
            if ((ret = __mutex_free(env, &hp[i].mtx_hash)) != 0)
                return ret;
    }

    ret = __env_region_detach(env, infop, 1);
    if (ret == 0) {
        mp->nreg--;
        cache_size -= reg_size;
        mp->gbytes = (uint32_t)(cache_size / GIGABYTE);
        mp->bytes = (uint32_t)(cache_size % GIGABYTE);
    }

    return ret;
}

static int __memp_map_regions(DB_MPOOL *dbmp)
{
    ENV *env;
    MPOOL *mp;
    int ret;
    u_int i;
    uint32_t *regids;

    env = dbmp->env;
    mp = dbmp->reginfo[0].primary;
    regids = R_ADDR(dbmp->reginfo, mp->regids);
    ret = 0;

    for (i = 1; i < mp->nreg; ++i) {
        if (dbmp->reginfo[i].primary != NULL && dbmp->reginfo[i].id == regids[i])
            continue;

        if (dbmp->reginfo[i].primary != NULL)
            ret = __env_region_detach(env, &dbmp->reginfo[i], 0);

        dbmp->reginfo[i].env = env;
        dbmp->reginfo[i].type = REGION_TYPE_MPOOL;
        dbmp->reginfo[i].id = regids[i];
        dbmp->reginfo[i].flags = REGION_JOIN_OK;
        if ((ret = __env_region_attach(env, &dbmp->reginfo[i], 0, 0)) != 0)
            return ret;
        dbmp->reginfo[i].primary = R_ADDR(&dbmp->reginfo[i], dbmp->reginfo[i].rp->primary);
    }

    for (; i < mp->max_nreg; i++)
        if (dbmp->reginfo[i].primary != NULL &&
            (ret = __env_region_detach(env, &dbmp->reginfo[i], 0)) != 0)
            break;

    return ret;
}

int __memp_resize(DB_MPOOL *dbmp, uint32_t gbytes, uint32_t bytes)
{
    ENV *env;
    MPOOL *mp;
    int ret;
    uint32_t ncache;
    roff_t reg_size, total_size;

    env = dbmp->env;
    mp = dbmp->reginfo[0].primary;
    reg_size = dbmp->reginfo[0].rp->size;
    total_size = (roff_t)gbytes * GIGABYTE + bytes;
    ncache = (uint32_t)((total_size + reg_size / 2) / reg_size);

    if (ncache < 1)
        ncache = 1;
    else if (ncache > mp->max_nreg) {
        __db_errx(env,
                  DB_STR_A("3020", "cannot resize to %lu cache regions: maximum is %lu", "%lu %lu"),
                  (u_long)ncache, (u_long)mp->max_nreg);
        return EINVAL;
    }

    ret = 0;
    if ((mp->mtx_resize) != MUTEX_INVALID && mutex_lock(env, mp->mtx_resize, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    while (mp->nreg != ncache)
        if ((ret = (mp->nreg < ncache ? __memp_add_region(dbmp) : __memp_remove_region(dbmp))) != 0)
            break;
    if ((mp->mtx_resize) != MUTEX_INVALID && mutex_unlock(env, mp->mtx_resize) != 0)
        return DB_RUNRECOVERY;

    return ret;
}

int __memp_get_cache_max(DB_ENV *dbenv, uint32_t *max_gbytesp, uint32_t *max_bytesp)
{
    DB_MPOOL *dbmp;
    ENV *env;
    MPOOL *mp;
    roff_t reg_size, max_size;

    env = dbenv->env;

    ENV_NOT_CONFIGURED(env, env->env_mp_handle, "DB_ENV->get_mp_max_ncache", DB_INIT_MPOOL);

    if (MPOOL_ON(env)) {
        /* Cannot be set after open, no lock required to read. */
        dbmp = env->env_mp_handle;
        mp = dbmp->reginfo[0].primary;
        reg_size = dbmp->reginfo[0].rp->size;
        max_size = mp->max_nreg * reg_size;
        *max_gbytesp = (uint32_t)(max_size / GIGABYTE);
        *max_bytesp = (uint32_t)(max_size % GIGABYTE);
    } else {
        *max_gbytesp = dbenv->mp_max_gbytes;
        *max_bytesp = dbenv->mp_max_bytes;
    }

    return 0;
}

int __memp_set_cache_max(DB_ENV *dbenv, uint32_t max_gbytes, uint32_t max_bytes)
{
    ENV *env;

    env = dbenv->env;

    ENV_ILLEGAL_AFTER_OPEN(env, "DB_ENV->set_cache_max");
    dbenv->mp_max_gbytes = max_gbytes;
    dbenv->mp_max_bytes = max_bytes;

    return 0;
}
