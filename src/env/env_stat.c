#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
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
#include "dbinc/db_env.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/lock.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

#ifdef HAVE_STATISTICS
static int __env_print_all(struct __env *, uint32_t);
static int __env_print_dbenv_all(struct __env *, uint32_t);
static int __env_print_env_all(struct __env *, uint32_t);
static int __env_print_fh(struct __env *);
static int __env_print_stats(struct __env *, uint32_t);
static int __env_print_thread(struct __env *);
static int __env_stat_print(struct __env *, uint32_t);
static const char *__reg_type(reg_type_t);

/*
 *	struct __env->stat_print pre/post processor.
 */
int __env_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_open_called(env))
        return __db_mi_open(env, "DB_ENV->stat_print", 0);

    if ((ret = __db_fchk(env, "DB_ENV->stat_print", flags,
                         DB_STAT_ALL | DB_STAT_ALLOC | DB_STAT_CLEAR | DB_STAT_SUBSYSTEM)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__env_stat_print(env, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->stat_print method.
 */
static int __env_stat_print(struct __env *env, uint32_t flags)
{
    time_t now;
    int ret;
    char time_buf[CTIME_BUFLEN];

    (void)time(&now);
    __db_msg(env, "%.24s\tLocal time", __os_ctime(&now, time_buf));

    ret = __env_print_stats(env, flags);
    if (ret != 0)
        return ret;

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __env_print_all(env, flags)) != 0)
        return ret;

    ret = __env_print_thread(env);
    if (ret != 0)
        return ret;

    ret = __env_print_fh(env);
    if (ret != 0)
        return ret;

    if (!flags_isset(flags, DB_STAT_SUBSYSTEM))
        return 0;

    if (env_logging_on(env)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        ret = __log_stat_print(env, flags);
        if (ret != 0)
            return ret;

        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        ret = __dbreg_stat_print(env, flags);
        if (ret != 0)
            return ret;
    }

    if (env_locking_on(env)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        ret = __lock_stat_print(env, flags);
        if (ret != 0)
            return ret;
    }

    if (env_mpool_on(env)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        ret = __memp_stat_print(env, flags);
        if (ret != 0)
            return ret;
    }

    if (env_rep_on(env)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        ret = __rep_stat_print(env, flags);
        if (ret != 0)
            return ret;
#ifdef HAVE_REPLICATION_THREADS
        ret = __repmgr_stat_print(env, flags);
        if (ret != 0)
            return ret;
#endif
    }

    if (env_txn_on(env)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        ret = __txn_stat_print(env, flags);
        if (ret != 0)
            return ret;
    }

    /*
     * Dump the mutexes last.  If DB_STAT_CLEAR is set this will
     * clear out the mutex counters and we want to see them in
     * the context of the other subsystems first.
     */
    if (env_mutex_on(env)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        ret = __mutex_stat_print(env, flags);
        if (ret != 0)
            return ret;
    }

    return 0;
}

/*
 *	Display the default environment statistics.
 */
static int __env_print_stats(struct __env *env, uint32_t flags)
{
    REGENV *renv;
    REGINFO *infop;
    char lbuf[64], tagbuf[128], time_buf[CTIME_BUFLEN];

    infop = env->env_reginfo;
    renv = infop->primary;

    if (flags_isset(flags, DB_STAT_ALL)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Default database environment information:");
    }
    stat_print_hex(env, "Magic number", (unsigned long)renv->magic);
    stat_print_long(env, "Panic value", (long)renv->panic);
    __db_msg(env, "%d.%d.%d\tEnvironment version", renv->majver, renv->minver, renv->patchver);
    stat_print_long(env, "Btree version", (long)DB_BTREEVERSION);
    stat_print_long(env, "Hash version", (long)DB_HASHVERSION);
    stat_print_long(env, "Lock version", (long)DB_LOCKVERSION);
    stat_print_long(env, "Log version", (long)DB_LOGVERSION);
    stat_print_long(env, "Queue version", (long)DB_QAMVERSION);
    stat_print_long(env, "Sequence version", (long)DB_SEQUENCE_VERSION);
    stat_print_long(env, "Txn version", (long)DB_TXNVERSION);
    __db_msg(env, "%.24s\tCreation time", __os_ctime(&renv->timestamp, time_buf));
    stat_print_hex(env, "Environment ID", (unsigned long)renv->envid);
    /* RFC 0015 S7: say which subsystem latches alias this mutex. */
    (void)snprintf(
        tagbuf, sizeof(tagbuf), "Primary region allocation and reference count mutex (%s)",
        __env_regenv_tag(env, renv->mtx_regenv, lbuf, sizeof(lbuf)) == NULL ? "not shared" : lbuf);
    __mutex_print_debug_single(env, tagbuf, renv->mtx_regenv, flags);
    stat_print_long(env, "References", (long)renv->refcnt);
    __db_dlbytes(env, "Current region size", (unsigned long)0, (unsigned long)0, (unsigned long)infop->rp->size);
    __db_dlbytes(env, "Maximum region size", (unsigned long)0, (unsigned long)0, (unsigned long)infop->rp->max);

    return 0;
}

/*
 *	Display the debugging environment statistics.
 */
static int __env_print_all(struct __env *env, uint32_t flags)
{
    int ret, t_ret;

    /*
     * There are two structures -- DB_ENV and struct __env.
     */
    ret = __env_print_dbenv_all(env, flags);
    if ((t_ret = __env_print_env_all(env, flags)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Display the debugging environment statistics.
 */
static int __env_print_dbenv_all(struct __env *env, uint32_t flags)
{
    static const FN db_env_fn[] = {{DB_ENV_AUTO_COMMIT, "DB_ENV_AUTO_COMMIT"},
                                   {DB_ENV_CDB_ALLDB, "DB_ENV_CDB_ALLDB"},
                                   {DB_ENV_DIRECT_DB, "DB_ENV_DIRECT_DB"},
                                   {DB_ENV_DSYNC_DB, "DB_ENV_DSYNC_DB"},
                                   {DB_ENV_MULTIVERSION, "DB_ENV_MULTIVERSION"},
                                   {DB_ENV_NOLOCKING, "DB_ENV_NOLOCKING"},
                                   {DB_ENV_NOMMAP, "DB_ENV_NOMMAP"},
                                   {DB_ENV_NOPANIC, "DB_ENV_NOPANIC"},
                                   {DB_ENV_OVERWRITE, "DB_ENV_OVERWRITE"},
                                   {DB_ENV_REGION_INIT, "DB_ENV_REGION_INIT"},
                                   {DB_ENV_TIME_NOTGRANTED, "DB_ENV_TIME_NOTGRANTED"},
                                   {DB_ENV_TXN_NOSYNC, "DB_ENV_TXN_NOSYNC"},
                                   {DB_ENV_TXN_NOWAIT, "DB_ENV_TXN_NOWAIT"},
                                   {DB_ENV_TXN_SERIALIZABLE, "DB_ENV_TXN_SERIALIZABLE"},
                                   {DB_ENV_TXN_SNAPSHOT, "DB_ENV_TXN_SNAPSHOT"},
                                   {DB_ENV_TXN_WRITE_NOSYNC, "DB_ENV_TXN_WRITE_NOSYNC"},
                                   {DB_ENV_YIELDCPU, "DB_ENV_YIELDCPU"},
                                   {0, NULL}};
    static const FN vfn[] = {{DB_VERB_DEADLOCK, "DB_VERB_DEADLOCK"},
                             {DB_VERB_FILEOPS, "DB_VERB_FILEOPS"},
                             {DB_VERB_FILEOPS_ALL, "DB_VERB_FILEOPS_ALL"},
                             {DB_VERB_RECOVERY, "DB_VERB_RECOVERY"},
                             {DB_VERB_REGISTER, "DB_VERB_REGISTER"},
                             {DB_VERB_REPLICATION, "DB_VERB_REPLICATION"},
                             {DB_VERB_REP_ELECT, "DB_VERB_REP_ELECT"},
                             {DB_VERB_REP_LEASE, "DB_VERB_REP_LEASE"},
                             {DB_VERB_REP_MISC, "DB_VERB_REP_MISC"},
                             {DB_VERB_REP_MSGS, "DB_VERB_REP_MSGS"},
                             {DB_VERB_REP_SYNC, "DB_VERB_REP_SYNC"},
                             {DB_VERB_REP_SYSTEM, "DB_VERB_REP_SYSTEM"},
                             {DB_VERB_REP_TEST, "DB_VERB_REP_TEST"},
                             {DB_VERB_REPMGR_CONNFAIL, "DB_VERB_REPMGR_CONNFAIL"},
                             {DB_VERB_REPMGR_MISC, "DB_VERB_REPMGR_MISC"},
                             {DB_VERB_WAITSFOR, "DB_VERB_WAITSFOR"},
                             {0, NULL}};
    struct db_msgbuf mb;
    char **p;

    DB_ENV *dbenv = env->env_dbenv;
    db_msgbuf_init(&mb);

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    stat_print_pointer(env, "struct __env", dbenv->env);
    __mutex_print_debug_single(env, "DB_ENV handle mutex", dbenv->mtx_db_env, flags);
    stat_print_isset(env, "Errcall", dbenv->db_errcall != NULL);
    stat_print_isset(env, "Errfile", dbenv->db_errfile != NULL);
    stat_print_string(env, "Errpfx", dbenv->db_errpfx);
    stat_print_isset(env, "Msgfile", dbenv->db_msgfile != NULL);
    stat_print_isset(env, "Msgcall", dbenv->db_msgcall != NULL);

    stat_print_isset(env, "AppDispatch", dbenv->app_dispatch != NULL);
    stat_print_isset(env, "Event", dbenv->db_event_func != NULL);
    stat_print_isset(env, "Feedback", dbenv->db_feedback != NULL);
    stat_print_isset(env, "Panic", dbenv->db_paniccall != NULL);
    stat_print_isset(env, "IsAlive", dbenv->is_alive != NULL);
    stat_print_isset(env, "ThreadId", dbenv->thread_id != NULL);
    stat_print_isset(env, "ThreadIdString", dbenv->thread_id_string != NULL);

    stat_print_string(env, "Log dir", dbenv->db_log_dir);
    stat_print_string(env, "Metadata dir", dbenv->db_md_dir);
    stat_print_string(env, "Tmp dir", dbenv->db_tmp_dir);
    if (dbenv->db_data_dir == NULL)
        stat_print_isset(env, "Data dir", dbenv->db_data_dir != NULL);
    else {
        for (p = dbenv->db_data_dir; *p != NULL; ++p)
            __db_msgadd(env, &mb, "%s\tData dir", *p);
        db_msgbuf_flush(env, &mb);
    }

    stat_print_string(env, "Intermediate directory mode", dbenv->intermediate_dir_mode);

    stat_print_long(env, "Shared memory key", (long)dbenv->shm_key);

    stat_print_isset(env, "Password", dbenv->passwd != NULL);

    stat_print_isset(env, "App private", dbenv->app_private != NULL);
    stat_print_isset(env, "Api1 internal", dbenv->api1_internal != NULL);
    stat_print_isset(env, "Api2 internal", dbenv->api2_internal != NULL);

    __db_prflags(env, NULL, dbenv->verbose, vfn, NULL, "\tVerbose flags");

    stat_print_ulong(env, "Mutex align", (unsigned long)dbenv->mutex_align);
    stat_print_ulong(env, "Mutex cnt", (unsigned long)dbenv->mutex_cnt);
    stat_print_ulong(env, "Mutex inc", (unsigned long)dbenv->mutex_inc);
    stat_print_ulong(env, "Mutex tas spins", (unsigned long)dbenv->mutex_tas_spins);

    stat_print_isset(env, "Lock conflicts", dbenv->lk_conflicts != NULL);
    stat_print_long(env, "Lock modes", (long)dbenv->lk_modes);
    stat_print_ulong(env, "Lock detect", (unsigned long)dbenv->lk_detect);
    stat_print_ulong(env, "Lock init", (unsigned long)dbenv->lk_init);
    stat_print_ulong(env, "Lock init lockers", (unsigned long)dbenv->lk_init_lockers);
    stat_print_ulong(env, "Lock init objects", (unsigned long)dbenv->lk_init_objects);
    stat_print_ulong(env, "Lock max", (unsigned long)dbenv->lk_max);
    stat_print_ulong(env, "Lock max lockers", (unsigned long)dbenv->lk_max_lockers);
    stat_print_ulong(env, "Lock max objects", (unsigned long)dbenv->lk_max_objects);
    stat_print_ulong(env, "Lock partitions", (unsigned long)dbenv->lk_partitions);
    stat_print_ulong(env, "Lock object hash table size", (unsigned long)dbenv->object_t_size);
    stat_print_ulong(env, "Lock timeout", (unsigned long)dbenv->lk_timeout);

    stat_print_ulong(env, "Log bsize", (unsigned long)dbenv->lg_bsize);
    stat_print_octal(env, "Log file mode", (unsigned int)dbenv->lg_filemode);
    stat_print_ulong(env, "Log region max", (unsigned long)dbenv->lg_regionmax);
    stat_print_ulong(env, "Log size", (unsigned long)dbenv->lg_size);

    stat_print_ulong(env, "Cache GB", (unsigned long)dbenv->mp_gbytes);
    stat_print_ulong(env, "Cache B", (unsigned long)dbenv->mp_bytes);
    stat_print_ulong(env, "Cache max GB", (unsigned long)dbenv->mp_max_gbytes);
    stat_print_ulong(env, "Cache max B", (unsigned long)dbenv->mp_max_bytes);
    stat_print_ulong(env, "Cache mmap size", (unsigned long)dbenv->mp_mmapsize);
    stat_print_ulong(env, "Cache max open fd", (unsigned long)dbenv->mp_maxopenfd);
    stat_print_ulong(env, "Cache max write", (unsigned long)dbenv->mp_maxwrite);
    stat_print_ulong(env, "Cache number", (unsigned long)dbenv->mp_ncache);
    stat_print_ulong(env, "Cache max write sleep", (unsigned long)dbenv->mp_maxwrite_sleep);

    stat_print_ulong(env, "Txn init", (unsigned long)dbenv->tx_init);
    stat_print_ulong(env, "Txn max", (unsigned long)dbenv->tx_max);
    stat_print_ulong(env, "Txn timestamp", (unsigned long)dbenv->tx_timestamp);
    stat_print_ulong(env, "Txn timeout", (unsigned long)dbenv->tx_timeout);

    stat_print_ulong(env, "Thread count", (unsigned long)dbenv->thr_max);

    stat_print_isset(env, "Registry", dbenv->registry != NULL);
    stat_print_ulong(env, "Registry offset", (unsigned long)dbenv->registry_off);
    stat_print_ulong(env, "Registry timeout", (unsigned long)dbenv->envreg_timeout);

    __db_prflags(env, NULL, env_get_flags(env), db_env_fn, NULL, "\tPublic environment flags");

    return 0;
}

/*
 *	Display the debugging environment statistics.
 */
static int __env_print_env_all(struct __env *env, uint32_t flags)
{
    static const FN env_fn[] = {{ENV_CDB, "ENV_CDB"},
                                {ENV_DBLOCAL, "ENV_DBLOCAL"},
                                {ENV_LOCKDOWN, "ENV_LOCKDOWN"},
                                {ENV_NO_OUTPUT_SET, "ENV_NO_OUTPUT_SET"},
                                {ENV_OPEN_CALLED, "ENV_OPEN_CALLED"},
                                {ENV_PRIVATE, "ENV_PRIVATE"},
                                {ENV_RECOVER_FATAL, "ENV_RECOVER_FATAL"},
                                {ENV_REF_COUNTED, "ENV_REF_COUNTED"},
                                {ENV_SYSTEM_MEM, "ENV_SYSTEM_MEM"},
                                {ENV_THREAD, "ENV_THREAD"},
                                {0, NULL}};
    static const FN ofn[] = {{DB_CREATE, "DB_CREATE"},
                             {DB_FORCE, "DB_FORCE"},
                             {DB_INIT_CDB, "DB_INIT_CDB"},
                             {DB_INIT_LOCK, "DB_INIT_LOCK"},
                             {DB_INIT_LOG, "DB_INIT_LOG"},
                             {DB_INIT_MPOOL, "DB_INIT_MPOOL"},
                             {DB_INIT_REP, "DB_INIT_REP"},
                             {DB_INIT_TXN, "DB_INIT_TXN"},
                             {DB_LOCKDOWN, "DB_LOCKDOWN"},
                             {DB_NOMMAP, "DB_NOMMAP"},
                             {DB_PRIVATE, "DB_PRIVATE"},
                             {DB_RDONLY, "DB_RDONLY"},
                             {DB_RECOVER, "DB_RECOVER"},
                             {DB_RECOVER_FATAL, "DB_RECOVER_FATAL"},
                             {DB_SYSTEM_MEM, "DB_SYSTEM_MEM"},
                             {DB_THREAD, "DB_THREAD"},
                             {DB_TRUNCATE, "DB_TRUNCATE"},
                             {DB_TXN_NOSYNC, "DB_TXN_NOSYNC"},
                             {DB_USE_ENVIRON, "DB_USE_ENVIRON"},
                             {DB_USE_ENVIRON_ROOT, "DB_USE_ENVIRON_ROOT"},
                             {0, NULL}};
    static const FN regenvfn[] = {{DB_REGENV_REPLOCKED, "DB_REGENV_REPLOCKED"}, {0, NULL}};
    REGENV *renv;
    REGINFO *infop;
    REGION *rp;
    uint32_t i;
    char time_buf[CTIME_BUFLEN];

    infop = env->env_reginfo;
    renv = infop->primary;

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    stat_print_pointer(env, "DB_ENV", env->env_dbenv);
    __mutex_print_debug_single(env, "struct __env handle mutex", env->env_mtx_env, flags);

    stat_print_string(env, "Home", env->env_db_home);
    __db_prflags(env, NULL, env->env_open_flags, ofn, NULL, "\tOpen flags");
    stat_print_octal(env, "Mode", (unsigned int)env->env_db_mode);

    stat_print_ulong(env, "Pid cache", (unsigned long)env->env_pid_cache);

    stat_print_isset(env, "Lockfhp", env->env_lockfhp != NULL);

    stat_print_isset(env, "Locker", env->env_lref != NULL);

    stat_print_isset(env, "Internal recovery table", env->env_recover_dtab.int_dispatch != NULL);
    stat_print_ulong(env, "Number of recovery table slots", (unsigned long)env->env_recover_dtab.int_size);
    stat_print_isset(env, "External recovery table", env->env_recover_dtab.ext_dispatch != NULL);
    stat_print_ulong(env, "Number of recovery table slots", (unsigned long)env->env_recover_dtab.ext_size);

    stat_print_ulong(env, "Thread hash buckets", (unsigned long)env->env_thr_nbucket);
    stat_print_isset(env, "Thread hash table", env->env_thr_hashtab != NULL);

    __mutex_print_debug_single(env, "struct __env list of struct db handles mutex", env->env_mtx_dblist, flags);
    stat_print_long(env, "struct db reference count", (long)env->env_db_ref);

    __mutex_print_debug_single(env, "MT mutex", env->env_mtx_mt, flags);

    stat_print_isset(env, "Crypto handle", env->env_crypto_handle != NULL);
    stat_print_isset(env, "Lock handle", env->env_lk_handle != NULL);
    stat_print_isset(env, "Log handle", env->env_lg_handle != NULL);
    stat_print_isset(env, "Cache handle", env->env_mp_handle != NULL);
    stat_print_isset(env, "Mutex handle", env->env_mutex_handle != NULL);
    stat_print_isset(env, "Replication handle", env->env_rep_handle != NULL);
    stat_print_isset(env, "Txn handle", env->env_tx_handle != NULL);

    stat_print_isset(env, "User copy", env->dbt_usercopy != NULL);

    stat_print_long(env, "Test abort", (long)env->test_abort);
    stat_print_long(env, "Test check", (long)env->test_check);
    stat_print_long(env, "Test copy", (long)env->test_copy);

    __db_prflags(env, NULL, env_get_flags(env), env_fn, NULL, "\tPrivate environment flags");

    __db_print_reginfo(env, infop, "Primary", flags);
    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "Per region database environment information:");
    for (rp = R_ADDR(infop, renv->region_off), i = 0; i < renv->region_cnt; ++i, ++rp) {
        if (rp->id == INVALID_REGION_ID)
            continue;
        __db_msg(env, "%s Region:", __reg_type(rp->type));
        stat_print_long(env, "Region ID", (long)rp->id);
        stat_print_long(env, "Segment ID", (long)rp->segid);
        __db_dlbytes(env, "Size", (unsigned long)0, (unsigned long)0, (unsigned long)rp->size);
    }
    __db_prflags(env, NULL, renv->init_flags, ofn, NULL, "\tInitialization flags");
    stat_print_ulong(env, "Region slots", (unsigned long)renv->region_cnt);
    __db_prflags(env, NULL, env_get_flags(env), regenvfn, NULL, "\tReplication flags");
    __db_msg(env, "%.24s\tOperation timestamp",
             renv->op_timestamp == 0 ? "!Set" : __os_ctime(&renv->op_timestamp, time_buf));
    __db_msg(env, "%.24s\tReplication timestamp",
             renv->rep_timestamp == 0 ? "!Set" : __os_ctime(&renv->rep_timestamp, time_buf));

    return 0;
}

static char *__env_thread_state_print(DB_THREAD_STATE state)
{
    switch (state) {
    case THREAD_ACTIVE:
        return "active";
    case THREAD_BLOCKED:
        return "blocked";
    case THREAD_BLOCKED_DEAD:
        return "blocked and dead";
    case THREAD_OUT:
        return "out";
    default:
        return "unknown";
    }
    /* NOTREACHED */
}

/*
 *	Display the thread block state.
 */
static int __env_print_thread(struct __env *env)
{
    BH *bhp;
    DB_ENV *dbenv;
    DB_HASHTAB *htab;
    DB_MPOOL *dbmp;
    DB_THREAD_INFO *ip;
    PIN_LIST *list, *lp;
    REGENV *renv;
    REGINFO *infop;
    THREAD_INFO *thread;
    uint32_t i;
    char buf[DB_THREADID_STRLEN];

    dbenv = env->env_dbenv;

    /* The thread table may not be configured. */
    if ((htab = env->env_thr_hashtab) == NULL)
        return 0;

    dbmp = env->env_mp_handle;
    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "Thread tracking information");

    /* Dump out the info we have on thread tracking. */
    infop = env->env_reginfo;
    renv = infop->primary;
    thread = R_ADDR(infop, renv->thread_off);
    stat_print_ulong(env, "Thread blocks allocated", (unsigned long)thread->thr_count);
    stat_print_ulong(env, "Thread allocation threshold", (unsigned long)thread->thr_max);
    stat_print_ulong(env, "Thread hash buckets", (unsigned long)thread->thr_nbucket);

    /* Dump out the info we have on active threads. */
    __db_msg(env, "Thread status blocks:");
    for (i = 0; i < env->env_thr_nbucket; i++)
        SH_TAILQ_FOREACH(ip, &htab[i], dbth_links, __db_thread_info)
        {
            if (ip->dbth_state == THREAD_SLOT_NOT_IN_USE)
                continue;
            __db_msg(env, "\tprocess/thread %s: %s",
                     dbenv->thread_id_string(dbenv, ip->dbth_pid, ip->dbth_tid, buf),
                     __env_thread_state_print(ip->dbth_state));
            list = R_ADDR(env->env_reginfo, ip->dbth_pinlist);
            for (lp = list; lp < &list[ip->dbth_pinmax]; lp++) {
                if (lp->b_ref == INVALID_ROFF)
                    continue;
                bhp = R_ADDR(&dbmp->reginfo[lp->region], lp->b_ref);
                __db_msg(env, "\t\tpins: %lu", (unsigned long)bhp->pgno);
            }
        }
    return 0;
}

/*
 *	Display statistics for all handles open in this environment.
 */
static int __env_print_fh(struct __env *env)
{
    DB_FH *fhp;

    if (fdlist_first(&env->env_fdlist) == NULL)
        return 0;

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "Environment file handle information");

    if ((env->env_mtx_env) != MUTEX_INVALID && mutex_lock(env, env->env_mtx_env, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;

    for (fhp = fdlist_first(&env->env_fdlist); fhp != NULL;
         fhp = fdlist_next(fhp))
        __db_print_fh(env, NULL, fhp, 0);

    if ((env->env_mtx_env) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_env) != 0)
        return DB_RUNRECOVERY;

    return 0;
}

/*
 *	Print out a file handle.
 */
void __db_print_fh(struct __env *env, const char *tag, DB_FH *fh, uint32_t flags)
{
    static const FN fn[] = {{DB_FH_NOSYNC, "DB_FH_NOSYNC"},
                            {DB_FH_OPENED, "DB_FH_OPENED"},
                            {DB_FH_UNLINK, "DB_FH_UNLINK"},
                            {0, NULL}};

    if (fh == NULL) {
        stat_print_isset(env, tag, fh != NULL);
        return;
    }

    stat_print_string(env, "file-handle.file name", fh->name);

    __mutex_print_debug_single(env, "file-handle.mutex", fh->mtx_fh, flags);

    stat_print_long(env, "file-handle.reference count", (long)fh->ref);
    stat_print_long(env, "file-handle.file descriptor", (long)fh->fd);

    stat_print_ulong(env, "file-handle.page number", (unsigned long)fh->pgno);
    stat_print_ulong(env, "file-handle.page size", (unsigned long)fh->pgsize);
    stat_print_ulong(env, "file-handle.page offset", (unsigned long)fh->offset);

    stat_print_ulong(env, "file-handle.seek count", (unsigned long)fh->seek_count);
    stat_print_ulong(env, "file-handle.read count", (unsigned long)fh->read_count);
    stat_print_ulong(env, "file-handle.write count", (unsigned long)fh->write_count);

    __db_prflags(env, NULL, fh->flags, fn, NULL, "\tfile-handle.flags");
}

/*
 *	Print out a file ID.
 */
void __db_print_fileid(struct __env *env, uint8_t *id, const char *suffix)
{
    struct db_msgbuf mb;
    int i;

    if (id == NULL) {
        stat_print_isset(env, "ID", id != NULL);
        return;
    }

    db_msgbuf_init(&mb);
    for (i = 0; i < DB_FILE_ID_LEN; ++i, ++id) {
        __db_msgadd(env, &mb, "%x", (unsigned int)*id);
        if (i < DB_FILE_ID_LEN - 1)
            __db_msgadd(env, &mb, " ");
    }
    if (suffix != NULL)
        __db_msgadd(env, &mb, "%s", suffix);
    db_msgbuf_flush(env, &mb);
}

/*
 *	Display a "deployment health" utilization line for one statically-sized
 *	shared-region resource: how much of its configured maximum is currently
 *	in use.  This is the operator-facing signal for the resource-exhaustion
 *	failure mode, whose symptom is otherwise a hard ENOMEM on some later,
 *	perfectly legitimate operation (issues #137, #138).
 *
 *	The utilization is DERIVED at stat time from two counters the subsystem
 *	already maintains -- nothing new is accounted on any hot path, and no
 *	statistics struct grows (which would change __env_struct_sig() and so
 *	break region attach for existing deployments).
 *
 *	max == 0 means "no maximum configured": the resource grows on demand
 *	until the region itself is exhausted, so no meaningful ratio exists and
 *	we say so rather than print a fabricated 0%.  Callers that can supply a
 *	region-derived bound (the SSI marker sweep ceiling, for example) should
 *	pass that as max instead of 0.
 */
void __db_util_pct(struct __env *env, const char *msg, unsigned long inuse, unsigned long max)
{
    if (max == 0) {
        __db_msg(env, "%lu/unlimited\t%s (no maximum configured)", inuse, msg);
        return;
    }
    /*
     * Print in-use/max alongside the percentage: the ratio is what an
     * operator alarms on, but the raw pair is what makes the alarm
     * actionable (it names the value to raise).  Integer math on unsigned long,
     * so no rounding surprises and no floating point in a stat path.
     */
    __db_msg(env, "%lu/%lu\t%s (%lu%% utilized)", inuse, max, msg, (inuse * 100) / max);
}

/*
 *	Display a big value.
 */
void __db_dl(struct __env *env, const char *msg, unsigned long value)
{
    /*
     * Two formats: if less than 10 million, display as the number, if
     * greater than 10 million display as ###M.
     */
    if (value < 10000000)
        __db_msg(env, "%lu\t%s", value, msg);
    else
        __db_msg(env, "%luM\t%s (%lu)", value / 1000000, msg, value);
}

/*
 *	RFC 0015 S7: the db_stat tag for a subsystem's "region locks" line.
 *
 *	LOCK_REGION_LOCK, TXN_SYSTEM_LOCK and LOG_SYSTEM_LOCK are ONE physical
 *	mutex, renv->mtx_regenv (lock_region.c, txn_region.c and log.c each
 *	copy it into their mtx_region), which is also the primary-region
 *	allocator latch.  So `db_stat -c`, `-t` and `-l` print the same counter
 *	under three names, and G13 and P12 each misattributed it once.  Say so
 *	on the line itself, naming the subsystems that share it AT RUNTIME, by
 *	mutex id: when a subsystem gets its own latch (RFC 0015 M1) it drops out
 *	of the list, and a latch nobody else shares is not tagged at all.
 */
const char *__env_regenv_tag(struct __env *env, db_mutex_t mutex, char *buf, size_t len)
{
    db_mutex_t regenv;

    if (env->env_reginfo == NULL || mutex == MUTEX_INVALID ||
        (regenv = ((REGENV *)env->env_reginfo->primary)->mtx_regenv) != mutex)
        return NULL;
    int lk = env->env_lk_handle != NULL &&
         ((DB_LOCKREGION *)env->env_lk_handle->reginfo.primary)->mtx_region == regenv;
    int tx = env->env_tx_handle != NULL &&
         ((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->mtx_region == regenv;
    int lg = env->env_lg_handle != NULL && ((LOG *)env->env_lg_handle->reginfo.primary)->mtx_region == regenv;
    (void)snprintf(buf, len, "env latch mtx_regenv, shared by%s%s%s", lk ? " lock" : "",
                   tx ? " txn" : "", lg ? " log" : "");
    return buf;
}

/*
 *	Display a big value, and related percentage.
 */
void __db_dl_pct(struct __env *env, const char *msg, unsigned long value, int pct, const char *tag)
{
    struct db_msgbuf mb;

    db_msgbuf_init(&mb);

    /*
     * Two formats: if less than 10 million, display as the number, if
     * greater than 10 million, round it off and display as ###M.
     */
    if (value < 10000000)
        __db_msgadd(env, &mb, "%lu\t%s", value, msg);
    else
        __db_msgadd(env, &mb, "%luM\t%s", (value + 500000) / 1000000, msg);
    if (tag == NULL)
        __db_msgadd(env, &mb, " (%d%%)", pct);
    else
        __db_msgadd(env, &mb, " (%d%% %s)", pct, tag);

    db_msgbuf_flush(env, &mb);
}

/*
 *	Display a big number of bytes.
 */
void __db_dlbytes(struct __env *env, const char *msg, unsigned long gbytes, unsigned long mbytes, unsigned long bytes)
{
    struct db_msgbuf mb;
    const char *sep;

    db_msgbuf_init(&mb);

    /* Normalize the values. */
    while (bytes >= MEGABYTE) {
        ++mbytes;
        bytes -= MEGABYTE;
    }
    while (mbytes >= GIGABYTE / MEGABYTE) {
        ++gbytes;
        mbytes -= GIGABYTE / MEGABYTE;
    }

    if (gbytes == 0 && mbytes == 0 && bytes == 0)
        __db_msgadd(env, &mb, "0");
    else {
        sep = "";
        if (gbytes > 0) {
            __db_msgadd(env, &mb, "%luGB", gbytes);
            sep = " ";
        }
        if (mbytes > 0) {
            __db_msgadd(env, &mb, "%s%luMB", sep, mbytes);
            sep = " ";
        }
        if (bytes >= 1024) {
            __db_msgadd(env, &mb, "%s%luKB", sep, bytes / 1024);
            bytes %= 1024;
            sep = " ";
        }
        if (bytes > 0)
            __db_msgadd(env, &mb, "%s%luB", sep, bytes);
    }

    __db_msgadd(env, &mb, "\t%s", msg);

    db_msgbuf_flush(env, &mb);
}

/*
 *	Print out underlying shared region information.
 */
void __db_print_reginfo(struct __env *env, REGINFO *infop, const char *s, uint32_t flags)
{
    static const FN fn[] = {{REGION_CREATE, "REGION_CREATE"},
                            {REGION_CREATE_OK, "REGION_CREATE_OK"},
                            {REGION_JOIN_OK, "REGION_JOIN_OK"},
                            {REGION_SHARED, "REGION_SHARED"},
                            {0, NULL}};

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "%s REGINFO information:", s);
    stat_print_string(env, "Region type", __reg_type(infop->type));
    stat_print_ulong(env, "Region ID", (unsigned long)infop->id);
    stat_print_string(env, "Region name", infop->name);
    stat_print_pointer(env, "Region address", infop->addr);
    stat_print_pointer(env, "Region allocation head", infop->head);
    stat_print_pointer(env, "Region primary address", infop->primary);
    stat_print_ulong(env, "Region maximum allocation", (unsigned long)infop->max_alloc);
    stat_print_ulong(env, "Region allocated", (unsigned long)infop->allocated);
    __env_alloc_print(infop, flags);

    __db_prflags(env, NULL, infop->flags, fn, NULL, "\tRegion flags");
}

/*
 *	Return the region type string.
 */
static const char *__reg_type(reg_type_t t)
{
    switch (t) {
    case REGION_TYPE_ENV:
        return "Environment";
    case REGION_TYPE_LOCK:
        return "Lock";
    case REGION_TYPE_LOG:
        return "Log";
    case REGION_TYPE_MPOOL:
        return "Mpool";
    case REGION_TYPE_MUTEX:
        return "Mutex";
    case REGION_TYPE_TXN:
        return "Transaction";
    case INVALID_REGION_TYPE:
        return "Invalid";
    }
    return "Unknown";
}

#else /* !HAVE_STATISTICS */

/*
 *	Common error routine when library not built with statistics.
 */
int __db_stat_not_built(const struct __env *env)
{
    __db_errx(env, DB_STR("1554", "Library build did not include statistics support"));
    return DB_OPNOTSUP;
}

int __env_stat_print_pp( DB_ENV *dbenv, uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}
#endif
