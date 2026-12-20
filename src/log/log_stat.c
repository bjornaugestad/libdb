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
#include "dbinc/db_stat_print.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"

#ifdef HAVE_STATISTICS
static int __log_print_all(ENV *, uint32_t);
static int __log_print_stats(ENV *, uint32_t);
static int __log_stat(ENV *, struct db_log_stat **, uint32_t);

/*
 *	DB_ENV->log_stat pre/post processing.
 */
int __log_stat_pp(DB_ENV *dbenv, struct db_log_stat **statp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_stat", DB_INIT_LOG);

    if ((ret = __db_fchk(env, "DB_ENV->log_stat", flags, DB_STAT_CLEAR)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__log_stat(env, statp, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	DB_ENV->log_stat.
 */
static int __log_stat(ENV *env, struct db_log_stat **statp, uint32_t flags)
{
    struct db_log_stat *stats;
    int ret;

    *statp = NULL;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    ret = __os_umalloc(env, sizeof(struct db_log_stat), &stats);
    if (ret != 0)
        return ret;

    /* Copy out the global statistics. */
    LOG_SYSTEM_LOCK(env);
    *stats = lp->stat;
    if (flags_isset(flags, DB_STAT_CLEAR))
        memset(&lp->stat, 0, sizeof(lp->stat));

    stats->st_magic = lp->persist.magic;
    stats->st_version = lp->persist.version;
    stats->st_mode = lp->filemode;
    stats->st_lg_bsize = lp->buffer_size;
    stats->st_lg_size = lp->log_nsize;

    __mutex_set_wait_info(env, lp->mtx_region, &stats->st_region_wait, &stats->st_region_nowait);
    if (flags_isset(flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM) == DB_STAT_CLEAR)
        __mutex_clear(env, lp->mtx_region);
    stats->st_regsize = dblp->reginfo.rp->size;

    stats->st_cur_file = lp->lsn.file;
    stats->st_cur_offset = lp->lsn.offset;
    stats->st_disk_file = lp->s_lsn.file;
    stats->st_disk_offset = lp->s_lsn.offset;

    LOG_SYSTEM_UNLOCK(env);

    *statp = stats;
    return 0;
}

/*
 *	DB_ENV->log_stat_print pre/post processing.
 */
int __log_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_stat_print", DB_INIT_LOG);

    if ((ret = __db_fchk(env, "DB_ENV->log_stat_print", flags,
                         DB_STAT_ALL | DB_STAT_ALLOC | DB_STAT_CLEAR)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__log_stat_print(env, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	DB_ENV->log_stat_print method.
 */
int __log_stat_print(ENV *env, uint32_t flags)
{
    int ret;

    uint32_t orig_flags = flags;
    flags_clear(&flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM);
    if (flags == 0 || flags_isset(flags, DB_STAT_ALL)) {
        ret = __log_print_stats(env, orig_flags);
        if (flags == 0 || ret != 0)
            return ret;
    }

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __log_print_all(env, orig_flags)) != 0)
        return ret;

    return 0;
}

/*
 *	Display default log region statistics.
 */
static int __log_print_stats(ENV *env, uint32_t flags)
{
    struct db_log_stat *sp;
    int ret;
    char tagbuf[80];

    ret = __log_stat(env, &sp, flags);
    if (ret != 0)
        return ret;

    if (flags_isset(flags, DB_STAT_ALL))
        __db_msg(env, "Default logging region information:");
    stat_print_hex(env, "Log magic number", (unsigned long)sp->st_magic);
    stat_print_ulong(env, "Log version number", (unsigned long)sp->st_version);
    __db_dlbytes(env, "Log record cache size", (unsigned long)0, (unsigned long)0, (unsigned long)sp->st_lg_bsize);
    __db_msg(env, "%#o\tLog file mode", sp->st_mode);
    if (sp->st_lg_size % MEGABYTE == 0)
        __db_msg(env, "%luMb\tCurrent log file size", (unsigned long)sp->st_lg_size / MEGABYTE);
    else if (sp->st_lg_size % 1024 == 0)
        __db_msg(env, "%luKb\tCurrent log file size", (unsigned long)sp->st_lg_size / 1024);
    else
        __db_msg(env, "%lu\tCurrent log file size", (unsigned long)sp->st_lg_size);
    __db_dl(env, "Initial fileid allocation", (unsigned long)sp->st_fileid_init);
    __db_dl(env, "Current fileids in use", (unsigned long)sp->st_nfileid);
    __db_dl(env, "Maximum fileids used", (unsigned long)sp->st_maxnfileid);
    __db_dl(env, "Records entered into the log", (unsigned long)sp->st_record);
    __db_dlbytes(env, "Log bytes written", (unsigned long)0, (unsigned long)sp->st_w_mbytes,
                 (unsigned long)sp->st_w_bytes);
    __db_dlbytes(env, "Log bytes written since last checkpoint", (unsigned long)0,
                 (unsigned long)sp->st_wc_mbytes, (unsigned long)sp->st_wc_bytes);
    __db_dl(env, "Total log file I/O writes", (unsigned long)sp->st_wcount);
    __db_dl(env, "Total log file I/O writes due to overflow", (unsigned long)sp->st_wcount_fill);
    __db_dl(env, "Total log file flushes", (unsigned long)sp->st_scount);
    __db_dl(env, "Total log file I/O reads", (unsigned long)sp->st_rcount);
    stat_print_ulong(env, "Current log file number", (unsigned long)sp->st_cur_file);
    stat_print_ulong(env, "Current log file offset", (unsigned long)sp->st_cur_offset);
    stat_print_ulong(env, "On-disk log file number", (unsigned long)sp->st_disk_file);
    stat_print_ulong(env, "On-disk log file offset", (unsigned long)sp->st_disk_offset);

    __db_dl(env, "Maximum commits in a log flush", (unsigned long)sp->st_maxcommitperflush);
    __db_dl(env, "Minimum commits in a log flush", (unsigned long)sp->st_mincommitperflush);

    __db_dlbytes(env, "Region size", (unsigned long)0, (unsigned long)0, (unsigned long)sp->st_regsize);
    __db_dl_pct(env, "The number of region locks that required waiting", (unsigned long)sp->st_region_wait,
                DB_PCT(sp->st_region_wait, sp->st_region_wait + sp->st_region_nowait),
                __env_regenv_tag(env, ((LOG *)env->env_lg_handle->reginfo.primary)->mtx_region, tagbuf,
                                 sizeof(tagbuf)));

    free(sp);

    return 0;
}

/*
 *	Display debugging log region statistics.
 */
static int __log_print_all(ENV *env, uint32_t flags)
{
    static const FN fn[] = {{DBLOG_RECOVER, "DBLOG_RECOVER"},
                            {DBLOG_FORCE_OPEN, "DBLOG_FORCE_OPEN"},
                            {DBLOG_AUTOREMOVE, "DBLOG_AUTOREMOVE"},
                            {DBLOG_DIRECT, "DBLOG_DIRECT"},
                            {DBLOG_DSYNC, "DBLOG_DSYNC"},
                            {DBLOG_FORCE_OPEN, "DBLOG_FORCE_OPEN"},
                            {DBLOG_INMEMORY, "DBLOG_INMEMORY"},
                            {DBLOG_OPENFILES, "DBLOG_OPENFILES"},
                            {DBLOG_RECOVER, "DBLOG_RECOVER"},
                            {DBLOG_ZERO, "DBLOG_ZERO"},
                            {0, NULL}};

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = (LOG *)dblp->reginfo.primary;

    LOG_SYSTEM_LOCK(env);

    __db_print_reginfo(env, &dblp->reginfo, "Log", flags);

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "DB_LOG handle information:");
    __mutex_print_debug_single(env, "DB_LOG handle mutex", dblp->mtx_dbreg, flags);
    stat_print_ulong(env, "Log file name", (unsigned long)dblp->lfname);
    __db_print_fh(env, "Log file handle", dblp->lfhp, flags);
    __db_prflags(env, NULL, dblp->flags, fn, NULL, "\tFlags");

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "LOG handle information:");
    __mutex_print_debug_single(env, "LOG region mutex", lp->mtx_region, flags);
    __mutex_print_debug_single(env, "File name list mutex", lp->mtx_filelist, flags);

    stat_print_hex(env, "persist.magic", (unsigned long)lp->persist.magic);
    stat_print_ulong(env, "persist.version", (unsigned long)lp->persist.version);
    __db_dlbytes(env, "persist.log_size", (unsigned long)0, (unsigned long)0, lp->persist.log_size);
    stat_print_octal(env, "log file permissions mode", (unsigned long)lp->filemode);
    stat_print_lsn(env, "current file offset LSN", &lp->lsn);
    stat_print_lsn(env, "first buffer byte LSN", &lp->lsn);
    stat_print_ulong(env, "current buffer offset", (unsigned long)lp->b_off);
    stat_print_ulong(env, "current file write offset", (unsigned long)lp->w_off);
    stat_print_ulong(env, "length of last record", (unsigned long)lp->len);
    stat_print_long(env, "log flush in progress", (long)lp->in_flush);
    __mutex_print_debug_single(env, "Log flush mutex", lp->mtx_flush, flags);

    stat_print_lsn(env, "last sync LSN", &lp->s_lsn);

    /*
     * Don't display the replication fields here, they're displayed as part
     * of the replication statistics.
     */

    stat_print_lsn(env, "cached checkpoint LSN", &lp->cached_ckp_lsn);

    __db_dlbytes(env, "log buffer size", (unsigned long)0, (unsigned long)0, lp->buffer_size);
    __db_dlbytes(env, "log file size", (unsigned long)0, (unsigned long)0, lp->log_size);
    __db_dlbytes(env, "next log file size", (unsigned long)0, (unsigned long)0, lp->log_nsize);

    stat_print_ulong(env, "transactions waiting to commit", (unsigned long)lp->ncommit);
    stat_print_lsn(env, "LSN of first commit", &lp->t_lsn);

    LOG_SYSTEM_UNLOCK(env);

    return 0;
}

#else /* !HAVE_STATISTICS */

int __log_stat_pp(DB_ENV *dbenv, struct db_log_stat **statp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}

int __log_stat_print_pp(DB_ENV *dbenv, uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}
#endif
