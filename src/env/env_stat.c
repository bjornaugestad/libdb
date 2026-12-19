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
#include "dbinc/db_env.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/lock.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

#ifdef HAVE_STATISTICS
static int __env_print_all(ENV *, uint32_t);
static int __env_print_dbenv_all(ENV *, uint32_t);
static int __env_print_env_all(ENV *, uint32_t);
static int __env_print_fh(ENV *);
static int __env_print_stats(ENV *, uint32_t);
static int __env_print_thread(ENV *);
static int __env_stat_print(ENV *, uint32_t);
static const char *__reg_type(reg_type_t);

/*
 *	ENV->stat_print pre/post processor.
 */
int __env_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    ENV_ILLEGAL_BEFORE_OPEN(env, "DB_ENV->stat_print");

    if ((ret = __db_fchk(env, "DB_ENV->stat_print", flags,
                         DB_STAT_ALL | DB_STAT_ALLOC | DB_STAT_CLEAR | DB_STAT_SUBSYSTEM)) != 0)
        return ret;

    ENV_ENTER(env, ip);
    REPLICATION_WRAP(env, (__env_stat_print(env, flags)), 0, ret);
    ENV_LEAVE(env, ip);
    return ret;
}

/*
 *	ENV->stat_print method.
 */
static int __env_stat_print(ENV *env, uint32_t flags)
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
static int __env_print_stats(ENV *env, uint32_t flags)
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
    STAT_HEX("Magic number", renv->magic);
    STAT_LONG("Panic value", renv->panic);
    __db_msg(env, "%d.%d.%d\tEnvironment version", renv->majver, renv->minver, renv->patchver);
    STAT_LONG("Btree version", DB_BTREEVERSION);
    STAT_LONG("Hash version", DB_HASHVERSION);
    STAT_LONG("Lock version", DB_LOCKVERSION);
    STAT_LONG("Log version", DB_LOGVERSION);
    STAT_LONG("Queue version", DB_QAMVERSION);
    STAT_LONG("Sequence version", DB_SEQUENCE_VERSION);
    STAT_LONG("Txn version", DB_TXNVERSION);
    __db_msg(env, "%.24s\tCreation time", __os_ctime(&renv->timestamp, time_buf));
    STAT_HEX("Environment ID", renv->envid);
    /* RFC 0015 S7: say which subsystem latches alias this mutex. */
    (void)snprintf(
        tagbuf, sizeof(tagbuf), "Primary region allocation and reference count mutex (%s)",
        __env_regenv_tag(env, renv->mtx_regenv, lbuf, sizeof(lbuf)) == NULL ? "not shared" : lbuf);
    __mutex_print_debug_single(env, tagbuf, renv->mtx_regenv, flags);
    STAT_LONG("References", renv->refcnt);
    __db_dlbytes(env, "Current region size", (unsigned long)0, (unsigned long)0, (unsigned long)infop->rp->size);
    __db_dlbytes(env, "Maximum region size", (unsigned long)0, (unsigned long)0, (unsigned long)infop->rp->max);

    return 0;
}

/*
 *	Display the debugging environment statistics.
 */
