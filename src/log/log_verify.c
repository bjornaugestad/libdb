#include "dbinc/db_dbt.h"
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
#include "dbinc/db_log_cursor.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/fop.h"
#include "dbinc/hash.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"

#include "dbinc/log_verify.h"

#define FIRST_OFFSET(env) (sizeof(LOGP) + (env_crypto_on(env) ? HDR_CRYPTO_SZ : HDR_NORMAL_SZ))

static int __env_init_verify(struct __env *, uint32_t, DB_DISTAB *);

int __log_verify_pp(DB_ENV *dbenv, const DB_LOG_VERIFY_CONFIG *lvconfig)
{
    int lsnrg, ret, timerg;
    DB_THREAD_INFO *ip;

    lsnrg = ret = timerg = 0;
    const char *phome = NULL;

    if (!lsn_is_zero(lvconfig->start_lsn) || !lsn_is_zero(lvconfig->end_lsn))
        lsnrg = 1;
    if (lvconfig->start_time != 0 || lvconfig->end_time != 0)
        timerg = 1;

    if ((!lsn_is_zero(lvconfig->start_lsn) && lvconfig->start_time != 0) ||
        (!lsn_is_zero(lvconfig->end_lsn) && lvconfig->end_time != 0) || (lsnrg && timerg)) {
        __db_errx(dbenv->env,
                  DB_STR("2501", "Set either an lsn range or a time range to verify logs "
                                 "in the range, don't mix time and lsn."));
        ret = EINVAL;
        goto err;
    }
    phome = dbenv->env->env_db_home;
    if (phome != NULL && lvconfig->temp_envhome != NULL &&
        strcmp(phome, lvconfig->temp_envhome) == 0) {
        __db_errx(dbenv->env, "Environment home for log verification internal use "
                              "overlaps with that of the environment to verify.");
        ret = EINVAL;
        goto err;
    }

    int enter_ret = env_enter(dbenv->env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    DB_LOG_VERIFY_CONFIG config = *lvconfig;
    ret = __log_verify(dbenv, &config, ip);
    env_leave(dbenv->env, ip);
err:
    return ret;
}

int __log_verify(DB_ENV *dbenv, DB_LOG_VERIFY_CONFIG *lvconfig, DB_THREAD_INFO *ip)
{

    uint32_t logcflag, max_fileno;
    struct db_dbt data;
    DB_DISTAB dtab;
    struct db_lsn key, start, start2, stop, stop2, verslsn;
    uint32_t newversion, version;
    int cmp, fwdscroll, goprev, ret, tret;
    DB_LOG_VRFY_INFO *logvrfy_hdl = NULL;

    const char *okmsg = NULL;
    fwdscroll = 1;
    max_fileno = (uint32_t)-1;
    goprev = 0;
    struct __env *env = dbenv->env;
    struct db_log_cursor *logc = NULL;
    memset(&dtab, 0, sizeof(dtab));
    memset(&data, 0, sizeof(data));
    version = newversion = 0;
    lsn_set_zero(&verslsn);
    memset(&start, 0, sizeof(struct db_lsn));
    memset(&start2, 0, sizeof(struct db_lsn));
    memset(&stop, 0, sizeof(struct db_lsn));
    memset(&stop2, 0, sizeof(struct db_lsn));
    memset(&key, 0, sizeof(struct db_lsn));
    memset(&verslsn, 0, sizeof(struct db_lsn));

    start = lvconfig->start_lsn;
    stop = lvconfig->end_lsn;
    time_t starttime = lvconfig->start_time;
    time_t endtime = lvconfig->end_time;

    ret = __create_log_vrfy_info(lvconfig, &logvrfy_hdl, ip);
    if (ret != 0)
        goto err;
    logvrfy_hdl->lv_config = lvconfig;
    if (lvconfig->continue_after_fail)
        f_set(&logvrfy_hdl->flags, DB_LOG_VERIFY_CAF);
    if (lvconfig->verbose)
        f_set(&logvrfy_hdl->flags, DB_LOG_VERIFY_VERBOSE);

    /* Allocate a log cursor. */
    ret = __log_cursor(dbenv->env, &logc);
    if (ret != 0) {
        __db_err(dbenv->env, ret, "DB_ENV->log_cursor");
        goto err;
    }
    /* Ignore failed chksum and go on with next one. */
    f_set(&(logc->env->env_lg_handle)->flags, DBLOG_VERIFYING);

    /* Only scan the range that we want to verify. */
    if (fwdscroll) {
        if (lsn_is_zero(stop)) {
            logcflag = DB_LAST;
            key.file = key.offset = 0;
        } else {
            key = stop;
            logcflag = DB_SET;
        }
        logvrfy_hdl->flags |= DB_LOG_VERIFY_FORWARD;
        goto startscroll;
    }

vrfyscroll:

    /*
     * Initialize version to 0 so that we get the
     * correct version right away.
     */
    version = 0;
    lsn_set_zero(&verslsn);

    /*
     * In the log verification config struct, start_lsn and end_lsn have
     * higher priority than start_time and end_time, and you can specify
     * either lsn or time to start/stop verification.
     */
    if (starttime != 0 || endtime != 0) {
        ret = __find_lsnrg_by_timerg(logvrfy_hdl, starttime, endtime, &start2, &stop2);
        if (ret != 0)
            goto err;
        lvconfig->start_lsn = start = start2;
        lvconfig->end_lsn = stop = stop2;
    }

    if (lsn_is_zero(start)) {
        logcflag = DB_FIRST;
        key.file = key.offset = 0;
    } else {
        key = start;
        logcflag = DB_SET;
        f_set(&logvrfy_hdl->flags, DB_LOG_VERIFY_PARTIAL);
    }
    goprev = 0;

    /*
     * So far we only support verifying a specific db file. The config's
     * dbfile must be prefixed with the data directory if it's not in
     * environment home directory.
     */
    if (lvconfig->dbfile != NULL) {
        f_set(&logvrfy_hdl->flags, DB_LOG_VERIFY_DBFILE | DB_LOG_VERIFY_PARTIAL);
        ret = __set_logvrfy_dbfuid(logvrfy_hdl);
        if (ret != 0)
            goto err;
    }

startscroll:

    memset(&data, 0, sizeof(data));

    for (;;) {

        /*
         * We may have reached beyond the range we're verifying.
         */
        if (!fwdscroll && !lsn_is_zero(stop)) {
            cmp = log_compare(&key, &stop);
            if (cmp > 0)
                break;
        }
        if (fwdscroll && !lsn_is_zero(start)) {
            cmp = log_compare(&key, &start);
            if (cmp < 0)
                break;
        }

        ret = __logc_get(logc, &key, &data, logcflag);
        if (ret != 0) {
            if (ret == DB_NOTFOUND) {
                /* We may not start from the first log file. */
                if (logcflag == DB_PREV && key.file > 1)
                    f_set(&logvrfy_hdl->flags, DB_LOG_VERIFY_PARTIAL);
                break;
            }
            __db_err(dbenv->env, ret, "DB_LOGC->get");
            /*
             * When go beyond valid lsn range, we may get other
             * error values than DB_NOTFOUND.
             */
            goto out;
        }

        if (logcflag == DB_SET) {
            if (goprev)
                logcflag = DB_PREV;
            else
                logcflag = DB_NEXT;
        } else if (logcflag == DB_LAST) {
            logcflag = DB_PREV;
            max_fileno = key.file;
        } else if (logcflag == DB_FIRST)
            logcflag = DB_NEXT;

        if (key.file != verslsn.file) {
            /*
             * If our log file changed, we need to see if the
             * version of the log file changed as well.
             * If it changed, reset the print table.
             */
            ret = __logc_version(logc, &newversion);
            if (ret != 0) {
                __db_err(dbenv->env, ret, "DB_LOGC->version");
                goto err;
            }
            if (version != newversion) {
                version = newversion;
                if (!IS_LOG_VRFY_SUPPORTED(version)) {
                    __db_msg(dbenv->env,
                             DB_STR_A("2502",
                                      "[%lu][%lu] Unsupported version of log file, "
                                      "log file number: %u, log file version: %u, "
                                      "supported log version: %u.",
                                      "%lu %lu %u %u %u"),
                             (unsigned long)key.file, (unsigned long)key.offset, key.file, version,
                             DB_LOGVERSION);
                    if (logcflag == DB_NEXT) {
                        key.file += 1;
                        if (key.file > max_fileno)
                            break;
                        /*
                 * Txns don't span log versions, no need to
                 * set DB_LOG_VERIFY_PARTIAL here.
                 */
                    } else {
                        goprev = 1;
                        key.file -= 1;
                        if (key.file == 0)
                            break;
                    }
                    key.offset = FIRST_OFFSET(env);
                    logcflag = DB_SET;
                    continue;
                }
                ret = __env_init_verify(env, version, &dtab);
                if (ret != 0) {
                    __db_err(dbenv->env, ret, DB_STR("2503", "callback: initialization"));
                    goto err;
                }
            }
            verslsn = key;
        }

        ret = __db_dispatch(dbenv->env, &dtab, &data, &key, DB_TXN_LOG_VERIFY, logvrfy_hdl);

        if (!fwdscroll && ret != 0) {
            if (!f_isset(logvrfy_hdl->flags, DB_LOG_VERIFY_CAF)) {
                __db_err(dbenv->env, ret, "[%lu][%lu] __db_dispatch", (unsigned long)key.file,
                         (unsigned long)key.offset);
                goto err;
            } else
                f_set(&logvrfy_hdl->flags, DB_LOG_VERIFY_ERR);
        }
    }

    if (fwdscroll) {
        fwdscroll = 0;
        f_clear(&logvrfy_hdl->flags, DB_LOG_VERIFY_FORWARD);
        goto vrfyscroll;
    }
out:
    /*
     * When we arrive here ret can be 0 or errors returned by struct db_log_cursor->get,
     * all which we have already handled. So we clear ret.
     */
    ret = 0;

    /* If continuing after fail, we can complete the entire log. */
    if (f_isset(logvrfy_hdl->flags, DB_LOG_VERIFY_ERR) || f_isset(logvrfy_hdl->flags, DB_LOG_VERIFY_INTERR))
        ret = DB_LOG_VERIFY_BAD;
    /*
     * This function can be called when the environment is alive, so
     * there can be active transactions.
     */
    __db_log_verify_global_report(logvrfy_hdl);
    if (ret == DB_LOG_VERIFY_BAD)
        okmsg = DB_STR_P("FAILED");
    else {
        DB_ASSERT(dbenv->env, ret == 0);
        okmsg = DB_STR_P("SUCCEEDED");
    }

    __db_msg(dbenv->env, DB_STR_A("2504", "Log verification ended and %s.", "%s"), okmsg);

err:
    if (logc != NULL)
        (void)__logc_close(logc);
    if ((tret = __destroy_log_vrfy_info(logvrfy_hdl)) != 0 && ret == 0)
        ret = tret;
    if (dtab.int_dispatch)
        free(dtab.int_dispatch);
    if (dtab.ext_dispatch)
        free(dtab.ext_dispatch);

    return ret;
}

/*
 * __env_init_verify--
 */
static int __env_init_verify(struct __env *env, uint32_t version, DB_DISTAB *dtabp)
{
    int ret;

    /*
     * We need to prime the print table with the current print
     * functions.  Then we overwrite only specific entries based on
     * each previous version we support.
     */
    ret = __bam_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
    ret = __crdel_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
    ret = __db_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
    ret = __dbreg_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
    ret = __fop_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
#ifdef HAVE_HASH
    ret = __ham_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
#endif
#ifdef HAVE_HEAP
    ret = __heap_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
#endif
#ifdef HAVE_QUEUE
    ret = __qam_init_verify(env, dtabp);
    if (ret != 0)
        goto err;
#endif
    ret = __txn_init_verify(env, dtabp);
    if (ret != 0)
        goto err;

    switch (version) {
    case DB_LOGVERSION:
        ret = 0;
        break;

    default:
        __db_errx(env, DB_STR_A("2505", "Not supported version %lu", "%lu"), (unsigned long)version);
        ret = EINVAL;
        break;
    }
err:
    return ret;
}

/*
 *      Wrapper function for APIs of other languages, like java/c# and
 *      script languages. It's much easier to implement the swig layer
 *      when we split up the C structure.
 */
int __log_verify_wrap(struct __env *env, const char *envhome, uint32_t cachesize, const char *dbfile,
    const char *dbname, time_t stime, time_t etime, uint32_t stfile, uint32_t stoffset,
    uint32_t efile, uint32_t eoffset, int caf, int verbose)
{
    DB_LOG_VERIFY_CONFIG cfg;

    memset(&cfg, 0, sizeof(cfg));
    cfg.cachesize = cachesize;
    cfg.temp_envhome = envhome;
    cfg.dbfile = dbfile;
    cfg.dbname = dbname;
    cfg.start_time = stime;
    cfg.end_time = etime;
    cfg.start_lsn.file = stfile;
    cfg.start_lsn.offset = stoffset;
    cfg.end_lsn.file = efile;
    cfg.end_lsn.offset = eoffset;
    cfg.continue_after_fail = caf;
    cfg.verbose = verbose;

    return __log_verify_pp(env->env_dbenv, &cfg);
}
