#include "dbinc/db_dbt.h"
#include <errno.h>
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

#include "db_int.h"
#include "dbinc/db_preplist.h"
#include "dbinc/db_log_cursor.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/txn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_dispatch.h"
#include "dbinc_auto/db_auto.h"
#include "dbinc_auto/crdel_auto.h"
#include "dbinc_auto/db_ext.h"

/*
 *	struct __env->txn_recover pre/post processing.
 */
int __txn_recover_pp(DB_ENV *dbenv, struct db_preplist *preplist, long count, long *retp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_txn_on(env))
        return __env_not_config(env, "txn_recover", DB_INIT_TXN);

    if (f_isset(((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->flags, TXN_IN_RECOVERY)) {
        __db_errx(env, DB_STR("4505", "operation not permitted while in recovery"));
        return EINVAL;
    }

    if (flags != DB_FIRST && flags != DB_NEXT)
        return (__db_ferr(env, "DB_ENV->txn_recover", 0));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__txn_recover(env, preplist, count, retp, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->txn_recover.
 */
int __txn_recover(struct __env *env, struct db_preplist *txns, long count, long *retp, uint32_t flags)
{
    /*
     * Public API to retrieve the list of prepared, but not yet committed
     * transactions.  See __txn_get_prepared for details.  This function
     * and __db_xa_recover both wrap that one.
     */
    return (__txn_get_prepared(env, NULL, txns, count, retp, flags));
}

/*
 *      Returns a list of prepared (and for XA, heuristically completed)
 *      transactions (less than or equal to the count parameter).  One of
 *      xids or txns must be set to point to an array of the appropriate type.
 *      The count parameter indicates the number of entries in the xids and/or
 *      txns array. The retp parameter will be set to indicate the number of
 *      entries returned in the xids/txns array.  Flags indicates the operation,
 *      one of DB_FIRST or DB_NEXT.
 */
int __txn_get_prepared(
    struct __env *env,
    XID *xids,
    struct db_preplist *txns,
    long count, /* This is long for XA compatibility. */
    long *retp,
    uint32_t flags)
{
    struct db_lsn min;
    DB_THREAD_INFO *ip;
    TXN_DETAIL *td;
    long i;
    int restored, ret;

    *retp = 0;
    lsn_set_max(&min);
    struct db_preplist *prepp = txns;
    XID *xidp = xids;
    restored = ret = 0;

    /*
     * If we are starting a scan, then we traverse the active transaction
     * list once making sure that all transactions are marked as not having
     * been collected.  Then on each pass, we mark the ones we collected
     * so that if we cannot collect them all at once, we can finish up
     * next time with a continue.
     */

    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_TXNREGION *region = mgr->reginfo.primary;

    /*
     * During this pass we need to figure out if we are going to need
     * to open files.  We need to open files if we've never collected
     * before (in which case, none of the COLLECTED bits will be set)
     * and the ones that we are collecting are restored (if they aren't
     * restored, then we never crashed; just the main server did).
     */
    TXN_SYSTEM_LOCK(env);
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Now begin collecting active transactions. */
    for (td = SH_TAILQ_FIRST(&region->active_txn, __txn_detail); td != NULL && *retp < count;
         td = SH_TAILQ_NEXT(td, links, __txn_detail)) {
        if (td->status != TXN_PREPARED || (flags != DB_FIRST && f_isset(td->flags, TXN_DTL_COLLECTED)))
            continue;

        if (f_isset(td->flags, TXN_DTL_RESTORED))
            restored = 1;

        if (xids != NULL) {
            xidp->formatID = td->format;
            /*
             * XID structure uses longs; use use uint32_t's as we
             * log them to disk. Cast them to make the conversion
             * explicit.
             */
            xidp->gtrid_length = (long)td->gtrid;
            xidp->bqual_length = (long)td->bqual;
            memcpy(xidp->data, td->gid, sizeof(td->gid));
            xidp++;
        }

        if (txns != NULL) {
            prepp->txn = calloc(1, sizeof(DB_TXN));
            ret = 0;
            if (prepp->txn == NULL) {
                ret = errno;
                __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(DB_TXN)));
                TXN_SYSTEM_UNLOCK(env);
                goto err;
            }
            prepp->txn->td = td;
            memcpy(prepp->gid, td->gid, sizeof(td->gid));
            prepp++;
        }

        if (!lsn_is_zero(td->begin_lsn) && log_compare(&td->begin_lsn, &min) < 0)
            min = td->begin_lsn;

        (*retp)++;
        f_set(&td->flags, TXN_DTL_COLLECTED);
    }
    if (flags == DB_FIRST)
        for (; td != NULL; td = SH_TAILQ_NEXT(td, links, __txn_detail))
            f_clear(&td->flags, TXN_DTL_COLLECTED);
    TXN_SYSTEM_UNLOCK(env);

    /*
     * Now link all the transactions into the transaction manager's list.
     */
    if (txns != NULL && *retp != 0) {
        if ((mgr->mutex) != MUTEX_INVALID && mutex_lock(env, mgr->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        for (i = 0; i < *retp; i++) {
            ret = __txn_continue(env, txns[i].txn, txns[i].txn->td, ip, 0);
            if (ret != 0)
                goto err;
            f_set(&(txns[i].txn)->flags, TXN_MALLOC);
            if (f_isset((env->env_dbenv)->flags, DB_ENV_TXN_NOSYNC))
                f_set(&(txns[i].txn)->flags, TXN_NOSYNC);
            else if (f_isset((env->env_dbenv)->flags, DB_ENV_TXN_WRITE_NOSYNC))
                f_set(&(txns[i].txn)->flags, TXN_WRITE_NOSYNC);
            else
                f_set(&(txns[i].txn)->flags, TXN_SYNC);
            txn_chain_insert_tail(&mgr->txn_chain, txns[i].txn);
        }
        if ((mgr->mutex) != MUTEX_INVALID && mutex_unlock(env, mgr->mutex) != 0)
            return DB_RUNRECOVERY;

        /*
         * If we are restoring, update our count of outstanding
         * transactions.
         */
        if (env_rep_on(env)) {
            REP_SYSTEM_LOCK(env);
            env->env_rep_handle->region->rep_op_cnt += (unsigned long)*retp;
            REP_SYSTEM_UNLOCK(env);
        }
    }

    /* If recovery already opened the files for us, don't do it here. */
    if (restored != 0 && flags == DB_FIRST && !f_isset((env->env_lg_handle)->flags, DBLOG_OPENFILES))
        ret = __txn_openfiles(env, ip, &min, 0);

    if (0) {
err:
        TXN_SYSTEM_UNLOCK(env);
    }
    return ret;
}

/*
 *	Call env_openfiles.
 */
int __txn_openfiles(struct __env *env, DB_THREAD_INFO *ip, struct db_lsn *min, int force)
{
    struct db_dbt data;
    struct db_lsn open_lsn;
    DB_TXNHEAD *txninfo;
    __txn_ckp_args *ckp_args;
    int ret, t_ret;

    /*
     * Figure out the last checkpoint before the smallest
     * start_lsn in the region.
     */
    struct db_log_cursor *logc = NULL;
    ret = __log_cursor(env, &logc);
    if (ret != 0)
        goto err;

    memset(&data, 0, sizeof(data));
    ret = __txn_getckp(env, &open_lsn);
    if (ret == 0)
        while (!lsn_is_zero(open_lsn) && (ret = __logc_get(logc, &open_lsn, &data, DB_SET)) == 0 &&
               (force || (min != NULL && log_compare(min, &open_lsn) < 0))) {
            /* Format the log record. */
            ret = __txn_ckp_read(env, data.data, &ckp_args);
            if (ret != 0) {
                __db_errx(env,
                          DB_STR_A("4506", "Invalid checkpoint record at [%lu][%lu]", "%lu %lu"),
                          (unsigned long)open_lsn.file, (unsigned long)open_lsn.offset);
                goto err;
            }
            /*
             * If force is set, then we're forcing ourselves
             * to go back far enough to open files.
             * Use ckp_lsn and then break out of the loop.
             */
            open_lsn = force ? ckp_args->ckp_lsn : ckp_args->last_ckp;
            free(ckp_args);
            if (force) {
                if ((ret = __logc_get(logc, &open_lsn, &data, DB_SET)) != 0)
                    goto err;
                break;
            }
        }

    /*
     * There are several ways by which we may have gotten here.
     * - We got a DB_NOTFOUND -- we need to read the first
     *	log record.
     * - We found a checkpoint before min.  We're done.
     * - We found a checkpoint after min who's last_ckp is 0.  We
     *	need to start at the beginning of the log.
     * - We are forcing an openfiles and we have our ckp_lsn.
     */
    if ((ret == DB_NOTFOUND || lsn_is_zero(open_lsn)) &&
        (ret = __logc_get(logc, &open_lsn, &data, DB_FIRST)) != 0) {
        __db_errx(env, DB_STR("4507", "No log records"));
        goto err;
    }

    if ((ret = __db_txnlist_init(env, ip, 0, 0, NULL, &txninfo)) != 0)
        goto err;
    ret = __env_openfiles(env, logc, txninfo, &data, &open_lsn, NULL, (double)0, 0);
    if (txninfo != NULL)
        __db_txnlist_end(env, txninfo);

err:
    if (logc != NULL && (t_ret = __logc_close(logc)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}
