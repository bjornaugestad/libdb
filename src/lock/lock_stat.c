#include <stdio.h>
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
#include "dbinc/db_stat_print.h"
#include "dbinc/db_page.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/lock.h"
#include "dbinc/log.h"
#include "dbinc/db_am.h"

#ifdef HAVE_STATISTICS
static int __lock_dump_locker(ENV *, DB_MSGBUF *, DB_LOCKTAB *, DB_LOCKER *);
static int __lock_dump_object(DB_LOCKTAB *, DB_MSGBUF *, DB_LOCKOBJ *, int);
static int __lock_print_all(ENV *, uint32_t);
static int __lock_print_stats(ENV *, uint32_t);
static void __lock_print_header(ENV *);
static int __lock_stat(ENV *, struct db_lock_stat **, uint32_t);

/*
 *	ENV->lock_stat pre/post processing.
 */
int __lock_stat_pp(DB_ENV *dbenv, struct db_lock_stat **statp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_locking_on(env))
        return __env_not_config(env, "DB_ENV->lock_stat", DB_INIT_LOCK);

    if ((ret = __db_fchk(env, "DB_ENV->lock_stat", flags, DB_STAT_CLEAR)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__lock_stat(env, statp, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	ENV->lock_stat.
 */
static int __lock_stat(ENV *env, struct db_lock_stat **statp, uint32_t flags)
{
    struct db_lock_stat *stats, tmp;
    struct db_lock_hstat htmp;
    struct db_lock_pstat ptmp;
    int ret;
    uint32_t i;
    uintmax_t tmp_wait, tmp_nowait;

    *statp = NULL;
    DB_LOCKTAB *lt = env->env_lk_handle;

    ret = __os_umalloc(env, sizeof(*stats), &stats);
    if (ret != 0)
        return ret;

    /* Copy out the global statistics. */
    LOCK_REGION_LOCK(env);

    DB_LOCKREGION *region = lt->reginfo.primary;
    memcpy(stats, &region->stat, sizeof(*stats));
    stats->st_locktimeout = region->lk_timeout;
    stats->st_txntimeout = region->tx_timeout;
    stats->st_id = region->lock_id;
    stats->st_cur_maxid = region->cur_maxid;
    stats->st_nlockers = __lock_nlockers(region);
    stats->st_nmodes = region->nmodes;

    for (i = 0; i < region->object_t_size; i++) {
        stats->st_nrequests += lt->obj_stat[i].st_nrequests;
        stats->st_nreleases += lt->obj_stat[i].st_nreleases;
        stats->st_nupgrade += lt->obj_stat[i].st_nupgrade;
        stats->st_ndowngrade += lt->obj_stat[i].st_ndowngrade;
        stats->st_lock_wait += lt->obj_stat[i].st_lock_wait;
        stats->st_lock_nowait += lt->obj_stat[i].st_lock_nowait;
        stats->st_nlocktimeouts += lt->obj_stat[i].st_nlocktimeouts;
        stats->st_ntxntimeouts += lt->obj_stat[i].st_ntxntimeouts;
        if (stats->st_maxhlocks < lt->obj_stat[i].st_maxnlocks)
            stats->st_maxhlocks = lt->obj_stat[i].st_maxnlocks;
        if (stats->st_maxhobjects < lt->obj_stat[i].st_maxnobjects)
            stats->st_maxhobjects = lt->obj_stat[i].st_maxnobjects;
        if (stats->st_hash_len < lt->obj_stat[i].st_hash_len)
            stats->st_hash_len = lt->obj_stat[i].st_hash_len;
        if (flags_isset(flags, DB_STAT_CLEAR)) {
            htmp = lt->obj_stat[i];
            memset(&lt->obj_stat[i], 0, sizeof(lt->obj_stat[i]));
            lt->obj_stat[i].st_nlocks = htmp.st_nlocks;
            lt->obj_stat[i].st_maxnlocks = htmp.st_nlocks;
            lt->obj_stat[i].st_nobjects = htmp.st_nobjects;
            lt->obj_stat[i].st_maxnobjects = htmp.st_nobjects;
        }
    }

    for (i = 0; i < region->part_t_size; i++) {
        stats->st_nlocks += lt->part_array[i].part_stat.st_nlocks;
        stats->st_maxnlocks += lt->part_array[i].part_stat.st_maxnlocks;
        stats->st_nobjects += lt->part_array[i].part_stat.st_nobjects;
        stats->st_maxnobjects += lt->part_array[i].part_stat.st_maxnobjects;
        stats->st_locksteals += lt->part_array[i].part_stat.st_locksteals;
        if (stats->st_maxlsteals < lt->part_array[i].part_stat.st_locksteals)
            stats->st_maxlsteals = lt->part_array[i].part_stat.st_locksteals;
        stats->st_objectsteals += lt->part_array[i].part_stat.st_objectsteals;
        if (stats->st_maxosteals < lt->part_array[i].part_stat.st_objectsteals)
            stats->st_maxosteals = lt->part_array[i].part_stat.st_objectsteals;
        __mutex_set_wait_info(env, lt->part_array[i].mtx_part, &tmp_wait, &tmp_nowait);
        stats->st_part_nowait += tmp_nowait;
        stats->st_part_wait += tmp_wait;
        if (tmp_wait > stats->st_part_max_wait) {
            stats->st_part_max_nowait = tmp_nowait;
            stats->st_part_max_wait = tmp_wait;
        }

        if (flags_isset(flags, DB_STAT_CLEAR)) {
            ptmp = lt->part_array[i].part_stat;
            memset(&lt->part_array[i].part_stat, 0, sizeof(lt->part_array[i].part_stat));
            lt->part_array[i].part_stat.st_nlocks = ptmp.st_nlocks;
            lt->part_array[i].part_stat.st_maxnlocks = ptmp.st_nlocks;
            lt->part_array[i].part_stat.st_nobjects = ptmp.st_nobjects;
            lt->part_array[i].part_stat.st_maxnobjects = ptmp.st_nobjects;
        }
    }

    __mutex_set_wait_info(env, region->mtx_region, &stats->st_region_wait,
                          &stats->st_region_nowait);
    __mutex_set_wait_info(env, region->mtx_dd, &stats->st_objs_wait, &stats->st_objs_nowait);
    /*
     * RFC 0015 S7: st_lockers_* is the SUM over all LOCK_LOCKER_STRIPES
     * stripe latches.  After P12 it read stripe 0 alone, which is one
     * stripe of 64 plus the __lock_id counter, so it understated locker
     * contention by up to 64x and every P12 measurement inherited that.
     */
    stats->st_lockers_wait = stats->st_lockers_nowait = 0;
    for (i = 0; i < LOCK_LOCKER_STRIPES; i++) {
        __mutex_set_wait_info(env, region->mtx_locker_stripe[i], &tmp_wait, &tmp_nowait);
        stats->st_lockers_wait += tmp_wait;
        stats->st_lockers_nowait += tmp_nowait;
    }
    /*
     * st_maxnlockers is the sum of the per-stripe watermarks (P12 made the
     * counter per-stripe).  Computed here rather than tracked in
     * region->stat: the create path must not touch region-wide state, which
     * is the whole point of the sharding.
     */
    stats->st_maxnlockers = __lock_maxnlockers(region);
    stats->st_regsize = lt->reginfo.rp->size;
    if (flags_isset(flags, DB_STAT_CLEAR)) {
        tmp = region->stat;
        memset(&region->stat, 0, sizeof(region->stat));
        if (!flags_isset(flags, DB_STAT_SUBSYSTEM)) {
            __mutex_clear(env, region->mtx_region);
            __mutex_clear(env, region->mtx_dd);
            for (i = 0; i < LOCK_LOCKER_STRIPES; i++)
                __mutex_clear(env, region->mtx_locker_stripe[i]);
            for (i = 0; i < region->part_t_size; i++)
                __mutex_clear(env, lt->part_array[i].mtx_part);
        }

        region->stat.st_maxlocks = tmp.st_maxlocks;
        region->stat.st_maxlockers = tmp.st_maxlockers;
        region->stat.st_maxobjects = tmp.st_maxobjects;
        region->stat.st_nlocks = region->stat.st_maxnlocks = tmp.st_nlocks;
        /*
         * DB_STAT_CLEAR resets each stripe's locker watermark to its
         * CURRENT in-use count, which is what the single region-wide
         * counter did (st_maxnlockers = nlockers): clearing a watermark
         * means "forget the peak, keep the level".  Done per stripe
         * because that is where both numbers now live.
         */
        for (i = 0; i < LOCK_LOCKER_STRIPES; i++)
            region->locker_stripe[i].maxnlockers = region->locker_stripe[i].nlockers;
        region->stat.st_nobjects = region->stat.st_maxnobjects = tmp.st_nobjects;
        region->stat.st_partitions = tmp.st_partitions;
        region->stat.st_tablesize = tmp.st_tablesize;
    }

    LOCK_REGION_UNLOCK(env);

    *statp = stats;
    return 0;
}

/*
 *	ENV->lock_stat_print pre/post processing.
 */
int __lock_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_locking_on(env))
        return __env_not_config(env, "DB_ENV->lock_stat_print", DB_INIT_LOCK);

#define DB_STAT_LOCK_FLAGS                                                                         \
    (DB_STAT_ALL | DB_STAT_ALLOC | DB_STAT_CLEAR | DB_STAT_LOCK_CONF | DB_STAT_LOCK_LOCKERS |      \
     DB_STAT_LOCK_OBJECTS | DB_STAT_LOCK_PARAMS)
    if ((ret = __db_fchk(env, "DB_ENV->lock_stat_print", flags,
                         DB_STAT_CLEAR | DB_STAT_LOCK_FLAGS)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__lock_stat_print(env, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	ENV->lock_stat_print method.
 */
int __lock_stat_print(ENV *env, uint32_t flags)
{
    int ret;

    uint32_t orig_flags = flags;
    flags_clear(&flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM);
    if (flags == 0 || flags_isset(flags, DB_STAT_ALL)) {
        ret = __lock_print_stats(env, orig_flags);
        if (flags == 0 || ret != 0)
            return ret;
    }

    if (flags_isset(flags, DB_STAT_ALL | DB_STAT_LOCK_CONF | DB_STAT_LOCK_LOCKERS | DB_STAT_LOCK_OBJECTS |
                 DB_STAT_LOCK_PARAMS) &&
        (ret = __lock_print_all(env, orig_flags)) != 0)
        return ret;

    return 0;
}

/*
 *	Display default lock region statistics.
 */
static int __lock_print_stats(ENV *env, uint32_t flags)
{
    struct db_lock_stat *sp;
    int ret;
    char tagbuf[80];

#ifdef LOCK_DIAGNOSTIC
    DB_LOCKTAB *lt;
    DB_LOCKREGION *region;
    uint32_t i;
    uint32_t wait, nowait;

    lt = env->env_lk_handle;
    region = lt->reginfo.primary;

    for (i = 0; i < region->object_t_size; i++) {
        if (lt->obj_stat[i].st_hash_len == 0)
            continue;
        __db_dl(env, "Hash bucket", (unsigned long)i);
        __db_dl(env, "Partition", (unsigned long)LOCK_PART(region, i));
        __mutex_set_wait_info(env, lt->part_array[LOCK_PART(region, i)].mtx_part, &wait, &nowait);
        __db_dl_pct(env, "The number of partition mutex requests that required waiting",
                    (unsigned long)wait, DB_PCT(wait, wait + nowait), NULL);
        __db_dl(env, "Maximum hash bucket length", (unsigned long)lt->obj_stat[i].st_hash_len);
        __db_dl(env, "Total number of locks requested", (unsigned long)lt->obj_stat[i].st_nrequests);
        __db_dl(env, "Total number of locks released", (unsigned long)lt->obj_stat[i].st_nreleases);
        __db_dl(env, "Total number of locks upgraded", (unsigned long)lt->obj_stat[i].st_nupgrade);
        __db_dl(env, "Total number of locks downgraded", (unsigned long)lt->obj_stat[i].st_ndowngrade);
        __db_dl(env, "Lock requests not available due to conflicts, for which we waited",
                (unsigned long)lt->obj_stat[i].st_lock_wait);
        __db_dl(env, "Lock requests not available due to conflicts, for which we did not wait",
                (unsigned long)lt->obj_stat[i].st_lock_nowait);
        __db_dl(env, "Number of locks that have timed out",
                (unsigned long)lt->obj_stat[i].st_nlocktimeouts);
        __db_dl(env, "Number of transactions that have timed out",
                (unsigned long)lt->obj_stat[i].st_ntxntimeouts);
    }
#endif
    ret = __lock_stat(env, &sp, flags);
    if (ret != 0)
        return ret;

    if (flags_isset(flags, DB_STAT_ALL))
        __db_msg(env, "Default locking region information:");
    __db_dl(env, "Last allocated locker ID", (unsigned long)sp->st_id);
    __db_msg(env, "%#lx\tCurrent maximum unused locker ID", (unsigned long)sp->st_cur_maxid);
    __db_dl(env, "Number of lock modes", (unsigned long)sp->st_nmodes);
    __db_dl(env, "Initial number of locks allocated", (unsigned long)sp->st_initlocks);
    __db_dl(env, "Initial number of lockers allocated", (unsigned long)sp->st_initlockers);
    __db_dl(env, "Initial number of lock objects allocated", (unsigned long)sp->st_initobjects);
    __db_dl(env, "Maximum number of locks possible", (unsigned long)sp->st_maxlocks);
    __db_dl(env, "Maximum number of lockers possible", (unsigned long)sp->st_maxlockers);
    __db_dl(env, "Maximum number of lock objects possible", (unsigned long)sp->st_maxobjects);
    __db_dl(env, "Current number of locks allocated", (unsigned long)sp->st_locks);
    __db_dl(env, "Current number of lockers allocated", (unsigned long)sp->st_lockers);
    __db_dl(env, "Current number of lock objects allocated", (unsigned long)sp->st_objects);
    __db_dl(env, "Number of lock object partitions", (unsigned long)sp->st_partitions);
    __db_dl(env, "Size of object hash table", (unsigned long)sp->st_tablesize);
    __db_dl(env, "Number of current locks", (unsigned long)sp->st_nlocks);
    __db_dl(env, "Maximum number of locks at any one time", (unsigned long)sp->st_maxnlocks);
    __db_dl(env, "Maximum number of locks in any one bucket", (unsigned long)sp->st_maxhlocks);
    __db_dl(env, "Maximum number of locks stolen by for an empty partition",
            (unsigned long)sp->st_locksteals);
    __db_dl(env, "Maximum number of locks stolen for any one partition", (unsigned long)sp->st_maxlsteals);
    __db_dl(env, "Number of current lockers", (unsigned long)sp->st_nlockers);
    __db_dl(env, "Maximum number of lockers at any one time", (unsigned long)sp->st_maxnlockers);
    __db_dl(env, "Number of current lock objects", (unsigned long)sp->st_nobjects);
    __db_dl(env, "Maximum number of lock objects at any one time", (unsigned long)sp->st_maxnobjects);
    __db_dl(env, "Maximum number of lock objects in any one bucket", (unsigned long)sp->st_maxhobjects);
    __db_dl(env, "Maximum number of objects stolen by for an empty partition",
            (unsigned long)sp->st_objectsteals);
    __db_dl(env, "Maximum number of objects stolen for any one partition",
            (unsigned long)sp->st_maxosteals);
    __db_dl(env, "Total number of locks requested", (unsigned long)sp->st_nrequests);
    __db_dl(env, "Total number of locks released", (unsigned long)sp->st_nreleases);
    __db_dl(env, "Total number of locks upgraded", (unsigned long)sp->st_nupgrade);
    __db_dl(env, "Total number of locks downgraded", (unsigned long)sp->st_ndowngrade);
    __db_dl(env, "Lock requests not available due to conflicts, for which we waited",
            (unsigned long)sp->st_lock_wait);
    __db_dl(env, "Lock requests not available due to conflicts, for which we did not wait",
            (unsigned long)sp->st_lock_nowait);
    __db_dl(env, "Number of deadlocks", (unsigned long)sp->st_ndeadlocks);
    __db_dl(env, "Lock timeout value", (unsigned long)sp->st_locktimeout);
    __db_dl(env, "Number of locks that have timed out", (unsigned long)sp->st_nlocktimeouts);
    __db_dl(env, "Transaction timeout value", (unsigned long)sp->st_txntimeout);
    __db_dl(env, "Number of transactions that have timed out", (unsigned long)sp->st_ntxntimeouts);

    __db_dlbytes(env, "Region size", (unsigned long)0, (unsigned long)0, (unsigned long)sp->st_regsize);
    __db_dl_pct(env, "The number of partition locks that required waiting",
                (unsigned long)sp->st_part_wait,
                DB_PCT(sp->st_part_wait, sp->st_part_wait + sp->st_part_nowait), NULL);
    __db_dl_pct(env, "The maximum number of times any partition lock was waited for",
                (unsigned long)sp->st_part_max_wait,
                DB_PCT(sp->st_part_max_wait, sp->st_part_max_wait + sp->st_part_max_nowait), NULL);
    __db_dl_pct(env, "The number of object queue operations that required waiting",
                (unsigned long)sp->st_objs_wait,
                DB_PCT(sp->st_objs_wait, sp->st_objs_wait + sp->st_objs_nowait), NULL);
    __db_dl_pct(env, "The number of locker allocations that required waiting",
                (unsigned long)sp->st_lockers_wait,
                DB_PCT(sp->st_lockers_wait, sp->st_lockers_wait + sp->st_lockers_nowait),
                "summed over all locker stripes");
    __db_dl_pct(env, "The number of region locks that required waiting", (unsigned long)sp->st_region_wait,
                DB_PCT(sp->st_region_wait, sp->st_region_wait + sp->st_region_nowait),
                __env_regenv_tag(env,
                                 ((DB_LOCKREGION *)env->env_lk_handle->reginfo.primary)->mtx_region,
                                 tagbuf, sizeof(tagbuf)));
    __db_dl(env, "Maximum hash bucket length", (unsigned long)sp->st_hash_len);

    /*
     * Deployment health: utilization of the statically-sized lock-region
     * resources, plus the SSI committed-reader marker population that
     * issues #137/#138 were about.  These are the numbers to alarm on --
     * the failure mode they predict is a hard ENOMEM on a later legitimate
     * operation, and every other line above tells you about it only in
     * hindsight.  All four are DERIVED here from counters already
     * maintained; no hot path does extra work and no struct grew.
     * See the "Deployment health" section of the Programmer's Reference.
     */
    __db_msg(env, "%s", "Deployment health (alarm on these):");
    __db_util_pct(env, "Locker slots in use", (unsigned long)sp->st_nlockers, (unsigned long)sp->st_maxlockers);
    __db_util_pct(env, "Lock object slots in use", (unsigned long)sp->st_nobjects,
                  (unsigned long)sp->st_maxobjects);
    __db_util_pct(env, "Lock slots in use", (unsigned long)sp->st_nlocks, (unsigned long)sp->st_maxlocks);
    /*
     * Live SIREAD markers held by COMMITTED SSI readers: the leading
     * indicator for #137.  Read straight from the region rather than from a
     * new struct db_lock_stat field, because growing that struct would change
     * __env_struct_sig() and stop existing deployments attaching to their
     * own regions.  region->nsireaders is a _Atomic int read exactly as the
     * lock-get hot path reads it (relaxed, no region lock), and it is a
     * deliberately approximate GC hint -- treat it as a trend, not an exact
     * population.  Its bound is not a configured maximum but the sweep
     * trigger (st_objects / SI_CLEANUP_TRIGGER_DIV), so report it against
     * that ceiling: near or over 100% means the sweep is not keeping up,
     * which is the actual #137 signature.  Programmatic equivalents for
     * this signal are st_nlockers (committed readers retain their locker
     * until their last marker is reclaimed) and struct db_txn_stat.st_nsnapshot
     * (the details those markers pin).
     */
    __db_util_pct(
        env, "SSI committed-reader SIREAD markers live",
        (unsigned long)atomic_read_relaxed(
            &((DB_LOCKREGION *)((DB_LOCKTAB *)env->env_lk_handle)->reginfo.primary)->nsireaders),
        (unsigned long)(sp->st_objects / SI_CLEANUP_TRIGGER_DIV));

    free(sp);

    return 0;
}

/*
 *	Display debugging lock region statistics.
 */
static int __lock_print_all(ENV *env, uint32_t flags)
{
    DB_LOCKER *lip;
    DB_LOCKOBJ *op;
    DB_LOG *dblp;
    DB_MSGBUF mb;
    LOG *lg;
    int fl_locked, i, j;
    uint32_t k;

    DB_LOCKTAB *lt = env->env_lk_handle;
    DB_LOCKREGION *lrp = lt->reginfo.primary;
    db_msgbuf_init(&mb);

    LOCK_REGION_LOCK(env);
    __db_print_reginfo(env, &lt->reginfo, "Lock", flags);

    if (flags_isset(flags, DB_STAT_ALL | DB_STAT_LOCK_PARAMS)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Lock region parameters:");
        __mutex_print_debug_single(env, "Lock region region mutex", lrp->mtx_region, flags);
        stat_print_ulong(env, "locker table size", (unsigned long)lrp->locker_t_size);
        stat_print_ulong(env, "object table size", (unsigned long)lrp->object_t_size);
        stat_print_ulong(env, "obj_off", (unsigned long)lrp->obj_off);
        stat_print_ulong(env, "locker_off", (unsigned long)lrp->locker_off);
        stat_print_ulong(env, "need_dd", (unsigned long)lrp->need_dd);
        if (timespecisset(&lrp->next_timeout)) {
            time_t t = (time_t)lrp->next_timeout.tv_sec;
            char tbuf[64];
            if (strftime(tbuf, sizeof(tbuf), "%m-%d-%H:%M:%S", localtime(&t)) != 0)
                __db_msg(env, "next_timeout: %s.%09lu", tbuf, (unsigned long)lrp->next_timeout.tv_nsec);
            else
                __db_msg(env, "next_timeout: %lu.%09lu", (unsigned long)lrp->next_timeout.tv_sec,
                         (unsigned long)lrp->next_timeout.tv_nsec);
        }
    }

    if (flags_isset(flags, DB_STAT_ALL | DB_STAT_LOCK_CONF)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Lock conflict matrix:");
        for (i = 0; i < lrp->stat.st_nmodes; i++) {
            for (j = 0; j < lrp->stat.st_nmodes; j++)
                __db_msgadd(env, &mb, "%lu\t", (unsigned long)lt->conflicts[i * lrp->stat.st_nmodes + j]);
            db_msgbuf_flush(env, &mb);
        }
    }
    LOCK_REGION_UNLOCK(env);

    if (flags_isset(flags, DB_STAT_ALL | DB_STAT_LOCK_LOCKERS)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Locks grouped by lockers:");
        __lock_print_header(env);
        LOCK_LOCKERS(env, lrp);
        for (k = 0; k < lrp->locker_t_size; k++)
            SH_TAILQ_FOREACH(lip, &lt->locker_tab[k], links, __db_locker)
        (void)__lock_dump_locker(env, &mb, lt, lip);
        UNLOCK_LOCKERS(env, lrp);
    }

    if (flags_isset(flags, DB_STAT_ALL | DB_STAT_LOCK_OBJECTS)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Locks grouped by object:");
        __lock_print_header(env);
        /*
         * L1: mtx_filelist is taken HERE, outside the object walk.
         *
         * Resolving a page lock's file name needs mtx_filelist (rank
         * 20, DB_LO_RANK_HANDLE).  Doing that inside the walk took it
         * under an OBJECT_LOCK (rank 30, DB_LO_RANK_LOCK_PART) -- the
         * reverse of the declared order -- so the A3 checker reported
         * BDB2084 and panicked the environment, from `db_stat -l'.
         * Taking it first also means the whole dump sees ONE consistent
         * view of the file-name list rather than re-locking per lock.
         *
         * lg_handle is NULL when logging is not configured; there are no
         * names to resolve then, and fl_locked stays 0 so nothing tries.
         */
        fl_locked = 0;
        if ((dblp = env->env_lg_handle) != NULL) {
            lg = dblp->reginfo.primary;
            if ((lg->mtx_filelist) != MUTEX_INVALID && mutex_lock(env, lg->mtx_filelist, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            fl_locked = 1;
        }
        for (k = 0; k < lrp->object_t_size; k++) {
            OBJECT_LOCK_NDX(lt, lrp, k);
            SH_TAILQ_FOREACH(op, &lt->obj_tab[k], links, __db_lockobj)
            {
                (void)__lock_dump_object(lt, &mb, op, fl_locked);
                __db_msg(env, "%s", "");
            }
            OBJECT_UNLOCK(lt, lrp, k);
        }
        if (fl_locked)
            do { if ((lg->mtx_filelist) != MUTEX_INVALID && mutex_unlock(env, lg->mtx_filelist) != 0) return DB_RUNRECOVERY; } while (0);
    }

    return 0;
}

static int __lock_dump_locker(ENV *env, DB_MSGBUF *mbp, DB_LOCKTAB *lt, DB_LOCKER *lip)
{
    DB_LOCKREGION *lrp;
    struct __db_lock *lp;
    char buf[DB_THREADID_STRLEN];
    uint32_t ndx;

    lrp = lt->reginfo.primary;

    __db_msgadd(env, mbp, "%8lx dd=%2ld locks held %-4d write locks %-4d pid/thread %s",
                (unsigned long)lip->id, (long)lip->dd_id, lip->nlocks, lip->nwrites,
                env->env_dbenv->thread_id_string(env->env_dbenv, lip->pid, lip->tid, buf));
    __db_msgadd(env, mbp, " flags %-4x priority %-10u", lip->flags, lip->priority);

    if (timespecisset(&lip->tx_expire)) {
        time_t t = (time_t)lip->tx_expire.tv_sec;
        char tbuf[64];
        if (strftime(tbuf, sizeof(tbuf), "%m-%d-%H:%M:%S", localtime(&t)) != 0)
            __db_msgadd(env, mbp, "expires %s.%09lu", tbuf, (unsigned long)lip->tx_expire.tv_nsec);
        else
            __db_msgadd(env, mbp, "expires %lu.%09lu", (unsigned long)lip->tx_expire.tv_sec,
                        (unsigned long)lip->tx_expire.tv_nsec);
    }
    if (f_isset(lip->flags, DB_LOCKER_TIMEOUT))
        __db_msgadd(env, mbp, " lk timeout %lu", (unsigned long)lip->lk_timeout);
    if (timespecisset(&lip->lk_expire)) {
        time_t t = (time_t)lip->lk_expire.tv_sec;
        char tbuf[64];
        if (strftime(tbuf, sizeof(tbuf), "%m-%d-%H:%M:%S", localtime(&t)) != 0)
            __db_msgadd(env, mbp, " lk expires %s.%09lu", tbuf, (unsigned long)lip->lk_expire.tv_nsec);
        else
            __db_msgadd(env, mbp, " lk expires %lu.%09lu", (unsigned long)lip->lk_expire.tv_sec,
                        (unsigned long)lip->lk_expire.tv_nsec);
    }
    db_msgbuf_flush(env, mbp);

    /*
     * We need some care here since the list may change while we
     * look.
     */
retry:
    SH_LIST_FOREACH(lp, &lip->heldby, locker_links, __db_lock)
    {
        if (!SH_LIST_EMPTY(&lip->heldby) && lp != NULL) {
            ndx = lp->indx;
            OBJECT_LOCK_NDX(lt, lrp, ndx);
            if (lp->indx == ndx)
                __lock_printlock(lt, mbp, lp, 1);
            else {
                OBJECT_UNLOCK(lt, lrp, ndx);
                goto retry;
            }
            OBJECT_UNLOCK(lt, lrp, ndx);
        }
    }
    return 0;
}

static int __lock_dump_object(
    DB_LOCKTAB *lt,
    DB_MSGBUF *mbp,
    DB_LOCKOBJ *op,
    int fl_locked) /* Caller already holds mtx_filelist. */
{
    struct __db_lock *lp;

    SH_TAILQ_FOREACH(lp, &op->holders, links, __db_lock)
    __lock_printlock_fl(lt, mbp, lp, 1, fl_locked);
    SH_TAILQ_FOREACH(lp, &op->waiters, links, __db_lock)
    __lock_printlock_fl(lt, mbp, lp, 1, fl_locked);
    /*
     * SSI SIREAD markers live on their own list, not on holders: a mode
     * enumeration that walks only holders/waiters reports the object as
     * having no locks while markers still pin it (and pin their lockers).
     */
    SH_TAILQ_FOREACH(lp, &op->sireaders, links, __db_lock)
    __lock_printlock_fl(lt, mbp, lp, 1, fl_locked);
    return 0;
}

static void __lock_print_header(ENV *env)
{
    __db_msg(env, "%-8s %-10s%-4s %-7s %s", "Locker", "Mode", "Count", "Status",
             "----------------- Object ---------------");
}

/*
 *	Print one lock.  Resolves the file name itself, taking mtx_filelist.
 */
void __lock_printlock(DB_LOCKTAB *lt, DB_MSGBUF *mbp, struct __db_lock *lp, int ispgno)
{
    __lock_printlock_fl(lt, mbp, lp, ispgno, 0);
}

/*
 *	__lock_printlock, but the caller may already hold mtx_filelist.
 *
 *	L1: resolving a page lock's file name takes mtx_filelist (rank 20,
 *	DB_LO_RANK_HANDLE).  The object dump does it while holding an
 *	OBJECT_LOCK (rank 30, DB_LO_RANK_LOCK_PART), which is the reverse of the
 *	declared order and made the A3 checker report BDB2084 and panic the
 *	environment -- reachable from `db_stat -l', a public utility.
 *
 *	The declared direction is the one the engine already relies on:
 *	dbreg.c:283 -> log_put.c:174 takes mtx_filelist and THEN the system
 *	lock.  So the dump was inverted, not the ranking.  The dump now takes
 *	mtx_filelist once, before the object walk, and passes fl_locked=1 so it
 *	is not taken again underneath.
 */
void __lock_printlock_fl(DB_LOCKTAB *lt, DB_MSGBUF *mbp, struct __db_lock *lp, int ispgno,
    int fl_locked)
{
    DB_LOCKOBJ *lockobj;
    DB_MSGBUF mb;
    ENV *env;
    db_pgno_t pgno;
    uint32_t *fidp, type;
    uint8_t *ptr;
    char *fname, *dname, *p, namebuf[26];
    const char *mode, *status;

    env = lt->env;

    if (mbp == NULL) {
        db_msgbuf_init(&mb);
        mbp = &mb;
    }

    switch (lp->mode) {
    case DB_LOCK_IREAD:
        mode = "IREAD";
        break;
    case DB_LOCK_IWR:
        mode = "IWR";
        break;
    case DB_LOCK_IWRITE:
        mode = "IWRITE";
        break;
    case DB_LOCK_NG:
        mode = "NG";
        break;
    case DB_LOCK_READ:
        mode = "READ";
        break;
    case DB_LOCK_READ_UNCOMMITTED:
        mode = "READ_UNCOMMITTED";
        break;
    case DB_LOCK_WRITE:
        mode = "WRITE";
        break;
    case DB_LOCK_WWRITE:
        mode = "WAS_WRITE";
        break;
    case DB_LOCK_WAIT:
        mode = "WAIT";
        break;
    case DB_LOCK_SIREAD:
        mode = "SIREAD";
        break;
    default:
        mode = "UNKNOWN";
        break;
    }
    switch (lp->status) {
    case DB_LSTAT_ABORTED:
        status = "ABORT";
        break;
    case DB_LSTAT_EXPIRED:
        status = "EXPIRED";
        break;
    case DB_LSTAT_FREE:
        status = "FREE";
        break;
    case DB_LSTAT_HELD:
        status = "HELD";
        break;
    case DB_LSTAT_PENDING:
        status = "PENDING";
        break;
    case DB_LSTAT_WAITING:
        status = "WAIT";
        break;
    default:
        status = "UNKNOWN";
        break;
    }
    __db_msgadd(env, mbp, "%8lx %-10s %4lu %-7s ",
                (unsigned long)((DB_LOCKER *)R_ADDR(&lt->reginfo, lp->holder))->id, mode,
                (unsigned long)lp->refcount, status);

    lockobj = SH_OFF_TO_PTR(lp, lp->obj, DB_LOCKOBJ);
    ptr = SH_DBT_PTR(&lockobj->lockobj);
    if (ispgno && lockobj->lockobj.size == sizeof(struct __db_ilock)) {
        /* Assume this is a DBT lock. */
        memcpy(&pgno, ptr, sizeof(db_pgno_t));
        fidp = (uint32_t *)(ptr + sizeof(db_pgno_t));
        type = *(uint32_t *)(ptr + sizeof(db_pgno_t) + DB_FILE_ID_LEN);
        (void)__dbreg_get_name_locked(lt->env, (uint8_t *)fidp, &fname, &dname, fl_locked);
        if (fname == NULL && dname == NULL)
            __db_msgadd(env, mbp, "(%lx %lx %lx %lx %lx) ", (unsigned long)fidp[0], (unsigned long)fidp[1],
                        (unsigned long)fidp[2], (unsigned long)fidp[3], (unsigned long)fidp[4]);
        else {
            if (fname != NULL && dname != NULL) {
                (void)snprintf(namebuf, sizeof(namebuf), "%14s:%-10s", fname, dname);
                p = namebuf;
            } else if (fname != NULL)
                p = fname;
            else
                p = dname;
            __db_msgadd(env, mbp, "%-25s ", p);
        }
        __db_msgadd(env, mbp, "%-7s %7lu",
                    type == DB_PAGE_LOCK       ? "page"
                    : type == DB_RECORD_LOCK   ? "record"
                    : type == DB_DATABASE_LOCK ? "database"
                                               : "handle",
                    (unsigned long)pgno);
    } else {
        __db_msgadd(env, mbp, "0x%lx ", (unsigned long)R_OFFSET(&lt->reginfo, lockobj));
        __db_prbytes(env, mbp, ptr, lockobj->lockobj.size);
    }
    db_msgbuf_flush(env, mbp);
}

#else /* !HAVE_STATISTICS */

int __lock_stat_pp(dbenv, statp, flags)
DB_ENV *dbenv;
struct db_lock_stat **statp;
uint32_t flags;
{

    return (__db_stat_not_built(dbenv->env));
}

int __lock_stat_print_pp(dbenv, flags)
DB_ENV *dbenv;
uint32_t flags;
{

    return (__db_stat_not_built(dbenv->env));
}
#endif
