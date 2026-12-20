#include <errno.h>
#include <stdint.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include <stddef.h>

/*
 *	Allocate a mutex from the mutex region.
 */
int __mutex_alloc(struct __env *env, int alloc_id, uint32_t flags, db_mutex_t *indxp)
{
    /* The caller may depend on us to initialize. */
    *indxp = MUTEX_INVALID;

    /*
     * If this is not an application lock, and we've turned off locking,
     * or the struct __env handle isn't thread-safe, and this is a thread lock
     * or the environment isn't multi-process by definition, there's no
     * need to mutex at all.
     */
    if (alloc_id != MTX_APPLICATION && alloc_id != MTX_MUTEX_TEST &&
        (f_isset((env->env_dbenv)->flags, DB_ENV_NOLOCKING) ||
         (!env_isset_flags(env, ENV_THREAD) &&
          (flags_isset(flags, DB_MUTEX_PROCESS_ONLY) || env_isset_flags(env, ENV_PRIVATE)))))
        return 0;

    /* Private environments never share mutexes. */
    if (env_isset_flags(env, ENV_PRIVATE))
        flags_set(&flags, DB_MUTEX_PROCESS_ONLY);

    /*
     * If we have a region in which to allocate the mutexes, lock it and
     * do the allocation.
     */
    if (!env_mutex_on(env)) {
        __db_errx(env, DB_STR("2033", "Mutex allocated before mutex region."));
        return (__env_panic(env, EINVAL));
    }
    return (__mutex_alloc_int(env, 1, alloc_id, flags, indxp));
}

/*
 *	Internal routine to allocate a mutex.
 */
