#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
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
#include "dbinc/db_msgbuf.h"
#include "dbinc/lock.h"
#include "dbinc/log.h"
#include "dbinc/txn.h"

#define ISSET_MAP(M, N) ((M)[(N) / 32] & (1 << ((N) % 32)))

#define CLEAR_MAP(M, N)                                                                            \
    {                                                                                              \
        uint32_t __i;                                                                              \
        for (__i = 0; __i < (N); __i++)                                                            \
            (M)[__i] = 0;                                                                          \
    }

#define SET_MAP(M, B) ((M)[(B) / 32] |= (1 << ((B) % 32)))
#define CLR_MAP(M, B) ((M)[(B) / 32] &= ~((unsigned int)1 << ((B) % 32)))

#define OR_MAP(D, S, N)                                                                            \
    {                                                                                              \
        uint32_t __i;                                                                              \
        for (__i = 0; __i < (N); __i++)                                                            \
            D[__i] |= S[__i];                                                                      \
    }
#define BAD_KILLID 0xffffffff

typedef struct {
    int valid;
    int self_wait;
    int in_abort;
    uint32_t count;
    uint32_t id;
    roff_t last_lock;
    roff_t last_obj;
    uint32_t last_ndx;
    uint32_t last_locker_id;
    db_pgno_t pgno;
    uint32_t priority;
} locker_info;

static int __dd_abort(struct __env *, locker_info *, int *);
static int __dd_build __P((struct __env *, uint32_t, uint32_t **, uint32_t *, uint32_t *, locker_info **,
                           int *, int *));
static int __dd_find __P((struct __env *, uint32_t *, locker_info *, uint32_t, uint32_t, uint32_t ***));
static int __dd_isolder(uint32_t, uint32_t, uint32_t, uint32_t);
static int __dd_verify __P((locker_info *, uint32_t *, uint32_t *, uint32_t *, uint32_t, uint32_t,
                            uint32_t));

#ifndef NDEBUG
static void __dd_debug(struct __env *, locker_info *, uint32_t *, uint32_t, uint32_t);
#endif

/*
 *	struct __env->lock_detect pre/post processing.
 */