static int __env_print_all(ENV *env, uint32_t flags)
{
    int ret, t_ret;

    /*
     * There are two structures -- DB_ENV and ENV.
     */
    ret = __env_print_dbenv_all(env, flags);
    if ((t_ret = __env_print_env_all(env, flags)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Display the debugging environment statistics.
 */
static int __env_print_dbenv_all(ENV *env, uint32_t flags)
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
    DB_MSGBUF mb;
    char **p;

    DB_ENV *dbenv = env->env_dbenv;
    db_msgbuf_init(&mb);

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    STAT_POINTER("ENV", dbenv->env);
    __mutex_print_debug_single(env, "DB_ENV handle mutex", dbenv->mtx_db_env, flags);
    STAT_ISSET("Errcall", dbenv->db_errcall);
    STAT_ISSET("Errfile", dbenv->db_errfile);
    STAT_STRING("Errpfx", dbenv->db_errpfx);
    STAT_ISSET("Msgfile", dbenv->db_msgfile);
    STAT_ISSET("Msgcall", dbenv->db_msgcall);

    STAT_ISSET("AppDispatch", dbenv->app_dispatch);
    STAT_ISSET("Event", dbenv->db_event_func);
    STAT_ISSET("Feedback", dbenv->db_feedback);
    STAT_ISSET("Panic", dbenv->db_paniccall);
    STAT_ISSET("IsAlive", dbenv->is_alive);
    STAT_ISSET("ThreadId", dbenv->thread_id);
    STAT_ISSET("ThreadIdString", dbenv->thread_id_string);

    STAT_STRING("Log dir", dbenv->db_log_dir);
    STAT_STRING("Metadata dir", dbenv->db_md_dir);
    STAT_STRING("Tmp dir", dbenv->db_tmp_dir);
    if (dbenv->db_data_dir == NULL)
        STAT_ISSET("Data dir", dbenv->db_data_dir);
    else {
        for (p = dbenv->db_data_dir; *p != NULL; ++p)
            __db_msgadd(env, &mb, "%s\tData dir", *p);
        db_msgbuf_flush(env, &mb);
    }

    STAT_STRING("Intermediate directory mode", dbenv->intermediate_dir_mode);

    STAT_LONG("Shared memory key", dbenv->shm_key);

    STAT_ISSET("Password", dbenv->passwd);

    STAT_ISSET("App private", dbenv->app_private);
    STAT_ISSET("Api1 internal", dbenv->api1_internal);
    STAT_ISSET("Api2 internal", dbenv->api2_internal);

    __db_prflags(env, NULL, dbenv->verbose, vfn, NULL, "\tVerbose flags");

    STAT_ULONG("Mutex align", dbenv->mutex_align);
    STAT_ULONG("Mutex cnt", dbenv->mutex_cnt);
    STAT_ULONG("Mutex inc", dbenv->mutex_inc);
    STAT_ULONG("Mutex tas spins", dbenv->mutex_tas_spins);

    STAT_ISSET("Lock conflicts", dbenv->lk_conflicts);
    STAT_LONG("Lock modes", dbenv->lk_modes);
    STAT_ULONG("Lock detect", dbenv->lk_detect);
    STAT_ULONG("Lock init", dbenv->lk_init);
    STAT_ULONG("Lock init lockers", dbenv->lk_init_lockers);
    STAT_ULONG("Lock init objects", dbenv->lk_init_objects);
    STAT_ULONG("Lock max", dbenv->lk_max);
    STAT_ULONG("Lock max lockers", dbenv->lk_max_lockers);
    STAT_ULONG("Lock max objects", dbenv->lk_max_objects);
    STAT_ULONG("Lock partitions", dbenv->lk_partitions);
    STAT_ULONG("Lock object hash table size", dbenv->object_t_size);
    STAT_ULONG("Lock timeout", dbenv->lk_timeout);

    STAT_ULONG("Log bsize", dbenv->lg_bsize);
    STAT_FMT("Log file mode", "%#o", int, dbenv->lg_filemode);
    STAT_ULONG("Log region max", dbenv->lg_regionmax);
    STAT_ULONG("Log size", dbenv->lg_size);

    STAT_ULONG("Cache GB", dbenv->mp_gbytes);
    STAT_ULONG("Cache B", dbenv->mp_bytes);
    STAT_ULONG("Cache max GB", dbenv->mp_max_gbytes);
    STAT_ULONG("Cache max B", dbenv->mp_max_bytes);
    STAT_ULONG("Cache mmap size", dbenv->mp_mmapsize);
    STAT_ULONG("Cache max open fd", dbenv->mp_maxopenfd);
    STAT_ULONG("Cache max write", dbenv->mp_maxwrite);
    STAT_ULONG("Cache number", dbenv->mp_ncache);
    STAT_ULONG("Cache max write sleep", dbenv->mp_maxwrite_sleep);

    STAT_ULONG("Txn init", dbenv->tx_init);
    STAT_ULONG("Txn max", dbenv->tx_max);
    STAT_ULONG("Txn timestamp", dbenv->tx_timestamp);
    STAT_ULONG("Txn timeout", dbenv->tx_timeout);

    STAT_ULONG("Thread count", dbenv->thr_max);

    STAT_ISSET("Registry", dbenv->registry);
    STAT_ULONG("Registry offset", dbenv->registry_off);
    STAT_ULONG("Registry timeout", dbenv->envreg_timeout);

    __db_prflags(env, NULL, env_get_flags(env), db_env_fn, NULL, "\tPublic environment flags");

    return 0;
}

/*
 *	Display the debugging environment statistics.
 */
static int __env_print_env_all(ENV *env, uint32_t flags)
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
    STAT_POINTER("DB_ENV", env->env_dbenv);
    __mutex_print_debug_single(env, "ENV handle mutex", env->env_mtx_env, flags);

    STAT_STRING("Home", env->env_db_home);
    __db_prflags(env, NULL, env->env_open_flags, ofn, NULL, "\tOpen flags");
    STAT_FMT("Mode", "%#o", int, env->env_db_mode);

    STAT_ULONG("Pid cache", env->env_pid_cache);

    STAT_ISSET("Lockfhp", env->env_lockfhp);

    STAT_ISSET("Locker", env->env_lref);

    STAT_ISSET("Internal recovery table", env->env_recover_dtab.int_dispatch);
    STAT_ULONG("Number of recovery table slots", env->env_recover_dtab.int_size);
    STAT_ISSET("External recovery table", env->env_recover_dtab.ext_dispatch);
    STAT_ULONG("Number of recovery table slots", env->env_recover_dtab.ext_size);

    STAT_ULONG("Thread hash buckets", env->env_thr_nbucket);
    STAT_ISSET("Thread hash table", env->env_thr_hashtab);

    __mutex_print_debug_single(env, "ENV list of struct __db handles mutex", env->env_mtx_dblist, flags);
    STAT_LONG("struct __db reference count", env->env_db_ref);

    __mutex_print_debug_single(env, "MT mutex", env->env_mtx_mt, flags);

    STAT_ISSET("Crypto handle", env->env_crypto_handle);
    STAT_ISSET("Lock handle", env->env_lk_handle);
    STAT_ISSET("Log handle", env->env_lg_handle);
    STAT_ISSET("Cache handle", env->env_mp_handle);
    STAT_ISSET("Mutex handle", env->env_mutex_handle);
    STAT_ISSET("Replication handle", env->env_rep_handle);
    STAT_ISSET("Txn handle", env->env_tx_handle);

    STAT_ISSET("User copy", env->dbt_usercopy);

    STAT_LONG("Test abort", env->test_abort);
    STAT_LONG("Test check", env->test_check);
    STAT_LONG("Test copy", env->test_copy);

    __db_prflags(env, NULL, env_get_flags(env), env_fn, NULL, "\tPrivate environment flags");

    __db_print_reginfo(env, infop, "Primary", flags);
    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "Per region database environment information:");
    for (rp = R_ADDR(infop, renv->region_off), i = 0; i < renv->region_cnt; ++i, ++rp) {
        if (rp->id == INVALID_REGION_ID)
            continue;
        __db_msg(env, "%s Region:", __reg_type(rp->type));
        STAT_LONG("Region ID", rp->id);
        STAT_LONG("Segment ID", rp->segid);
        __db_dlbytes(env, "Size", (unsigned long)0, (unsigned long)0, (unsigned long)rp->size);
    }
    __db_prflags(env, NULL, renv->init_flags, ofn, NULL, "\tInitialization flags");
    STAT_ULONG("Region slots", renv->region_cnt);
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
static int __env_print_thread(ENV *env)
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
    STAT_ULONG("Thread blocks allocated", thread->thr_count);
    STAT_ULONG("Thread allocation threshold", thread->thr_max);
    STAT_ULONG("Thread hash buckets", thread->thr_nbucket);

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
static int __env_print_fh(ENV *env)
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
void __db_print_fh(ENV *env, const char *tag, DB_FH *fh, uint32_t flags)
{
    static const FN fn[] = {{DB_FH_NOSYNC, "DB_FH_NOSYNC"},
                            {DB_FH_OPENED, "DB_FH_OPENED"},
                            {DB_FH_UNLINK, "DB_FH_UNLINK"},
                            {0, NULL}};

    if (fh == NULL) {
        STAT_ISSET(tag, fh);
        return;
    }

    STAT_STRING("file-handle.file name", fh->name);

    __mutex_print_debug_single(env, "file-handle.mutex", fh->mtx_fh, flags);

    STAT_LONG("file-handle.reference count", fh->ref);
    STAT_LONG("file-handle.file descriptor", fh->fd);

    STAT_ULONG("file-handle.page number", fh->pgno);
    STAT_ULONG("file-handle.page size", fh->pgsize);
    STAT_ULONG("file-handle.page offset", fh->offset);

    STAT_ULONG("file-handle.seek count", fh->seek_count);
    STAT_ULONG("file-handle.read count", fh->read_count);
    STAT_ULONG("file-handle.write count", fh->write_count);

    __db_prflags(env, NULL, fh->flags, fn, NULL, "\tfile-handle.flags");
}

/*
 *	Print out a file ID.
 */
void __db_print_fileid(ENV *env, uint8_t *id, const char *suffix)
{
    DB_MSGBUF mb;
    int i;

    if (id == NULL) {
        STAT_ISSET("ID", id);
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
void __db_util_pct(ENV *env, const char *msg, unsigned long inuse, unsigned long max)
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
void __db_dl(ENV *env, const char *msg, unsigned long value)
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
const char *__env_regenv_tag(ENV *env, db_mutex_t mutex, char *buf, size_t len)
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
void __db_dl_pct(ENV *env, const char *msg, unsigned long value, int pct, const char *tag)
{
    DB_MSGBUF mb;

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
void __db_dlbytes(ENV *env, const char *msg, unsigned long gbytes, unsigned long mbytes, unsigned long bytes)
{
    DB_MSGBUF mb;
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
void __db_print_reginfo(ENV *env, REGINFO *infop, const char *s, uint32_t flags)
{
    static const FN fn[] = {{REGION_CREATE, "REGION_CREATE"},
                            {REGION_CREATE_OK, "REGION_CREATE_OK"},
                            {REGION_JOIN_OK, "REGION_JOIN_OK"},
                            {REGION_SHARED, "REGION_SHARED"},
                            {0, NULL}};

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "%s REGINFO information:", s);
    STAT_STRING("Region type", __reg_type(infop->type));
    STAT_ULONG("Region ID", infop->id);
    STAT_STRING("Region name", infop->name);
    STAT_POINTER("Region address", infop->addr);
    STAT_POINTER("Region allocation head", infop->head);
    STAT_POINTER("Region primary address", infop->primary);
    STAT_ULONG("Region maximum allocation", infop->max_alloc);
    STAT_ULONG("Region allocated", infop->allocated);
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
int __db_stat_not_built(ENV *env)
{
    __db_errx(env, DB_STR("1554", "Library build did not include statistics support"));
    return DB_OPNOTSUP;
}

int __env_stat_print_pp( DB_ENV *dbenv, uint32_t flags)
{
    return (__db_stat_not_built(dbenv->env));
}
#endif