int __mutex_alloc_int(struct __env *env, int locksys, int alloc_id, uint32_t flags, db_mutex_t *indxp)
{
    DB_MUTEX *mutexp;
    db_mutex_t i;
    size_t len;
    uint32_t cnt;

    DB_ENV *dbenv = env->env_dbenv;
    DB_MUTEXMGR *mtxmgr = env->env_mutex_handle;
    DB_MUTEXREGION *mtxregion = mtxmgr->reginfo.primary;
    int ret = 0;

    /*
     * If we're not initializing the mutex region, then lock the region to
     * allocate new mutexes.  Drop the lock before initializing the mutex,
     * mutex initialization may require a system call.
     */
    if (locksys && mutex_region_lock(env) != 0)
        return DB_RUNRECOVERY;

    if (mtxregion->mutex_next == MUTEX_INVALID) {
        if (mtxregion->stat.st_mutex_max != 0 &&
            mtxregion->stat.st_mutex_cnt >= mtxregion->stat.st_mutex_max) {
nomem:
            __db_errx(env,
                      DB_STR("2034", "unable to allocate memory for mutex; resize mutex region"));
            if (locksys && mutex_region_unlock(env) != 0)
                return DB_RUNRECOVERY;
            return ret == 0 ? ENOMEM : ret;
        }
        cnt = mtxregion->stat.st_mutex_cnt / 2;
        if (cnt < 8)
            cnt = 8;
        if (mtxregion->stat.st_mutex_max != 0 &&
            mtxregion->stat.st_mutex_cnt + cnt > mtxregion->stat.st_mutex_max)
            cnt = mtxregion->stat.st_mutex_max - mtxregion->stat.st_mutex_cnt;
        if (env_isset_flags(env, ENV_PRIVATE)) {
            f_set(&(&mtxmgr->reginfo)->flags, REGION_TRACKED);
            while (__env_alloc(&mtxmgr->reginfo,
                               (cnt * mtxregion->mutex_size) + mtxregion->stat.st_mutex_align,
                               &i) != 0)
                if ((cnt >> 1) == 0)
                    break;
            f_clear(&(&mtxmgr->reginfo)->flags, REGION_TRACKED);
            i = (db_mutex_t)ALIGNP_INC(i, mtxregion->stat.st_mutex_align);
        } else {
            len = cnt * mtxregion->mutex_size;
            if ((ret = __env_alloc_extend(&mtxmgr->reginfo,
                                          R_ADDR(&mtxmgr->reginfo, mtxregion->mutex_off_alloc),
                                          &len)) != 0)
                goto nomem;
            cnt = (uint32_t)(len / mtxregion->mutex_size);
            i = mtxregion->stat.st_mutex_cnt + 1;
        }
        if (cnt == 0)
            goto nomem;
        mutexp = mutex_get(env, i);
        mtxregion->stat.st_mutex_free = cnt;
        mtxregion->mutex_next = i;
        mtxregion->stat.st_mutex_cnt += cnt;
        while (--cnt > 0) {
            mutex_reset_flags(mutexp, memory_order_seq_cst);
            if (env_isset_flags(env, ENV_PRIVATE))
                mutexp->mutex_next_link = (uintptr_t)(mutexp + 1);
            else
                mutexp->mutex_next_link = ++i;
            mutexp++;
        }
        mutex_reset_flags(mutexp, memory_order_seq_cst);
        mutexp->mutex_next_link = MUTEX_INVALID;
    }

    *indxp = mtxregion->mutex_next;
    mutexp = mutex_get(env, *indxp);
    DB_ASSERT(env, ((uintptr_t)mutexp & (dbenv->mutex_align - 1)) == 0);
    mtxregion->mutex_next = mutexp->mutex_next_link;

    --mtxregion->stat.st_mutex_free;
    ++mtxregion->stat.st_mutex_inuse;
    if (mtxregion->stat.st_mutex_inuse > mtxregion->stat.st_mutex_inuse_max)
        mtxregion->stat.st_mutex_inuse_max = mtxregion->stat.st_mutex_inuse;

    /* Initialize the mutex. */
    memset(mutexp, 0, offsetof(DB_MUTEX, flags));
        mutex_reset_flags(mutexp, memory_order_relaxed);
    mutex_set_flags(mutexp, DB_MUTEX_ALLOCATED |
                      flags_isset(flags, DB_MUTEX_LOGICAL_LOCK | DB_MUTEX_PROCESS_ONLY | DB_MUTEX_SHARED));

    /*
     * If the mutex is associated with a single process, set the process
     * ID.  If the application ever calls DbEnv::failchk, we'll need the
     * process ID to know if the mutex is still in use.
     */
    if (flags_isset(flags, DB_MUTEX_PROCESS_ONLY))
        dbenv->thread_id(dbenv, &mutexp->pid, NULL);

#ifdef HAVE_STATISTICS
    mutexp->alloc_id = alloc_id;
#else
    (void)alloc_id;
#endif

    if ((ret = __mutex_init(env, *indxp, flags)) != 0)
        (void)__mutex_free_int(env, 0, indxp);
    if (locksys && mutex_region_unlock(env) != 0)
        return DB_RUNRECOVERY;

    return ret;
}

/*
 *	Free a mutex.
 */
