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

#include <stdbool.h>

#include "db_int.h"
#include "dbinc/db_stat_print.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"

#ifdef HAVE_STATISTICS
static int __rep_print_all(ENV *, uint32_t);
static int __rep_print_stats(ENV *, uint32_t);
static int __rep_stat(ENV *, struct db_rep_stat **, uint32_t);
static int __rep_stat_summary_print(ENV *);
static const char *__rep_syncstate_to_string(repsync_t);

/*
 * Print the individual statistic for items that appear both in the full and
 * the summary replication statistics output.
 */
#define PRINT_LOGQUEUED(sp)                                                                        \
    do {                                                                                           \
        __db_dl(env, "Number of log records currently queued", (unsigned long)(sp)->st_log_queued);       \
    } while (0)

#define PRINT_MAXPERMLSN(sp)                                                                       \
    do {                                                                                           \
        __db_msg(env, "%lu/%lu\t%s", (unsigned long)(sp)->st_max_perm_lsn.file,                           \
                 (unsigned long)(sp)->st_max_perm_lsn.offset,                                             \
                 (sp)->st_max_perm_lsn.file == 0 ? "No maximum permanent LSN"                      \
                                                 : "Maximum permanent LSN");                       \
    } while (0)

#define PRINT_MSGSRECOVER(sp)                                                                      \
    do {                                                                                           \
        __db_dl(env, "Number of messages ignored due to pending recovery",                         \
                (unsigned long)(sp)->st_msgs_recover);                                                    \
    } while (0)

#define PRINT_MSGSSENDFAILURES(sp)                                                                 \
    do {                                                                                           \
        __db_dl(env, "Number of failed message sends", (unsigned long)(sp)->st_msgs_send_failures);       \
    } while (0)

#define PRINT_STARTUPCOMPLETE(sp)                                                                  \
    do {                                                                                           \
        if ((sp)->st_startup_complete == 0)                                                        \
            __db_msg(env, "Startup incomplete");                                                   \
        else                                                                                       \
            __db_msg(env, "Startup complete");                                                     \
    } while (0)

#define PRINT_STATUS(sp, is_client)                                                                \
    do {                                                                                           \
        is_client = 0;                                                                             \
        switch ((sp)->st_status) {                                                                 \
        case DB_REP_MASTER:                                                                        \
            __db_msg(env, "Environment configured as a replication master");                       \
            break;                                                                                 \
        case DB_REP_CLIENT:                                                                        \
            __db_msg(env, "Environment configured as a replication client");                       \
            is_client = 1;                                                                         \
            break;                                                                                 \
        default:                                                                                   \
            __db_msg(env, "Environment not configured for replication");                           \
            break;                                                                                 \
        }                                                                                          \
    } while (0)

/*
 *	ENV->rep_stat pre/post processing.
 */