int __lock_detect_pp(DB_ENV *dbenv, uint32_t flags, uint32_t atype, int *rejectp)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_locking_on(env))
        return __env_not_config(env, "DB_ENV->lock_detect", DB_INIT_LOCK);

    /* Validate arguments. */
    ret = __db_fchk(env, "DB_ENV->lock_detect", flags, 0);
    if (ret != 0)
        return ret;
    switch (atype) {
    case DB_LOCK_DEFAULT:
    case DB_LOCK_EXPIRE:
    case DB_LOCK_MAXLOCKS:
    case DB_LOCK_MAXWRITE:
    case DB_LOCK_MINLOCKS:
    case DB_LOCK_MINWRITE:
    case DB_LOCK_OLDEST:
    case DB_LOCK_RANDOM:
    case DB_LOCK_YOUNGEST:
        break;
    default:
        __db_errx(env,
                  DB_STR("2048", "DB_ENV->lock_detect: unknown deadlock detection mode specified"));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__lock_detect(env, atype, rejectp)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->lock_detect.
 */
int __lock_detect(struct __env *env, uint32_t atype, int *rejectp)
{
    locker_info *idmap;
    uint32_t *bitmap, *copymap = NULL, **deadp, **deadlist = NULL, *tmpmap = NULL;
    uint32_t i, cid, keeper, killid, limit, nalloc, nlockers;
    uint32_t lock_max, txn_max;
    int pri_set, ret, status;

    /*
     * If this environment is a replication client, then we must use the
     * MINWRITE detection discipline.
     */
    if (IS_REP_CLIENT(env))
        atype = DB_LOCK_MINWRITE;

    DB_LOCKTAB *lt = env->env_lk_handle;
    if (rejectp != NULL)
        *rejectp = 0;

    /* Check if a detector run is necessary. */

    /* Make a pass only if auto-detect would run. */
    DB_LOCKREGION *region = lt->reginfo.primary;

    struct timespec now;
    timespecclear(&now);
    if (region->need_dd == 0 && (!timespecisset(&region->next_timeout) ||
                                 !__clock_expired(env, &now, &region->next_timeout))) {
        return 0;
    }
    if (region->need_dd == 0)
        atype = DB_LOCK_EXPIRE;

    /* Reset need_dd, so we know we've run the detector. */
    region->need_dd = 0;

    /* Build the waits-for bitmap. */
    ret = __dd_build(env, atype, &bitmap, &nlockers, &nalloc, &idmap, rejectp, &pri_set);
    lock_max = region->stat.st_cur_maxid;
    if (ret != 0 || atype == DB_LOCK_EXPIRE)
        return ret;

    /* If there are no lockers, there are no deadlocks. */
    if (nlockers == 0)
        return 0;

#ifndef NDEBUG
    if (fld_isset(env->env_dbenv->verbose, DB_VERB_WAITSFOR))
        __dd_debug(env, idmap, bitmap, nlockers, nalloc);
#endif

    /* Now duplicate the bitmaps so we can verify deadlock participants. */
    {
        size_t alloc_num = (size_t)nlockers;
        size_t alloc_size = sizeof(uint32_t) * nalloc;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        copymap = calloc(alloc_num, alloc_size);
        ret = 0;
        if (copymap == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0)
        goto err;
    memcpy(copymap, bitmap, nlockers * sizeof(uint32_t) * nalloc);

    {
        size_t alloc_num = sizeof(uint32_t);
        size_t alloc_size = nalloc;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        tmpmap = calloc(alloc_num, alloc_size);
        ret = 0;
        if (tmpmap == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0)
        goto err;

    /* Find a deadlock. */
    ret = __dd_find(env, bitmap, idmap, nlockers, nalloc, &deadlist);
    if (ret != 0)
        return ret;

    /*
     * We need the cur_maxid from the txn region as well.  This used to
     * take TXN_SYSTEM_LOCK just to read it.  That latch is
     * renv->mtx_regenv -- the log/txn latch -- and the detector runs on
     * EVERY blocking lock request, so the read cost 0.6-0.8 acquisitions
     * and 3-7% of all that latch's waits per TPROC-C commit at t >= 8
     * (RFC 0015 E1).
     *
     * A latch buys nothing here.  cur_maxid is an aligned uint32_t,
     * written only under TXN_SYSTEM_LOCK (txn.c __txn_recycle_id,
     * txn_region.c __txn_id_set), so a relaxed atomic load cannot tear;
     * and the value is only a tie-breaker for "oldest"/"youngest" victim
     * selection (__dd_isolder), which the original code already accepted
     * could be stale ("we simply unlock the lock region and then lock the
     * txn region ... We're willing to return the wrong answer for
     * 'oldest' or 'youngest' in those rare circumstances").  The window
     * is the same; only the latch is gone.  A volatile load rather than
     * __atomic_load_n because this file is also built by MSVC
     * (build_windows); it is the same single aligned 32-bit load.
     */
    if (env_txn_on(env))
        txn_max =
            *(volatile uint32_t *)&((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->cur_maxid;
    else
        txn_max = TXN_MAXIMUM;

    killid = BAD_KILLID;
    for (deadp = deadlist; *deadp != NULL; deadp++) {
        if (rejectp != NULL)
            ++*rejectp;
        killid = (uint32_t)(*deadp - bitmap) / nalloc;
        limit = killid;

        /*
         * There are cases in which our general algorithm will
         * fail.  Returning 1 from verify indicates that the
         * particular locker is not only involved in a deadlock,
         * but that killing him will allow others to make forward
         * progress.  Unfortunately, there are cases where we need
         * to abort someone, but killing them will not necessarily
         * ensure forward progress (imagine N readers all trying to
         * acquire a write lock).
         * killid is only set to lockers that pass the db_verify test.
         * keeper will hold the best candidate even if it does
         * not pass db_verify.  Once we fill in killid then we do
         * not need a keeper, but we keep updating it anyway.
         */

        keeper = idmap[killid].in_abort == 0 ? killid : BAD_KILLID;
        if (keeper == BAD_KILLID ||
            __dd_verify(idmap, *deadp, tmpmap, copymap, nlockers, nalloc, keeper) == 0)
            killid = BAD_KILLID;

        if (!pri_set && killid != BAD_KILLID &&
            (atype == DB_LOCK_DEFAULT || atype == DB_LOCK_RANDOM))
            goto dokill;

        /*
         * Start with the id that we know is deadlocked, then examine
         * all other set bits and see if any are a better candidate
         * for abortion and they are genuinely part of the deadlock.
         * The definition of "best":
         *	MAXLOCKS: maximum count
         *	MAXWRITE: maximum write count
         *	MINLOCKS: minimum count
         *	MINWRITE: minimum write count
         *	OLDEST: smallest id
         *	YOUNGEST: largest id
         */
        for (i = (limit + 1) % nlockers; i != limit; i = (i + 1) % nlockers) {
            if (!ISSET_MAP(*deadp, i) || idmap[i].in_abort)
                continue;

            /*
             * Determine if we have a verified candidate
             * in killid, if not then compare with the
             * non-verified candidate in keeper.
             */
            if (killid == BAD_KILLID) {
                if (keeper == BAD_KILLID)
                    goto use_next;
                else
                    cid = keeper;
            } else
                cid = killid;

            if (idmap[i].priority > idmap[cid].priority)
                continue;
            if (idmap[i].priority < idmap[cid].priority)
                goto use_next;

            /* Equal priorities, break ties using atype. */
            switch (atype) {
            case DB_LOCK_OLDEST:
                if (__dd_isolder(idmap[cid].id, idmap[i].id, lock_max, txn_max))
                    continue;
                break;
            case DB_LOCK_YOUNGEST:
                if (__dd_isolder(idmap[i].id, idmap[cid].id, lock_max, txn_max))
                    continue;
                break;
            case DB_LOCK_MAXLOCKS:
                if (idmap[i].count < idmap[cid].count)
                    continue;
                break;
            case DB_LOCK_MAXWRITE:
                if (idmap[i].count < idmap[cid].count)
                    continue;
                break;
            case DB_LOCK_MINLOCKS:
            case DB_LOCK_MINWRITE:
                if (idmap[i].count > idmap[cid].count)
                    continue;
                break;
            case DB_LOCK_DEFAULT:
            case DB_LOCK_RANDOM:
                continue;

            default:
                killid = BAD_KILLID;
                ret = EINVAL;
                goto dokill;
            }

use_next:
            keeper = i;
            if (__dd_verify(idmap, *deadp, tmpmap, copymap, nlockers, nalloc, i))
                killid = i;
        }

dokill:
        if (killid == BAD_KILLID) {
            if (keeper == BAD_KILLID)
                continue;
            else {
                /*
                 * Removing a single locker will not
                 * break the deadlock, signal to run
                 * detection again.
                 */
                region->need_dd = 1;
                killid = keeper;
            }
        }

        /* Kill the locker with lockid idmap[killid]. */
        ret = __dd_abort(env, &idmap[killid], &status);
        if (ret != 0)
            break;

        /*
         * It's possible that the lock was already aborted; this isn't
         * necessarily a problem, so do not treat it as an error. If
         * the txn was aborting and deadlocked trying to upgrade
         * a was_write lock, the detector should be run again or
         * the deadlock might persist.
         */
        if (status != 0) {
            if (status != DB_ALREADY_ABORTED)
                __db_errx(env, DB_STR_A("2049", "warning: unable to abort locker %lx", "%lx"),
                          (unsigned long)idmap[killid].id);
            else
                region->need_dd = 1;
        } else if (fld_isset(env->env_dbenv->verbose, DB_VERB_DEADLOCK))
            __db_msg(env, DB_STR_A("2050", "Aborting locker %lx", "%lx"), (unsigned long)idmap[killid].id);
    }
err:
    free(copymap);
    free(deadlist);
    free(tmpmap);
    free(bitmap);
    free(idmap);

    return ret;
}

/*
 * ========================================================================
 * Utilities
 */

#define DD_INVALID_ID ((uint32_t)-1)

/*
 *	Build the lock dependency bit maps.
 * Notes on synchronization:
 *	LOCK_SYSTEM_LOCK is used to hold objects locked when we have
 *		a single partition.
 *	LOCK_LOCKERS is held while we are walking the lockers list and
 *		to single thread the use of lockerp->dd_id.
 *	LOCK_DD protects the DD list of objects.
 */

static int __dd_build(struct __env *env, uint32_t atype, uint32_t **bmp, uint32_t *nlockers,
    uint32_t *allocp, locker_info **idmap, int *rejectp, int *pri_set)
{
    struct __db_lock *lp;
    DB_LOCKER *lip, *lockerp, *child;
    DB_LOCKOBJ *op, *lo, *np;
    locker_info *id_array;
    struct timespec now, min_timeout;
    uint32_t *bitmap, count, dd;
    uint32_t *entryp, gen, id, indx, ndx, nentries, stripe, *tmpmap;
    uint8_t *pptr;
    int is_first, ret;

    DB_LOCKTAB *lt = env->env_lk_handle;
    DB_LOCKREGION *region = lt->reginfo.primary;
    timespecclear(&now);
    timespecclear(&min_timeout);

    /*
     * While we always check for expired timeouts, if we are called with
     * DB_LOCK_EXPIRE, then we are only checking for timeouts (i.e., not
     * doing deadlock detection at all).  If we aren't doing real deadlock
     * detection, then we can skip a significant, amount of the processing.
     * In particular we do not build the conflict array and our caller
     * needs to expect this.
     */
    LOCK_SYSTEM_LOCK(lt, region);
    if (atype == DB_LOCK_EXPIRE) {
skip:
        LOCK_DD(env, region);
        op = SH_TAILQ_FIRST(&region->dd_objs, __db_lockobj);
        for (; op != NULL; op = np) {
            indx = op->indx;
            gen = op->generation;
            UNLOCK_DD(env, region);
            OBJECT_LOCK_NDX(lt, region, indx);
            if (op->generation != gen) {
                OBJECT_UNLOCK(lt, region, indx);
                goto skip;
            }
            SH_TAILQ_FOREACH(lp, &op->waiters, links, __db_lock)
            {
                lockerp = (DB_LOCKER *)R_ADDR(&lt->reginfo, lp->holder);
                if (lp->status == DB_LSTAT_WAITING) {
                    if (__clock_expired(env, &now, &lockerp->lk_expire)) {
                        lp->status = DB_LSTAT_EXPIRED;
                        if ((lp->mtx_lock) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_lock) != 0)
                            return DB_RUNRECOVERY;
                        if (rejectp != NULL)
                            ++*rejectp;
                        continue;
                    }
                    if (timespecisset(&lockerp->lk_expire) &&
                        (!timespecisset(&min_timeout) ||
                         timespec_cmp(&min_timeout, &lockerp->lk_expire) > 0))
                        min_timeout = lockerp->lk_expire;
                }
            }
            LOCK_DD(env, region);
            np = SH_TAILQ_NEXT(op, dd_links, __db_lockobj);
            OBJECT_UNLOCK(lt, region, indx);
        }
        UNLOCK_DD(env, region);
        LOCK_SYSTEM_UNLOCK(lt, region);
        goto done;
    }

    /*
     * Allocate after locking the region
     * to make sure the structures are large enough.
     */
    LOCK_LOCKERS(env, region);
    /*
     * The in-use locker count is the sum of the per-stripe counts (P12).
     * It is exact here and STAYS exact for the walk below, because
     * LOCK_LOCKERS holds every stripe across both -- which matters: `count'
     * sizes the bitmap and id_array that the walk then indexes, and the
     * DB_ASSERT(id < count) in that walk is what would catch a skew.
     */
    count = __lock_nlockers(region);
    if (count == 0) {
        UNLOCK_LOCKERS(env, region);
        LOCK_SYSTEM_UNLOCK(lt, region);
        *nlockers = 0;
        return 0;
    }

    if (fld_isset(env->env_dbenv->verbose, DB_VERB_DEADLOCK))
        __db_msg(env, DB_STR_A("2051", "%lu lockers", "%lu"), (unsigned long)count);

    nentries = (uint32_t)DB_ALIGN(count, 32) / 32;

    /* Allocate enough space for a count by count bitmap matrix. */
    {
        size_t alloc_num = (size_t)count;
        size_t alloc_size = sizeof(uint32_t) * nentries;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        bitmap = calloc(alloc_num, alloc_size);
        ret = 0;
        if (bitmap == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0) {
        UNLOCK_LOCKERS(env, region);
        LOCK_SYSTEM_UNLOCK(lt, region);
        return ret;
    }

    {
        size_t alloc_num = sizeof(uint32_t);
        size_t alloc_size = nentries;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        tmpmap = calloc(alloc_num, alloc_size);
        ret = 0;
        if (tmpmap == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0) {
        UNLOCK_LOCKERS(env, region);
        LOCK_SYSTEM_UNLOCK(lt, region);
        free(bitmap);
        return ret;
    }

    {
        size_t alloc_num = (size_t)count;
        size_t alloc_size = sizeof(locker_info);
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        id_array = calloc(alloc_num, alloc_size);
        ret = 0;
        if (id_array == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0) {
        UNLOCK_LOCKERS(env, region);
        LOCK_SYSTEM_UNLOCK(lt, region);
        free(bitmap);
        free(tmpmap);
        return ret;
    }

    /*
     * First we go through and assign each locker a deadlock detector id.
     */
    id = 0;
    *pri_set = 0;
    /* Per-stripe in-use lists (P12): walk every one.  All are held. */
    for (stripe = 0; stripe < LOCK_LOCKER_STRIPES; stripe++) {
        SH_TAILQ_FOREACH(lip, &region->locker_stripe[stripe].lockers, ulinks, __db_locker)
        {
            if (lip->master_locker != INVALID_ROFF) {
                lip->dd_id = DD_INVALID_ID;
                continue;
            }
            DB_ASSERT(env, id < count);
            lip->dd_id = id++;
            id_array[lip->dd_id].id = lip->id;
            id_array[lip->dd_id].priority = lip->priority;
            if (lip->dd_id > 0 && id_array[lip->dd_id - 1].priority != lip->priority)
                *pri_set = 1;

            switch (atype) {
            case DB_LOCK_MINLOCKS:
            case DB_LOCK_MAXLOCKS:
                id_array[lip->dd_id].count = lip->nlocks;
                break;
            case DB_LOCK_MINWRITE:
            case DB_LOCK_MAXWRITE:
                id_array[lip->dd_id].count = lip->nwrites;
                break;
            default:
                break;
            }
        }
    }

    /*
     * We only need consider objects that have waiters, so we use
     * the list of objects with waiters (dd_objs) instead of traversing
     * the entire hash table.  For each object, we traverse the waiters
     * list and add an entry in the waitsfor matrix for each waiter/holder
     * combination. We don't want to lock from the DD mutex to the
     * hash mutex, so we drop deadlock mutex  and get the hash mutex.  Then
     * check to see if the object has changed.  Once we have the object
     * locked then locks cannot be remove and lockers cannot go away.
     */
    if (0) {
        /* If an object has changed state, start over. */
again:
        memset(bitmap, 0, count * sizeof(uint32_t) * nentries);
    }
    LOCK_DD(env, region);
    op = SH_TAILQ_FIRST(&region->dd_objs, __db_lockobj);
    for (; op != NULL; op = np) {
        indx = op->indx;
        gen = op->generation;
        UNLOCK_DD(env, region);

        OBJECT_LOCK_NDX(lt, region, indx);
        if (gen != op->generation) {
            OBJECT_UNLOCK(lt, region, indx);
            goto again;
        }

        /*
         * First we go through and create a bit map that
         * represents all the holders of this object.
         */

        CLEAR_MAP(tmpmap, nentries);
        SH_TAILQ_FOREACH(lp, &op->holders, links, __db_lock)
        {
            lockerp = (DB_LOCKER *)R_ADDR(&lt->reginfo, lp->holder);

            if (lockerp->dd_id == DD_INVALID_ID) {
                /*
                 * If the locker was not here when we started,
                 * then it was not deadlocked at that time.
                 */
                if (lockerp->master_locker == INVALID_ROFF)
                    continue;
                dd = ((DB_LOCKER *)R_ADDR(&lt->reginfo, lockerp->master_locker))->dd_id;
                if (dd == DD_INVALID_ID)
                    continue;
                lockerp->dd_id = dd;
                switch (atype) {
                case DB_LOCK_MINLOCKS:
                case DB_LOCK_MAXLOCKS:
                    id_array[dd].count += lockerp->nlocks;
                    break;
                case DB_LOCK_MINWRITE:
                case DB_LOCK_MAXWRITE:
                    id_array[dd].count += lockerp->nwrites;
                    break;
                default:
                    break;
                }

            } else
                dd = lockerp->dd_id;
            id_array[dd].valid = 1;

            /*
             * If the holder has already been aborted, then
             * we should ignore it for now.
             */
            if (lp->status == DB_LSTAT_HELD)
                SET_MAP(tmpmap, dd);
        }

        /*
         * Next, for each waiter, we set its row in the matrix
         * equal to the map of holders we set up above.
         */
        for (is_first = 1, lp = SH_TAILQ_FIRST(&op->waiters, __db_lock); lp != NULL;
             is_first = 0, lp = SH_TAILQ_NEXT(lp, links, __db_lock)) {
            lockerp = (DB_LOCKER *)R_ADDR(&lt->reginfo, lp->holder);
            if (lp->status == DB_LSTAT_WAITING) {
                if (__clock_expired(env, &now, &lockerp->lk_expire)) {
                    lp->status = DB_LSTAT_EXPIRED;
                    if ((lp->mtx_lock) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_lock) != 0)
                        return DB_RUNRECOVERY;
                    if (rejectp != NULL)
                        ++*rejectp;
                    continue;
                }
                if (timespecisset(&lockerp->lk_expire) &&
                    (!timespecisset(&min_timeout) ||
                     timespec_cmp(&min_timeout, &lockerp->lk_expire) > 0))
                    min_timeout = lockerp->lk_expire;
            }

            if (lockerp->dd_id == DD_INVALID_ID) {
                dd = ((DB_LOCKER *)R_ADDR(&lt->reginfo, lockerp->master_locker))->dd_id;
                lockerp->dd_id = dd;
                switch (atype) {
                case DB_LOCK_MINLOCKS:
                case DB_LOCK_MAXLOCKS:
                    id_array[dd].count += lockerp->nlocks;
                    break;
                case DB_LOCK_MINWRITE:
                case DB_LOCK_MAXWRITE:
                    id_array[dd].count += lockerp->nwrites;
                    break;
                default:
                    break;
                }
            } else
                dd = lockerp->dd_id;
            id_array[dd].valid = 1;

            /*
             * If the transaction is pending abortion, then
             * ignore it on this iteration.
             */
            if (lp->status != DB_LSTAT_WAITING)
                continue;

            entryp = bitmap + (nentries * dd);
            OR_MAP(entryp, tmpmap, nentries);
            /*
             * If this is the first waiter on the queue,
             * then we remove the waitsfor relationship
             * with oneself.  However, if it's anywhere
             * else on the queue, then we have to keep
             * it and we have an automatic deadlock.
             */
            if (is_first) {
                if (ISSET_MAP(entryp, dd))
                    id_array[dd].self_wait = 1;
                CLR_MAP(entryp, dd);
            }
        }
        LOCK_DD(env, region);
        np = SH_TAILQ_NEXT(op, dd_links, __db_lockobj);
        OBJECT_UNLOCK(lt, region, indx);
    }
    UNLOCK_DD(env, region);

    /*
     * Now for each locker, record its last lock and set abort status.
     * We need to look at the heldby list carefully.  We have the LOCKERS
     * locked so they cannot go away.  The lock at the head of the
     * list can be removed by locking the object it points at.
     * Since lock memory is not freed if we get a lock we can look
     * at it safely but SH_LIST_FIRST is not atomic, so we check that
     * the list has not gone empty during that macro. We check abort
     * status after building the bit maps so that we will not detect
     * a blocked transaction without noting that it is already aborting.
     */
    for (id = 0; id < count; id++) {
        if (!id_array[id].valid)
            continue;
        if ((ret = __lock_getlocker_int(lt, id_array[id].id, 0, &lockerp)) != 0 || lockerp == NULL)
            continue;

        /*
         * If this is a master transaction, try to
         * find one of its children's locks first,
         * as they are probably more recent.
         */
        child = SH_LIST_FIRST(&lockerp->child_locker, __db_locker);
        if (child != NULL) {
            do {
c_retry:
                lp = SH_LIST_FIRST(&child->heldby, __db_lock);
                if (SH_LIST_EMPTY(&child->heldby) || lp == NULL)
                    goto c_next;

                if (f_isset(child->flags, DB_LOCKER_INABORT))
                    id_array[id].in_abort = 1;
                ndx = lp->indx;
                OBJECT_LOCK_NDX(lt, region, ndx);
                if (lp != SH_LIST_FIRST(&child->heldby, __db_lock) || ndx != lp->indx) {
                    OBJECT_UNLOCK(lt, region, ndx);
                    goto c_retry;
                }

                if (lp != NULL && lp->status == DB_LSTAT_WAITING) {
                    id_array[id].last_locker_id = child->id;
                    goto get_lock;
                } else {
                    OBJECT_UNLOCK(lt, region, ndx);
                }
c_next:
                child = SH_LIST_NEXT(child, child_link, __db_locker);
            } while (child != NULL);
        }

l_retry:
        lp = SH_LIST_FIRST(&lockerp->heldby, __db_lock);
        if (!SH_LIST_EMPTY(&lockerp->heldby) && lp != NULL) {
            ndx = lp->indx;
            OBJECT_LOCK_NDX(lt, region, ndx);
            if (lp != SH_LIST_FIRST(&lockerp->heldby, __db_lock) || lp->indx != ndx) {
                OBJECT_UNLOCK(lt, region, ndx);
                goto l_retry;
            }
            id_array[id].last_locker_id = lockerp->id;
get_lock:
            id_array[id].last_lock = R_OFFSET(&lt->reginfo, lp);
            id_array[id].last_obj = lp->obj;
            lo = SH_OFF_TO_PTR(lp, lp->obj, DB_LOCKOBJ);
            id_array[id].last_ndx = lo->indx;
            pptr = SH_DBT_PTR(&lo->lockobj);
            if (lo->lockobj.size >= sizeof(db_pgno_t))
                memcpy(&id_array[id].pgno, pptr, sizeof(db_pgno_t));
            else
                id_array[id].pgno = 0;
            OBJECT_UNLOCK(lt, region, ndx);
        }
        if (f_isset(lockerp->flags, DB_LOCKER_INABORT))
            id_array[id].in_abort = 1;
    }
    UNLOCK_LOCKERS(env, region);
    LOCK_SYSTEM_UNLOCK(lt, region);

    /*
     * Now we can release everything except the bitmap matrix that we
     * created.
     */
    *nlockers = id;
    *idmap = id_array;
    *bmp = bitmap;
    *allocp = nentries;
    free(tmpmap);
done:
    if (timespecisset(&region->next_timeout))
        region->next_timeout = min_timeout;
    return 0;
}

static int __dd_find(struct __env *env, uint32_t *bmp, locker_info *idmap, uint32_t nlockers,
    uint32_t nalloc, uint32_t ***deadp)
{
    uint32_t i, j, k, *mymap, *tmpmap, **retp;
    unsigned int ndead, ndeadalloc;
    int ret;

#undef INITIAL_DEAD_ALLOC
#define INITIAL_DEAD_ALLOC 8

    ndeadalloc = INITIAL_DEAD_ALLOC;
    ndead = 0;
    ret = __os_malloc(env, ndeadalloc * sizeof(uint32_t *), &retp);
    if (ret != 0)
        return ret;

    /*
     * For each locker, OR in the bits from the lockers on which that
     * locker is waiting.
     */
    for (mymap = bmp, i = 0; i < nlockers; i++, mymap += nalloc) {
        if (!idmap[i].valid)
            continue;
        for (j = 0; j < nlockers; j++) {
            if (!ISSET_MAP(mymap, j))
                continue;

            /* Find the map for this bit. */
            tmpmap = bmp + (nalloc * j);
            OR_MAP(mymap, tmpmap, nalloc);
            if (!ISSET_MAP(mymap, i))
                continue;

            /* Make sure we leave room for NULL. */
            if (ndead + 2 >= ndeadalloc) {
                ndeadalloc <<= 1;
                /*
                 * If the alloc fails, then simply return the
                 * deadlocks that we already have.
                 */
                if (__os_realloc(env, ndeadalloc * sizeof(uint32_t *), &retp) != 0) {
                    retp[ndead] = NULL;
                    *deadp = retp;
                    return 0;
                }
            }
            retp[ndead++] = mymap;

            /* Mark all participants in this deadlock invalid. */
            for (k = 0; k < nlockers; k++)
                if (ISSET_MAP(mymap, k))
                    idmap[k].valid = 0;
            break;
        }
    }
    retp[ndead] = NULL;
    *deadp = retp;
    return 0;
}

static int __dd_abort(struct __env *env, locker_info *info, int *statusp)
{
    struct __db_lock *lockp;
    DB_LOCKER *lockerp;

    *statusp = 0;

    DB_LOCKTAB *lt = env->env_lk_handle;
    DB_LOCKREGION *region = lt->reginfo.primary;
    int ret = 0;

    /* We must lock so this locker cannot go away while we abort it. */
    LOCK_SYSTEM_LOCK(lt, region);
    LOCK_LOCKERS(env, region);

    /*
     * Get the locker.  If it's gone or was aborted while we were
     * detecting, return that.
     */
    ret = __lock_getlocker_int(lt, info->last_locker_id, 0, &lockerp);
    if (ret != 0)
        goto err;
    if (lockerp == NULL || f_isset(lockerp->flags, DB_LOCKER_INABORT)) {
        *statusp = DB_ALREADY_ABORTED;
        goto err;
    }

    /*
     * Find the locker's last lock.  It is possible for this lock to have
     * been freed, either though a timeout or another detector run.
     * First lock the lock object so it is stable.
     */

    OBJECT_LOCK_NDX(lt, region, info->last_ndx);
    if ((lockp = SH_LIST_FIRST(&lockerp->heldby, __db_lock)) == NULL) {
        *statusp = DB_ALREADY_ABORTED;
        goto done;
    }
    if (R_OFFSET(&lt->reginfo, lockp) != info->last_lock ||
        lockp->holder != R_OFFSET(&lt->reginfo, lockerp) || f_isset(lockerp->flags, DB_LOCKER_INABORT) ||
        lockp->obj != info->last_obj || lockp->status != DB_LSTAT_WAITING) {
        *statusp = DB_ALREADY_ABORTED;
        goto done;
    }

    DB_LOCKOBJ *sh_obj = SH_OFF_TO_PTR(lockp, lockp->obj, DB_LOCKOBJ);

    STAT_INC_VERB(env, lock, deadlock, region->stat.st_ndeadlocks, lockerp->id, &sh_obj->lockobj);
    /* Abort lock, take it off list, and wake up this lock. */
    lockp->status = DB_LSTAT_ABORTED;
    SH_TAILQ_REMOVE(&sh_obj->waiters, lockp, links, __db_lock);

    /*
     * Either the waiters list is now empty, in which case we remove
     * it from dd_objs, or it is not empty, in which case we need to
     * do promotion.
     */
    if (SH_TAILQ_FIRST(&sh_obj->waiters, __db_lock) == NULL) {
        LOCK_DD(env, region);
        SH_TAILQ_REMOVE(&region->dd_objs, sh_obj, dd_links, __db_lockobj);
        UNLOCK_DD(env, region);
    } else
        ret = __lock_promote(lt, sh_obj, NULL, 0);
    if ((lockp->mtx_lock) != MUTEX_INVALID && mutex_unlock(env, lockp->mtx_lock) != 0)
        return DB_RUNRECOVERY;

done:
    OBJECT_UNLOCK(lt, region, info->last_ndx);
err:
    UNLOCK_LOCKERS(env, region);
    LOCK_SYSTEM_UNLOCK(lt, region);
    return ret;
}

#ifndef NDEBUG
static void __dd_debug(struct __env *env, locker_info *idmap, uint32_t *bitmap, uint32_t nlockers,
    uint32_t nalloc)
{
    struct db_msgbuf mb;
    uint32_t i, j, *mymap;

    db_msgbuf_init(&mb);

    __db_msg(env, "Waitsfor array\nWaiter:\tWaiting on:");
    for (mymap = bitmap, i = 0; i < nlockers; i++, mymap += nalloc) {
        if (!idmap[i].valid)
            continue;

        __db_msgadd(env, &mb, /* Waiter. */
                    "%lx/%lu:\t", (unsigned long)idmap[i].id, (unsigned long)idmap[i].pgno);
        for (j = 0; j < nlockers; j++)
            if (ISSET_MAP(mymap, j))
                __db_msgadd(env, &mb, " %lx", (unsigned long)idmap[j].id);
        __db_msgadd(env, &mb, " %lu", (unsigned long)idmap[i].last_lock);
        db_msgbuf_flush(env, &mb);
    }
}
#endif

/*
 * Given a bitmap that contains a deadlock, verify that the bit
 * specified in the which parameter indicates a transaction that
 * is actually deadlocked.  Return 1 if really deadlocked, 0 otherwise.
 * deadmap  --  the array that identified the deadlock.
 * tmpmap   --  a copy of the initial bitmaps from the dd_build phase.
 * origmap  --  a temporary bit map into which we can OR things.
 * nlockers --  the number of actual lockers under consideration.
 * nalloc   --  the number of words allocated for the bitmap.
 * which    --  the locker in question.
 */
static int __dd_verify(locker_info *idmap, uint32_t *deadmap, uint32_t *tmpmap, uint32_t *origmap,
    uint32_t nlockers, uint32_t nalloc, uint32_t which)
{
    uint32_t *tmap;
    uint32_t j;

    memset(tmpmap, 0, sizeof(uint32_t) * nalloc);

    /*
     * In order for "which" to be actively involved in
     * the deadlock, removing him from the evaluation
     * must remove the deadlock.  So, we OR together everyone
     * except which; if all the participants still have their
     * bits set, then the deadlock persists and which does
     * not participate.  If the deadlock does not persist
     * then "which" does participate.
     */
    int count = 0;
    for (j = 0; j < nlockers; j++) {
        if (!ISSET_MAP(deadmap, j) || j == which)
            continue;

        /* Find the map for this bit. */
        tmap = origmap + (nalloc * j);

        /*
         * We special case the first waiter who is also a holder, so
         * we don't automatically call that a deadlock.  However, if
         * it really is a deadlock, we need the bit set now so that
         * we treat the first waiter like other waiters.
         */
        if (idmap[j].self_wait)
            SET_MAP(tmap, j);
        OR_MAP(tmpmap, tmap, nalloc);
        count++;
    }

    if (count == 1)
        return 1;

    /*
     * Now check the resulting map and see whether
     * all participants still have their bit set.
     */
    for (j = 0; j < nlockers; j++) {
        if (!ISSET_MAP(deadmap, j) || j == which)
            continue;
        if (!ISSET_MAP(tmpmap, j))
            return 1;
    }
    return 0;
}

/*
 * Figure out the relative age of two lockers.  We make all lockers
 * older than all transactions, because that's how it's worked
 * historically (because lockers are lower ids).
 */
static int __dd_isolder(uint32_t a, uint32_t b, uint32_t lock_max, uint32_t txn_max)
{

    /* Check for comparing lock-id and txnid. */
    if (a <= DB_LOCK_MAXID && b > DB_LOCK_MAXID)
        return 1;
    if (b <= DB_LOCK_MAXID && a > DB_LOCK_MAXID)
        return 0;

    /* In the same space; figure out which one. */
    uint32_t max = txn_max;
    if (a <= DB_LOCK_MAXID)
        max = lock_max;

    /*
     * We can't get a 100% correct ordering, because we don't know
     * where the current interval started and if there were older
     * lockers outside the interval.  We do the best we can.
     */

    /*
     * Check for a wrapped case with ids above max.
     */
    if (a > max && b < max)
        return 1;
    if (b > max && a < max)
        return 0;

    return a < b;
}