int __mutex_free(struct __env *env, db_mutex_t *indxp)
{
    /*
     * There is no explicit ordering in how the regions are cleaned up
     * up and/or discarded when an environment is destroyed (either a
     * private environment is closed or a public environment is removed).
     * The way we deal with mutexes is to clean up all remaining mutexes
     * when we close the mutex environment (because we have to be able to
     * do that anyway, after a crash), which means we don't have to deal
     * with region cleanup ordering on normal environment destruction.
     * All that said, what it really means is we can get here without a
     * mpool region.  It's OK, the mutex has been, or will be, destroyed.
     *
     * If the mutex has never been configured, we're done.
     */
    if (!env_mutex_on(env) || *indxp == MUTEX_INVALID)
        return 0;

    /*
     * F6: the slot may ALREADY have been reclaimed by __mutex_failchk.
     *
     * __mutex_failchk walks the mutex region by slot index and frees every
     * DB_MUTEX_PROCESS_ONLY mutex whose owning process has died
     * (mut_failchk.c:69).  It cannot clear the owner's db_mutex_t, because
     * it does not know who points at the slot -- so a structure that still
     * holds the id is left with a stale, non-INVALID reference.  Freeing it
     * again trips the DB_MUTEX_ALLOCATED assert in __mutex_free_int, and in
     * a production build (DB_ASSERT compiled out) silently corrupts the
     * mutex free list by linking the slot in twice.
     *
     * The reachable path: in a DB_PRIVATE environment every mutex is forced
     * PROCESS_ONLY (see the flags_set() above), so failchk reclaims a
     * TXN_DETAIL's mvcc_mtx, and __txn_env_refresh's snapshot sweep
     * (txn_region.c:517, same shape at :597) then frees it a second time on
     * env close.  Reproduced as: a child opens the env with DB_FAILCHK and
     * set_isalive, creates a locker and dies; the parent runs failchk and
     * closes the environment.
     *
     * Treating an already-free slot as "nothing to do" is the same contract
     * this function already applies to MUTEX_INVALID above.  The ALLOCATED
     * flag is the authoritative record of whether the slot is live, and it
     * is read under the mutex region latch by __mutex_free_int in the ordinary
     * case; here the race is with failchk, which holds that same latch
     * across its whole walk, so a slot that reads free has already been
     * fully returned to the free list rather than being mid-free.
     */
    if (!mutex_isset_flags(mutex_get(env, *indxp), DB_MUTEX_ALLOCATED)) {
        *indxp = MUTEX_INVALID;
        return 0;
    }

    return (__mutex_free_int(env, 1, indxp));
}

/*
 *	Internal routine to free a mutex.
 */
int __mutex_free_int(struct __env *env, int locksys, db_mutex_t *indxp)
{

    db_mutex_t mutex = *indxp;
    *indxp = MUTEX_INVALID;

    DB_MUTEXMGR *mtxmgr = env->env_mutex_handle;
    DB_MUTEXREGION *mtxregion = mtxmgr->reginfo.primary;
    DB_MUTEX *mutexp = mutex_get(env, mutex);

    DB_ASSERT(env, mutex_isset_flags(mutexp, DB_MUTEX_ALLOCATED));
    mutex_clear_flags(mutexp, DB_MUTEX_ALLOCATED);

    int ret = __mutex_destroy(env, mutex);

    if (locksys && mutex_region_lock(env) != 0)
        return DB_RUNRECOVERY;

    /* Link the mutex on the head of the free list. */
    mutexp->mutex_next_link = mtxregion->mutex_next;
    mtxregion->mutex_next = mutex;
    ++mtxregion->stat.st_mutex_free;
    --mtxregion->stat.st_mutex_inuse;

    if (locksys && mutex_region_unlock(env) != 0)
        return DB_RUNRECOVERY;

    return ret;
}

/*
 *	Reinitialize a mutex, if we are not sure of its state.
 */
int __mutex_refresh(struct __env *env, db_mutex_t mutex)
{
    int ret;

    DB_MUTEX *mutexp = mutex_get(env, mutex);
    uint32_t flags = mutex_get_flags(mutexp);
    if ((ret = __mutex_destroy(env, mutex)) == 0) {
        memset(mutexp, 0, offsetof(DB_MUTEX, flags));
        mutex_reset_flags(mutexp, memory_order_relaxed);
        mutex_set_flags(mutexp, DB_MUTEX_ALLOCATED | flags_isset(flags, DB_MUTEX_LOGICAL_LOCK | DB_MUTEX_PROCESS_ONLY |
                                                    DB_MUTEX_SHARED));
        flags_clear(&flags, DB_MUTEX_LOCKED);
        ret = __mutex_init(env, mutex, flags);
    }
    return ret;
}