int __rep_stat_pp(DB_ENV *dbenv, struct db_rep_stat **statp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_rep_on(env))
        return __env_not_config(env, "DB_ENV->rep_stat", DB_INIT_REP);

    if ((ret = __db_fchk(env, "DB_ENV->rep_stat", flags, DB_STAT_CLEAR)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __rep_stat(env, statp, flags);
    env_leave(env, ip);

    return ret;
}

/* Read or read-and-reset one counter, not a global point-in-time snapshot. */
static inline uintmax_t rep_counter_read(_Atomic uintmax_t *p,
    bool clear, uintmax_t reset)
{
    if (clear)
        return atomic_exchange_explicit(p, reset, memory_order_relaxed);
    return atomic_load_explicit(p, memory_order_relaxed);
}

static inline uint32_t rep_counter32_read(_Atomic uint32_t *p, bool clear)
{
    if (clear)
        return atomic_exchange_explicit(p, 0, memory_order_relaxed);
    return atomic_load_explicit(p, memory_order_relaxed);
}

static void rep_statistics_snapshot(struct rep_statistics *s,
    struct db_rep_stat *stats, bool clear)
{

    /* The destination is private, non-atomic storage. */
    memset(stats, 0, sizeof(*stats));

    /* These fields are live state, not resettable counters. */
    stats->st_startup_complete = atomic_load_explicit(
        &s->st_startup_complete, memory_order_acquire);
    uintmax_t queued = atomic_load_explicit(&s->st_log_queued, memory_order_relaxed);
    stats->st_log_queued = queued;

    stats->st_dupmasters = rep_counter32_read(
        &s->st_dupmasters, clear);
    stats->st_bulk_fills = rep_counter_read(
        &s->st_bulk_fills, clear, 0);
    stats->st_bulk_overflows = rep_counter_read(
        &s->st_bulk_overflows, clear, 0);
    stats->st_bulk_records = rep_counter_read(
        &s->st_bulk_records, clear, 0);
    stats->st_bulk_transfers = rep_counter_read(
        &s->st_bulk_transfers, clear, 0);
    stats->st_client_rerequests = rep_counter_read(
        &s->st_client_rerequests, clear, 0);
    stats->st_client_svc_req = rep_counter_read(
        &s->st_client_svc_req, clear, 0);
    stats->st_client_svc_miss = rep_counter_read(
        &s->st_client_svc_miss, clear, 0);
    stats->st_lease_chk = rep_counter_read(
        &s->st_lease_chk, clear, 0);
    stats->st_lease_chk_misses = rep_counter_read(
        &s->st_lease_chk_misses, clear, 0);
    stats->st_lease_chk_refresh = rep_counter_read(
        &s->st_lease_chk_refresh, clear, 0);
    stats->st_lease_sends = rep_counter_read(
        &s->st_lease_sends, clear, 0);
    stats->st_log_duplicated = rep_counter_read(
        &s->st_log_duplicated, clear, 0);
    stats->st_log_queued_max = rep_counter_read(
        &s->st_log_queued_max, clear, queued);
    stats->st_log_queued_total = rep_counter_read(
        &s->st_log_queued_total, clear, queued);
    stats->st_log_records = rep_counter_read(
        &s->st_log_records, clear, 0);
    stats->st_log_requested = rep_counter_read(
        &s->st_log_requested, clear, 0);
    stats->st_master_changes = rep_counter_read(
        &s->st_master_changes, clear, 0);
    stats->st_msgs_badgen = rep_counter_read(
        &s->st_msgs_badgen, clear, 0);
    stats->st_msgs_processed = rep_counter_read(
        &s->st_msgs_processed, clear, 0);
    stats->st_msgs_recover = rep_counter_read(
        &s->st_msgs_recover, clear, 0);
    stats->st_msgs_send_failures = rep_counter_read(
        &s->st_msgs_send_failures, clear, 0);
    stats->st_msgs_sent = rep_counter_read(
        &s->st_msgs_sent, clear, 0);
    stats->st_newsites = rep_counter_read(
        &s->st_newsites, clear, 0);
    stats->st_nthrottles = rep_counter_read(
        &s->st_nthrottles, clear, 0);
    stats->st_outdated = rep_counter_read(
        &s->st_outdated, clear, 0);
    stats->st_pg_duplicated = rep_counter_read(
        &s->st_pg_duplicated, clear, 0);
    stats->st_pg_records = rep_counter_read(
        &s->st_pg_records, clear, 0);
    stats->st_pg_requested = rep_counter_read(
        &s->st_pg_requested, clear, 0);
    stats->st_txns_applied = rep_counter_read(
        &s->st_txns_applied, clear, 0);
    stats->st_startsync_delayed = rep_counter_read(
        &s->st_startsync_delayed, clear, 0);
    stats->st_elections = rep_counter_read(
        &s->st_elections, clear, 0);
    stats->st_elections_won = rep_counter_read(
        &s->st_elections_won, clear, 0);
    stats->st_election_sec = rep_counter32_read(
        &s->st_election_sec, clear);
    stats->st_election_usec = rep_counter32_read(
        &s->st_election_usec, clear);
#ifdef CONFIG_TEST
    stats->st_filefail_cleanups = rep_counter32_read(
        &s->st_filefail_cleanups, clear);
#endif
}

/*
 *	ENV->rep_stat.
 */
static int __rep_stat(ENV *env, struct db_rep_stat **statp, uint32_t flags)
{
    struct db_rep_stat *stats;
    int dolock, ret;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    *statp = NULL;

    /* Allocate a stat struct to return to the user. */
    ret = __os_umalloc(env, sizeof(struct db_rep_stat), &stats);
    if (ret != 0)
        return ret;

    /* Read the atomic counters without blocking message processing. */
    rep_statistics_snapshot(&rep->stat, stats, flags_isset(flags, DB_STAT_CLEAR) != 0);

    /* Protect non-atomic region fields with the writer's mutex. */
    if (rep->mtx_region != MUTEX_INVALID &&
        mutex_lock(env, rep->mtx_region, __FILE__, __LINE__) != 0) {
        free(stats);
        return DB_RUNRECOVERY;
    }
    dolock = IS_REP_RECOVERING(rep) ? 0 : 1;

    /* Copy out election stats. */
    if (fld_isset(rep->elect_flags, REP_E_PHASE1))
        stats->st_election_status = 1;
    else if (fld_isset(rep->elect_flags, REP_E_PHASE2))
        stats->st_election_status = 2;

    stats->st_election_nsites = rep->sites;
    stats->st_election_cur_winner = rep->winner;
    stats->st_election_priority = rep->w_priority;
    stats->st_election_gen = rep->w_gen;
    stats->st_election_datagen = rep->w_datagen;
    stats->st_election_lsn = rep->w_lsn;
    stats->st_election_votes = rep->votes;
    stats->st_election_nvotes = rep->nvotes;
    stats->st_election_tiebreaker = rep->w_tiebreaker;

    /* Copy out other info that's protected by the rep mutex. */
    stats->st_env_id = rep->eid;
    stats->st_env_priority = rep->priority;
    stats->st_nsites = rep->nsites;
    stats->st_master = rep->rep_master_id;
    stats->st_gen = rep->rep_gen;
    stats->st_egen = rep->egen;

    if (f_isset(rep->flags, REP_F_MASTER))
        stats->st_status = DB_REP_MASTER;
    else if (f_isset(rep->flags, REP_F_CLIENT))
        stats->st_status = DB_REP_CLIENT;
    else
        stats->st_status = 0;

    /* The clientdb mutex must never be acquired under the region mutex. */
    if (rep->mtx_region != MUTEX_INVALID &&
        mutex_unlock(env, rep->mtx_region) != 0) {
        free(stats);
        return DB_RUNRECOVERY;
    }

    /*
     * Log-related replication info is stored in the log system and
     * protected by the log region lock.
     */
    if (dolock)
        do { if ((rep->mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->mtx_clientdb, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
    if (stats->st_status == DB_REP_CLIENT) {
        stats->st_next_lsn = lp->ready_lsn;
        stats->st_waiting_lsn = lp->waiting_lsn;
        stats->st_next_pg = rep->ready_pg;
        stats->st_waiting_pg = rep->waiting_pg;
        stats->st_max_lease_sec = (uint32_t)lp->max_lease_ts.tv_sec;
        stats->st_max_lease_usec = (uint32_t)(lp->max_lease_ts.tv_nsec / NS_PER_US);
    } else {
        if (stats->st_status == DB_REP_MASTER) {
            LOG_SYSTEM_LOCK(env);
            stats->st_next_lsn = lp->lsn;
            LOG_SYSTEM_UNLOCK(env);
        } else
            lsn_set_zero(&stats->st_next_lsn);
        lsn_set_zero(&stats->st_waiting_lsn);
        stats->st_max_lease_sec = 0;
        stats->st_max_lease_usec = 0;
    }
    stats->st_max_perm_lsn = lp->max_perm_lsn;
    if (dolock && rep->mtx_clientdb != MUTEX_INVALID &&
        mutex_unlock(env, rep->mtx_clientdb) != 0)
        return DB_RUNRECOVERY;

    *statp = stats;
    return 0;
}

/*
 *	ENV->rep_stat_print pre/post processing.
 */
int __rep_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_rep_on(env))
        return __env_not_config(env, "DB_ENV->rep_stat_print", DB_INIT_REP);

    if ((ret = __db_fchk(env, "DB_ENV->rep_stat_print", flags,
                         DB_STAT_ALL | DB_STAT_CLEAR | DB_STAT_SUMMARY)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __rep_stat_print(env, flags);
    env_leave(env, ip);

    return ret;
}

/*
 *	ENV->rep_stat_print method.
 */
int __rep_stat_print(ENV *env, uint32_t flags)
{
    int ret;

    uint32_t orig_flags = flags;
    flags_clear(&flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM);
    if (flags_isset(flags, DB_STAT_SUMMARY))
        return (__rep_stat_summary_print(env));

    if (flags == 0 || flags_isset(flags, DB_STAT_ALL)) {
        ret = __rep_print_stats(env, orig_flags);
        if (flags == 0 || ret != 0)
            return ret;
    }

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __rep_print_all(env, orig_flags)) != 0)
        return ret;

    return 0;
}

/*
 *	Print out default statistics.
 */
static int __rep_print_stats(ENV *env, uint32_t flags)
{
    struct db_rep_stat *sp;
    int is_client, ret;
    char *p;

    ret = __rep_stat(env, &sp, flags);
    if (ret != 0)
        return ret;

    if (flags_isset(flags, DB_STAT_ALL))
        __db_msg(env, "Default replication region information:");
    PRINT_STATUS(sp, is_client);

    __db_msg(env, "%lu/%lu\t%s", (unsigned long)sp->st_next_lsn.file, (unsigned long)sp->st_next_lsn.offset,
             is_client ? "Next LSN expected" : "Next LSN to be used");
    __db_msg(env, "%lu/%lu\t%s", (unsigned long)sp->st_waiting_lsn.file, (unsigned long)sp->st_waiting_lsn.offset,
             sp->st_waiting_lsn.file == 0
                 ? "Not waiting for any missed log records"
                 : "LSN of first log record we have after missed log records");
    PRINT_MAXPERMLSN(sp);

    __db_dl(env, "Next page number expected", (unsigned long)sp->st_next_pg);
    p = sp->st_waiting_pg == PGNO_INVALID ? "Not waiting for any missed pages"
                                          : "Page number of first page we have after missed pages";
    __db_msg(env, "%lu\t%s", (unsigned long)sp->st_waiting_pg, p);
    __db_dl(env, "Number of duplicate master conditions originally detected at this site",
            (unsigned long)sp->st_dupmasters);
    if (sp->st_env_id != DB_EID_INVALID)
        __db_dl(env, "Current environment ID", (unsigned long)sp->st_env_id);
    else
        __db_msg(env, "No current environment ID");
    __db_dl(env, "Current environment priority", (unsigned long)sp->st_env_priority);
    __db_dl(env, "Current generation number", (unsigned long)sp->st_gen);
    __db_dl(env, "Election generation number for the current or next election",
            (unsigned long)sp->st_egen);
    __db_dl(env, "Number of lease validity checks", (unsigned long)sp->st_lease_chk);
    __db_dl(env, "Number of invalid lease validity checks", (unsigned long)sp->st_lease_chk_misses);
    __db_dl(env, "Number of lease refresh attempts during lease validity checks",
            (unsigned long)sp->st_lease_chk_refresh);
    __db_dl(env, "Number of live messages sent while using leases", (unsigned long)sp->st_lease_sends);
    __db_dl(env, "Number of duplicate log records received", (unsigned long)sp->st_log_duplicated);
    PRINT_LOGQUEUED(sp);
    __db_dl(env, "Maximum number of log records ever queued at once",
            (unsigned long)sp->st_log_queued_max);
    __db_dl(env, "Total number of log records queued", (unsigned long)sp->st_log_queued_total);
    __db_dl(env, "Number of log records received and appended to the log",
            (unsigned long)sp->st_log_records);
    __db_dl(env, "Number of log records missed and requested", (unsigned long)sp->st_log_requested);
    if (sp->st_master != DB_EID_INVALID)
        __db_dl(env, "Current master ID", (unsigned long)sp->st_master);
    else
        __db_msg(env, "No current master ID");
    __db_dl(env, "Number of times the master has changed", (unsigned long)sp->st_master_changes);
    __db_dl(env, "Number of messages received with a bad generation number",
            (unsigned long)sp->st_msgs_badgen);
    __db_dl(env, "Number of messages received and processed", (unsigned long)sp->st_msgs_processed);
    PRINT_MSGSRECOVER(sp);
    PRINT_MSGSSENDFAILURES(sp);
    __db_dl(env, "Number of messages sent", (unsigned long)sp->st_msgs_sent);
    __db_dl(env, "Number of new site messages received", (unsigned long)sp->st_newsites);
    __db_dl(env, "Number of environments used in the last election", (unsigned long)(sp)->st_nsites);
    __db_dl(env, "Transmission limited", (unsigned long)sp->st_nthrottles);
    __db_dl(env, "Number of outdated conditions detected", (unsigned long)sp->st_outdated);
    __db_dl(env, "Number of duplicate page records received", (unsigned long)sp->st_pg_duplicated);
    __db_dl(env, "Number of page records received and added to databases",
            (unsigned long)sp->st_pg_records);
    __db_dl(env, "Number of page records missed and requested", (unsigned long)sp->st_pg_requested);
    PRINT_STARTUPCOMPLETE(sp);
    __db_dl(env, "Number of transactions applied", (unsigned long)sp->st_txns_applied);

    __db_dl(env, "Number of startsync messages delayed", (unsigned long)sp->st_startsync_delayed);

    __db_dl(env, "Number of elections held", (unsigned long)sp->st_elections);
    __db_dl(env, "Number of elections won", (unsigned long)sp->st_elections_won);

    if (sp->st_election_status == 0) {
        __db_msg(env, "No election in progress");
        if (sp->st_election_sec > 0 || sp->st_election_usec > 0)
            __db_msg(env, "%lu.%.6lu\tDuration of last election (seconds)",
                     (unsigned long)sp->st_election_sec, (unsigned long)sp->st_election_usec);
    } else {
        __db_dl(env, "Current election phase", (unsigned long)sp->st_election_status);
        __db_dl(env, "Environment ID of the winner of the current or last election",
                (unsigned long)sp->st_election_cur_winner);
        __db_dl(env, "Master generation number of the winner of the current or last election",
                (unsigned long)sp->st_election_gen);
        __db_dl(env, "Master data generation number of the winner of the current or last election",
                (unsigned long)sp->st_election_datagen);
        __db_msg(env, "%lu/%lu\tMaximum LSN of the winner of the current or last election",
                 (unsigned long)sp->st_election_lsn.file, (unsigned long)sp->st_election_lsn.offset);
        __db_dl(env, "Number of sites responding to this site during the current election",
                (unsigned long)sp->st_election_nsites);
        __db_dl(env, "Number of votes required in the current or last election",
                (unsigned long)sp->st_election_nvotes);
        __db_dl(env, "Priority of the winner of the current or last election",
                (unsigned long)sp->st_election_priority);
        __db_dl(env, "Tiebreaker value of the winner of the current or last election",
                (unsigned long)sp->st_election_tiebreaker);
        __db_dl(env, "Number of votes received during the current election",
                (unsigned long)sp->st_election_votes);
    }
    __db_dl(env, "Number of bulk buffer sends triggered by full buffer", (unsigned long)sp->st_bulk_fills);
    __db_dl(env, "Number of single records exceeding bulk buffer size",
            (unsigned long)sp->st_bulk_overflows);
    __db_dl(env, "Number of records added to a bulk buffer", (unsigned long)sp->st_bulk_records);
    __db_dl(env, "Number of bulk buffers sent", (unsigned long)sp->st_bulk_transfers);
    __db_dl(env, "Number of re-request messages received", (unsigned long)sp->st_client_rerequests);
    __db_dl(env, "Number of request messages this client failed to process",
            (unsigned long)sp->st_client_svc_miss);
    __db_dl(env, "Number of request messages received by this client",
            (unsigned long)sp->st_client_svc_req);
    if (sp->st_max_lease_sec > 0 || sp->st_max_lease_usec > 0)
        __db_msg(env, "%lu.%.6lu\tDuration of maximum lease (seconds)",
                 (unsigned long)sp->st_max_lease_sec, (unsigned long)sp->st_max_lease_usec);

    free(sp);

    return 0;
}

/*
 *	Display debugging replication region statistics.
 */
static int __rep_print_all(ENV *env, uint32_t flags)
{
    static const FN rep_cfn[] = {{REP_C_2SITE_STRICT, "REP_C_2SITE_STRICT"},
                                 {REP_C_AUTOINIT, "REP_C_AUTOINIT"},
                                 {REP_C_AUTOROLLBACK, "REP_C_AUTOROLLBACK"},
                                 {REP_C_BULK, "REP_C_BULK"},
                                 {REP_C_DELAYCLIENT, "REP_C_DELAYCLIENT"},
                                 {REP_C_ELECTIONS, "REP_C_ELECTIONS"},
                                 {REP_C_INMEM, "REP_C_INMEM"},
                                 {REP_C_LEASE, "REP_C_LEASE"},
                                 {REP_C_NOWAIT, "REP_C_NOWAIT"},
                                 {0, NULL}};
    static const FN rep_efn[] = {{REP_E_PHASE0, "REP_E_PHASE0"},
                                 {REP_E_PHASE1, "REP_E_PHASE1"},
                                 {REP_E_PHASE2, "REP_E_PHASE2"},
                                 {REP_E_TALLY, "REP_E_TALLY"},
                                 {0, NULL}};
    static const FN rep_fn[] = {{REP_F_ABBREVIATED, "REP_F_ABBREVIATED"},
                                {REP_F_APP_BASEAPI, "REP_F_APP_BASEAPI"},
                                {REP_F_APP_REPMGR, "REP_F_APP_REPMGR"},
                                {REP_F_CLIENT, "REP_F_CLIENT"},
                                {REP_F_DELAY, "REP_F_DELAY"},
                                {REP_F_GROUP_ESTD, "REP_F_GROUP_ESTD"},
                                {REP_F_LEASE_EXPIRED, "REP_F_LEASE_EXPIRED"},
                                {REP_F_MASTER, "REP_F_MASTER"},
                                {REP_F_MASTERELECT, "REP_F_MASTERELECT"},
                                {REP_F_NEWFILE, "REP_F_NEWFILE"},
                                {REP_F_NIMDBS_LOADED, "REP_F_NIMDBS_LOADED"},
                                {REP_F_SKIPPED_APPLY, "REP_F_SKIPPED_APPLY"},
                                {REP_F_START_CALLED, "REP_F_START_CALLED"},
                                {0, NULL}};
    static const FN rep_lfn[] = {
        {REP_LOCKOUT_API, "REP_LOCKOUT_API"},         {REP_LOCKOUT_APPLY, "REP_LOCKOUT_APPLY"},
        {REP_LOCKOUT_ARCHIVE, "REP_LOCKOUT_ARCHIVE"}, {REP_LOCKOUT_MSG, "REP_LOCKOUT_MSG"},
        {REP_LOCKOUT_OP, "REP_LOCKOUT_OP"},           {0, NULL}};
    static const FN dbrep_fn[] = {{DBREP_APP_BASEAPI, "DBREP_APP_BASEAPI"},
                                  {DBREP_APP_REPMGR, "DBREP_APP_REPMGR"},
                                  {DBREP_OPENFILES, "DBREP_OPENFILES"},
                                  {0, NULL}};
    DB_LOG *dblp;
    DB_REP *db_rep;
    DB_THREAD_INFO *ip;
    LOG *lp;
    REGENV *renv;
    REGINFO *infop;
    REP *rep;
    char time_buf[CTIME_BUFLEN];

    db_rep = env->env_rep_handle;
    rep = db_rep->region;
    infop = env->env_reginfo;
    renv = infop->primary;
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "DB_REP handle information:");

    if (db_rep->rep_db == NULL)
        stat_print_isset(env, "Bookkeeping database", db_rep->rep_db != NULL);
    else
        (void)__db_stat_print(db_rep->rep_db, ip, flags);

    __db_prflags(env, NULL, db_rep->flags, dbrep_fn, NULL, "\tFlags");

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "REP handle information:");
    __mutex_print_debug_single(env, "Replication region mutex", rep->mtx_region, flags);
    __mutex_print_debug_single(env, "Bookkeeping database mutex", rep->mtx_clientdb, flags);

    stat_print_long(env, "Environment ID", (long)rep->eid);
    stat_print_long(env, "Master environment ID", (long)rep->rep_master_id);
    stat_print_ulong(env, "Election generation", (unsigned long)rep->egen);
    stat_print_ulong(env, "Last active egen", (unsigned long)rep->spent_egen);
    stat_print_ulong(env, "Master generation", (unsigned long)rep->rep_gen);
    stat_print_long(env, "Space allocated for sites", (long)rep->asites);
    stat_print_long(env, "Sites in group", (long)rep->nsites);
    stat_print_long(env, "Votes needed for election", (long)rep->nvotes);
    stat_print_long(env, "Priority in election", (long)rep->priority);
    __db_dlbytes(env, "Limit on data sent in a single call", rep->gbytes, (unsigned long)0, rep->bytes);
    stat_print_long(env, "Request gap seconds", (long)rep->request_gap.tv_sec);
    stat_print_long(env, "Request gap microseconds", (long)(rep->request_gap.tv_nsec / NS_PER_US));
    stat_print_long(env, "Maximum gap seconds", (long)rep->max_gap.tv_sec);
    stat_print_long(env, "Maximum gap microseconds", (long)(rep->max_gap.tv_nsec / NS_PER_US));

    stat_print_ulong(env, "Callers in rep_proc_msg", (unsigned long)rep->msg_th);
    stat_print_ulong(env, "Callers in rep_elect", (unsigned long)rep->elect_th);
    stat_print_ulong(env, "Library handle count", (unsigned long)rep->handle_cnt);
    stat_print_ulong(env, "Multi-step operation count", (unsigned long)rep->op_cnt);
    __db_msg(env, "%.24s\tRecovery timestamp",
             renv->rep_timestamp == 0 ? "0" : __os_ctime(&renv->rep_timestamp, time_buf));

    stat_print_long(env, "Sites heard from", (long)rep->sites);
    stat_print_long(env, "Current winner", (long)rep->winner);
    stat_print_long(env, "Winner priority", (long)rep->w_priority);
    stat_print_ulong(env, "Winner generation", (unsigned long)rep->w_gen);
    stat_print_ulong(env, "Winner data generation", (unsigned long)rep->w_datagen);
    stat_print_lsn(env, "Winner LSN", &rep->w_lsn);
    stat_print_long(env, "Winner tiebreaker", (long)rep->w_tiebreaker);
    stat_print_long(env, "Votes for this site", (long)rep->votes);

    stat_print_string(env, "Synchronization State", __rep_syncstate_to_string(rep->rep_sync_state));
    __db_prflags(env, NULL, rep->config, rep_cfn, NULL, "\tConfig Flags");
    __db_prflags(env, NULL, rep->elect_flags, rep_efn, NULL, "\tElect Flags");
    __db_prflags(env, NULL, rep->lockout_flags, rep_lfn, NULL, "\tLockout Flags");
    __db_prflags(env, NULL, rep->flags, rep_fn, NULL, "\tFlags");

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "LOG replication information:");
    if ((rep->mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    dblp = env->env_lg_handle;
    lp = (LOG *)dblp->reginfo.primary;
    stat_print_lsn(env, "First log record after a gap", &lp->waiting_lsn);
    stat_print_lsn(env, "Maximum permanent LSN processed", &lp->max_perm_lsn);
    stat_print_lsn(env, "LSN waiting to verify", &lp->verify_lsn);
    stat_print_lsn(env, "Maximum LSN requested", &lp->max_wait_lsn);
    stat_print_long(env, "Time to wait before requesting seconds", (long)lp->wait_ts.tv_sec);
    stat_print_long(env, "Time to wait before requesting microseconds", (long)(lp->wait_ts.tv_nsec / NS_PER_US));
    stat_print_lsn(env, "Next LSN expected", &lp->ready_lsn);
    stat_print_long(env, "Maximum lease timestamp seconds", (long)lp->max_lease_ts.tv_sec);
    stat_print_long(env, "Maximum lease timestamp microseconds", (long)(lp->max_lease_ts.tv_nsec / NS_PER_US));
    if ((rep->mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->mtx_clientdb) != 0)
        return DB_RUNRECOVERY;
    env_leave(env, ip);

    return 0;
}

static const char *__rep_syncstate_to_string(repsync_t state)
{
    switch (state) {
    case SYNC_OFF:
        return "Not Synchronizing";
    case SYNC_LOG:
        return "SYNC_LOG";
    case SYNC_PAGE:
        return "SYNC_PAGE";
    case SYNC_UPDATE:
        return "SYNC_UPDATE";
    case SYNC_VERIFY:
        return "SYNC_VERIFY";
    default:
        break;
    }
    return "UNKNOWN STATE";
}

/*
 *	Print out a brief summary of replication statistics.
 */
static int __rep_stat_summary_print(ENV *env)
{
    struct db_rep_stat *sp;
    int is_client, ret;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    ret = 0;
    ret = __rep_stat(env, &sp, 0);
    if (ret == 0) {
        PRINT_STATUS(sp, is_client);
        if (is_client)
            PRINT_STARTUPCOMPLETE(sp);
        PRINT_MAXPERMLSN(sp);
        /*
         * Use the number of sites that is kept up-to-date most
         * frequently.  The rep_stat st_nsites is only current
         * as of the last election.
         */
        __db_dl(env, "Number of environments in the replication group", (unsigned long)rep->config_nsites);
        PRINT_MSGSSENDFAILURES(sp);
        PRINT_MSGSRECOVER(sp);
        PRINT_LOGQUEUED(sp);
        free(sp);
    }
    return ret;
}

#else /* !HAVE_STATISTICS */

int __rep_stat_pp(DB_ENV *dbenv, struct db_rep_stat **statp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}

int __rep_stat_print_pp(DB_ENV *dbenv, uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}
#endif
