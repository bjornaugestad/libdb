#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_log_cursor.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/txn.h"

static int __rep_internal_init(struct __env *, uint32_t);

/*
 *	Handle a REP_VERIFY message.
 */
int __rep_verify(struct __env *env, __rep_control_args *rp, struct db_dbt *rec, int eid, time_t savetime)
{
    struct db_dbt mylog;
    struct db_log_cursor *logc;
    struct db_lsn lsn, prev_ckp;
    __txn_ckp_args *ckp_args;
    uint32_t logflag, rectype;
    int master, match, ret, t_ret;

    ret = 0;
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    /* Do nothing if VERIFY is not set. */
    if (rep->rep_sync_state != SYNC_VERIFY)
        return ret;

#ifndef NDEBUG
    /*
     * We should not ever be in internal init with a lease granted.
     */
    if (IS_USING_LEASES(env)) {
        REP_SYSTEM_LOCK(env);
        DB_ASSERT(env, __rep_islease_granted(env) == 0);
        REP_SYSTEM_UNLOCK(env);
    }
#endif

    ret = __log_cursor(env, &logc);
    if (ret != 0)
        return ret;
    memset(&mylog, 0, sizeof(mylog));
    /* If verify_lsn of ZERO is passed in, get last log. */
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    logflag = lsn_is_zero(lp->verify_lsn) ? DB_LAST : DB_SET;
    prev_ckp = lp->prev_ckp;
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;
    ret = __logc_get(logc, &rp->lsn, &mylog, logflag);
    if (ret != 0)
        goto out;
    match = 0;
    if (mylog.size == rec->size && memcmp(mylog.data, rec->data, rec->size) == 0)
        match = 1;
    /*
     * If we don't have a match, backup to the previous
     * identification record and try again.
     */
    if (match == 0) {
        master = rep->rep_master_id;
        /*
         * We will eventually roll back over this log record (unless we
         * ultimately have to give up and do an internal init).  So, if
         * it was a checkpoint, make sure we don't end up without any
         * checkpoints left in the entire log.
         */
        LOGCOPY_32(env, &rectype, mylog.data);
        DB_ASSERT(env, ret == 0);
        if (!lp->db_log_inmemory && rectype == DB___txn_ckp) {
            ret = __txn_ckp_read(env, mylog.data, &ckp_args);
            if (ret != 0)
                goto out;
            lsn = ckp_args->last_ckp;
            free(ckp_args);
            if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            lp->prev_ckp = lsn;
            if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
                return DB_RUNRECOVERY;
            if (lsn_is_zero(lsn)) {
                /*
                 * No previous checkpoints?  The only way this
                 * is OK is if we have the entire log, all the
                 * way back to file #1.
                 */
                if ((ret = __logc_get(logc, &lsn, &mylog, DB_FIRST)) != 0)
                    goto out;
                if (lsn.file != 1) {
                    ret = __rep_internal_init(env, 0);
                    goto out;
                }

                /* Restore position of log cursor. */
                if ((ret = __logc_get(logc, &rp->lsn, &mylog, DB_SET)) != 0)
                    goto out;
            }
        }
        if ((ret = __rep_log_backup(env, logc, &lsn, REP_REC_PERM)) == 0) {
            if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            lp->verify_lsn = lsn;
            __os_gettime(env, &lp->rcvd_ts, CLOCK_MONOTONIC);
            lp->wait_ts = rep->rep_request_gap;
            if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
                return DB_RUNRECOVERY;
            if (master != DB_EID_INVALID)
                eid = master;
            (void)__rep_send_message(env, eid, REP_VERIFY_REQ, &lsn, NULL, 0, DB_REP_ANYWHERE);
        } else if (ret == DB_NOTFOUND) {
            /*
             * We've either run out of records because
             * logs have been removed or we've rolled back
             * all the way to the beginning.
             */
            ret = __rep_internal_init(env, 0);
        }
    } else {
        /*
         * We have a match, so we can probably do a simple sync, without
         * needing internal init.  But first, check for a couple of
         * special cases.
         */

        if (!lp->db_log_inmemory && !lsn_is_zero(prev_ckp)) {
            /*
             * We previously saw a checkpoint, which means we may
             * now be about to roll back over it and lose it.  Make
             * sure we'll end up still having at least one other
             * checkpoint.  (Note that if the current record -- the
             * one we've just matched -- happens to be a checkpoint,
             * then it must be the same as the prev_ckp we're now
             * about to try reading.  Which means we wouldn't really
             * have to read it.  But checking for that special case
             * doesn't seem worth the trouble.)
             */
            if ((ret = __logc_get(logc, &prev_ckp, &mylog, DB_SET)) != 0) {
                if (ret == DB_NOTFOUND)
                    ret = __rep_internal_init(env, 0);
                goto out;
            }
            /*
             * We succeeded reading for the prev_ckp, so it's safe
             * to fall through to the verify_match.
             */
        }
        /*
         * Mixed version internal init doesn't work with 4.4, so we
         * can't load NIMDBs from a very old-version master.  So, fib to
         * ourselves that they're already loaded, so that we don't try.
         */
        if (rep->rep_version == DB_REPVERSION_44) {
            REP_SYSTEM_LOCK(env);
            f_atomic_set(&rep->rep_flags, REP_F_NIMDBS_LOADED);
            REP_SYSTEM_UNLOCK(env);
        }
        if (f_isset(rep->rep_flags, REP_F_NIMDBS_LOADED))
            ret = __rep_verify_match(env, &rp->lsn, savetime);
        else {
            /*
             * Even though we found a match, we haven't yet loaded
             * any NIMDBs, so we have to do an abbreviated internal
             * init.  We leave lp->verify_lsn set to the matching
             * sync point, in case upon eventual examination of the
             * UPDATE message it turns out there are no NIMDBs
             * (since we can then skip back to a verify_match
             * outcome).
             */
            ret = __rep_internal_init(env, REP_F_ABBREVIATED);
        }
    }

out:
    if ((t_ret = __logc_close(logc)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

static int __rep_internal_init(struct __env *env, uint32_t abbrev)
{
    int master, ret;

    REP *rep = env->env_rep_handle->region;
    REP_SYSTEM_LOCK(env);
#ifdef HAVE_STATISTICS
    if (!abbrev)
        rep->stat.st_outdated++;
#endif

    /*
     * What we call "abbreviated internal init" is really just NIMDB
     * materialization, and we always do that even if AUTOINIT has been
     * turned off.
     */
    if (!fld_isset(rep->rep_config, REP_C_AUTOINIT) && !abbrev)
        ret = DB_REP_JOIN_FAILURE;
    else {
        rep->rep_sync_state = SYNC_UPDATE;
        if (abbrev) {
            RPRINT(env,
                   (env, DB_VERB_REP_SYNC, "send UPDATE_REQ, merely to check for NIMDB refresh"));
            f_atomic_set(&rep->rep_flags, REP_F_ABBREVIATED);
        } else
            f_atomic_clear(&rep->rep_flags, REP_F_ABBREVIATED);
        lsn_set_zero(&rep->rep_first_lsn);
        lsn_set_zero(&rep->rep_ckp_lsn);
        ret = 0;
    }
    master = rep->rep_master_id;
    REP_SYSTEM_UNLOCK(env);
    if (ret == 0 && master != DB_EID_INVALID)
        (void)__rep_send_message(env, master, REP_UPDATE_REQ, NULL, NULL, 0, 0);
    return ret;
}

/*
 *	Handle a REP_VERIFY_FAIL message.
 */
int __rep_verify_fail(struct __env *env, __rep_control_args *rp)
{
    int clnt_lock_held, lockout, master, ret;

    clnt_lock_held = lockout = 0;
    ret = 0;
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    /*
     * If we are already in the middle of updating (PAGE or UPDATE state),
     * then we ignore this message.
     */
    if (rep->rep_sync_state == SYNC_PAGE || rep->rep_sync_state == SYNC_UPDATE)
        return 0;
    REP_SYSTEM_LOCK(env);
    /*
     * We should not ever be in internal init with a lease granted.
     */
    DB_ASSERT(env, !IS_USING_LEASES(env) || __rep_islease_granted(env) == 0);

    /*
     * Clean up old internal init in progress if:
     * REP_C_AUTOINIT is configured and
     * we are recovering LOG and this LSN is in the range we need.
     */
    if (rep->rep_sync_state == SYNC_LOG && log_compare(&rep->rep_first_lsn, &rp->lsn) <= 0 &&
        log_compare(&rep->rep_last_lsn, &rp->lsn) >= 0) {
        /*
         * Already locking out messages, give up.
         */
        if (fld_isset(rep->rep_lockout_flags, REP_LOCKOUT_MSG))
            goto unlock;

        /*
         * Lock out other messages to prevent race conditions.
         */
        ret = __rep_lockout_msg(env, rep, 1);
        if (ret != 0)
            goto unlock;
        lockout = 1;

        /*
         * Clean up internal init if one was in progress.
         */
        if (ISSET_LOCKOUT_BDB(rep)) {
            RPRINT(env, (env, DB_VERB_REP_SYNC,
                         "VERIFY_FAIL is cleaning up old internal init for missing log"));
            if ((ret = __rep_init_cleanup(env, rep, DB_FORCE)) != 0) {
                RPRINT(env,
                       (env, DB_VERB_REP_SYNC,
                        "VERIFY_FAIL error cleaning up internal init for missing log: %d", ret));
                goto msglck;
            }
            CLR_RECOVERY_SETTINGS(rep);
        }
        fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_MSG);
        lockout = 0;
    }

    REP_SYSTEM_UNLOCK(env);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    clnt_lock_held = 1;
    REP_SYSTEM_LOCK(env);
    /*
     * Commence an internal init if:
     * We are in VERIFY state and the failing LSN is the one we
     * were verifying or
     * we're recovering LOG and this LSN is in the range we need or
     * we are in normal state (no recovery flags set) and
     * the failing LSN is the one we're ready for.
     *
     * We don't want an old or delayed VERIFY_FAIL message to throw us
     * into internal initialization when we shouldn't be.
     */
    if ((rep->rep_sync_state == SYNC_VERIFY && log_compare(&rp->lsn, &lp->verify_lsn) == 0) ||
        (rep->rep_sync_state == SYNC_LOG && log_compare(&rep->rep_first_lsn, &rp->lsn) <= 0 &&
         log_compare(&rep->rep_last_lsn, &rp->lsn) >= 0) ||
        (rep->rep_sync_state == SYNC_OFF && log_compare(&rp->lsn, &lp->ready_lsn) >= 0)) {
        /*
         * Update stats.
         */
        STAT(rep->stat.st_outdated++);

        /*
         * If REP_C_AUTOINIT is turned off, return
         * DB_REP_JOIN_FAILURE instead of doing internal init.
         */
        if (!fld_isset(rep->rep_config, REP_C_AUTOINIT)) {
            ret = DB_REP_JOIN_FAILURE;
            goto unlock;
        }

        /*
         * Do the internal init.
         */
        rep->rep_sync_state = SYNC_UPDATE;
        lsn_set_zero(&rep->rep_first_lsn);
        lsn_set_zero(&rep->rep_ckp_lsn);
        lp->wait_ts = rep->rep_request_gap;
        master = rep->rep_master_id;
        REP_SYSTEM_UNLOCK(env);
        if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
            return DB_RUNRECOVERY;
        if (master != DB_EID_INVALID)
            (void)__rep_send_message(env, master, REP_UPDATE_REQ, NULL, NULL, 0, 0);
    } else {
        /*
         * Otherwise ignore this message.
         */
msglck:
        if (lockout)
            fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_MSG);
unlock:
        REP_SYSTEM_UNLOCK(env);
        if (clnt_lock_held)
            do { if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0) return DB_RUNRECOVERY; } while (0);
    }
    return ret;
}

/*
 *	Handle a REP_VERIFY_REQ message.
 */
int __rep_verify_req(struct __env *env, __rep_control_args *rp, int eid)
{
    struct db_dbt *d, data_dbt;
    struct db_log_cursor *logc;
    int old, ret;

    ret = 0;
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    uint32_t type = REP_VERIFY;
    ret = __log_cursor(env, &logc);
    if (ret != 0)
        return ret;
    d = &data_dbt;
    memset(d, 0, sizeof(data_dbt));
    f_set(&logc->flags, DB_LOG_SILENT_ERR);
    ret = __logc_get(logc, &rp->lsn, d, DB_SET);
    /*
     * If the LSN was invalid, then we might get a DB_NOTFOUND
     * we might get an EIO, we could get anything.
     * If we get a DB_NOTFOUND, then there is a chance that
     * the LSN comes before the first file present in which
     * case we need to return a fail so that the client can
     * perform an internal init or return a REP_JOIN_FAILURE.
     *
     * If we're a client servicing this request and we get a
     * NOTFOUND, return it so the caller can rerequest from
     * a better source.
     */
    if (ret == DB_NOTFOUND) {
        if (f_isset(rep->rep_flags, REP_F_CLIENT)) {
            (void)__logc_close(logc);
            return DB_NOTFOUND;
        }
        if (__log_is_outdated(env, rp->lsn.file, &old) == 0 && old != 0)
            type = REP_VERIFY_FAIL;
    }

    if (ret != 0)
        d = NULL;

    (void)__rep_send_message(env, eid, type, &rp->lsn, d, 0, 0);
    return (__logc_close(logc));
}

int __rep_dorecovery(struct __env *env, struct db_lsn *lsnp, struct db_lsn *trunclsnp)
{
    struct db_dbt mylog;
    struct db_log_cursor *logc;
    struct db_lsn last_ckp, lsn;
    DB_THREAD_INFO *ip;
    int ret, rollback, skip_rec, t_ret, update;
    uint32_t rectype, opcode;
    __txn_regop_args *txnrec;
    __txn_regop_42_args *txn42rec;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Figure out if we are backing out any committed transactions. */
    ret = __log_cursor(env, &logc);
    if (ret != 0)
        return ret;

    memset(&mylog, 0, sizeof(mylog));
    if (rep->rep_sync_state == SYNC_LOG) {
        /*
         * Internal init can never skip recovery.
         * Internal init must always update the timestamp and
         * force dead handles.
         */
        skip_rec = 0;
        update = 1;
    } else {
        skip_rec = 1;
        update = 0;
    }
    rollback = 0;
    while (update == 0 && (ret = __logc_get(logc, &lsn, &mylog, DB_PREV)) == 0 &&
           log_compare(&lsn, lsnp) > 0) {
        LOGCOPY_32(env, &rectype, mylog.data);
        /*
         * Find out if we can skip recovery completely.  If we
         * are backing up over any record a client usually
         * cares about, we must run recovery.
         *
         * Skipping sync-up recovery can be pretty scary!
         * Here's why we can do it:
         * If a master downgraded to client and is now running
         * sync-up to a new master, that old master must have
         * waited for any outstanding txns to resolve before
         * becoming a client.  Also we are in lockout so there
         * can be no other operations right now.
         *
         * If the client wrote a commit record to the log, but
         * was descheduled before processing the txn, and then
         * a new master was found, we must've let the txn get
         * processed because right now we are the only message
         * thread allowed to be running.
         */
        DB_ASSERT(env, rep->rep_op_cnt == 0);
        DB_ASSERT(env, rep->rep_msg_th == 1);
        if (rectype == DB___txn_regop || rectype == DB___txn_ckp || rectype == DB___dbreg_register)
            skip_rec = 0;
        if (rectype == DB___txn_regop) {
            if (rep->rep_version >= DB_REPVERSION_44) {
                ret = __txn_regop_read(env, mylog.data, &txnrec);
                if (ret != 0)
                    goto err;
                opcode = txnrec->opcode;
                free(txnrec);
            } else {
                ret = __txn_regop_42_read(env, mylog.data, &txn42rec);
                if (ret != 0)
                    goto err;
                opcode = txn42rec->opcode;
                free(txn42rec);
            }
            if (opcode != TXN_ABORT) {
                rollback = 1;
                update = 1;
            }
        }
    }
    /*
     * Handle if the logc_get fails.
     */
    if (ret != 0)
        goto err;

    /*
     * If we successfully run recovery, we've opened all the necessary
     * files.  We are guaranteed to be single-threaded here, so no mutex
     * is necessary.
     */
    if (skip_rec) {
        ret = __log_get_stable_lsn(env, &last_ckp, 0);
        if (ret != 0) {
            if (ret != DB_NOTFOUND)
                goto err;
            lsn_set_zero(&last_ckp);
        }
        RPRINT(env,
               (env, DB_VERB_REP_SYNC,
                "Skip sync-up rec.  Truncate log to [%lu][%lu], ckp [%lu][%lu]", (unsigned long)lsnp->file,
                (unsigned long)lsnp->offset, (unsigned long)last_ckp.file, (unsigned long)last_ckp.offset));
        ret = __log_vtruncate(env, lsnp, &last_ckp, trunclsnp);
    } else {
        if (rollback && !fld_isset(rep->rep_config, REP_C_AUTOROLLBACK)) {
            ret = DB_REP_WOULDROLLBACK;
            goto err;
        }
        ret = __db_apprec(env, ip, lsnp, trunclsnp, update, 0);
    }

    if (ret != 0)
        goto err;
    f_set(&db_rep->flags, DBREP_OPENFILES);

    /*
     * If we've just updated the env handle timestamp, then we would get
     * HANDLE_DEAD next time we tried to use our LSN history database.  So,
     * close it here now, to save ourselves the trouble of worrying about it
     * later.
     */
    if (update && db_rep->lsn_db != NULL) {
        ret = __db_close(db_rep->lsn_db, NULL, DB_NOSYNC);
        db_rep->lsn_db = NULL;
    }

err:
    if ((t_ret = __logc_close(logc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	We have just received a matching log record during verification.
 * Figure out if we're going to need to run recovery. If so, wait until
 * everything else has exited the library.  If not, set up the world
 * correctly and move forward.
 */
int __rep_verify_match(struct __env *env, struct db_lsn *reclsnp, time_t savetime)
{
    struct db_lsn trunclsn;
    DB_THREAD_INFO *ip;
    int done, event, master, ret;
    uint32_t unused;

    DB_LOG *dblp = env->env_lg_handle;
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    LOG *lp = dblp->reginfo.primary;
    ret = 0;
    event = 0;
    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /*
     * Check if the savetime is different than our current time stamp.
     * If it is, then we're racing with another thread trying to recover
     * and we lost.  We must give up.
     */
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    done = savetime != renv->rep_timestamp;
    if (done) {
        if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
            return DB_RUNRECOVERY;
        return 0;
    }
    lsn_set_zero(&lp->verify_lsn);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;

    /*
     * Make sure the world hasn't changed while we tried to get
     * the lock.  If it hasn't then it's time for us to kick all
     * operations out of struct db and run recovery.
     */
    REP_SYSTEM_LOCK(env);
    if (fld_isset(rep->rep_lockout_flags, REP_LOCKOUT_MSG) ||
        (rep->rep_sync_state != SYNC_LOG && ISSET_LOCKOUT_BDB(rep))) {
        /*
         * We lost.  The world changed and we should do nothing.
         */
        STAT(rep->stat.st_msgs_recover++);
        goto errunlock;
    }

    /*
     * Lockout all message threads but ourselves.
     */
    ret = __rep_lockout_msg(env, rep, 1);
    if (ret != 0)
        goto errunlock;

    /*
     * Lockout the API and wait for operations to complete.
     */
    ret = __rep_lockout_api(env, rep);
    if (ret != 0)
        goto errunlock;

    /* OK, everyone is out, we can now run recovery. */
    REP_SYSTEM_UNLOCK(env);

    if ((ret = __rep_dorecovery(env, reclsnp, &trunclsn)) != 0 ||
        (ret = __rep_remove_init_file(env)) != 0) {
        REP_SYSTEM_LOCK(env);
        fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_API | REP_LOCKOUT_MSG | REP_LOCKOUT_OP);
        goto errunlock;
    }

    /*
     * The log has been truncated (either directly by us or by __db_apprec)
     * We want to make sure we're waiting for the LSN at the new end-of-log,
     * not some later point.
     */
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    lp->ready_lsn = trunclsn;
    lsn_set_zero(&lp->waiting_lsn);
    lsn_set_zero(&lp->max_wait_lsn);
    lp->max_perm_lsn = *reclsnp;
    lp->wait_ts = rep->rep_request_gap;
    __os_gettime(env, &lp->rcvd_ts, CLOCK_MONOTONIC);
    lsn_set_zero(&lp->verify_lsn);
    lsn_set_zero(&lp->prev_ckp);

    /*
     * Discard any log records we have queued;  we're about to re-request
     * them, and can't trust the ones in the queue.  We need to set the
     * DB_AM_RECOVER bit in this handle, so that the operation doesn't
     * deadlock.
     */
    if (db_rep->rep_db == NULL && (ret = __rep_client_dbinit(env, 0, REP_DB)) != 0) {
        if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
            return DB_RUNRECOVERY;
        goto out;
    }

    f_set(&(db_rep->rep_db)->flags, DB_AM_RECOVER);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;
    ret = __db_truncate(db_rep->rep_db, ip, NULL, &unused);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    f_clear(&(db_rep->rep_db)->flags, DB_AM_RECOVER);

    REP_SYSTEM_LOCK(env);
    STAT(rep->stat.st_log_queued = 0);
    if (IN_INTERNAL_INIT(rep))
        event = 1;
    CLR_RECOVERY_SETTINGS(rep);
    fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_ARCHIVE | REP_LOCKOUT_MSG);
    if (ret != 0)
        goto errunlock2;

    /*
     * If the master_id is invalid, this means that since
     * the last record was sent, something happened to the
     * master and we may not have a master to request
     * things of.
     *
     * This is not an error;  when we find a new master,
     * we'll re-negotiate where the end of the log is and
     * try to bring ourselves up to date again anyway.
     */
    master = rep->rep_master_id;
    REP_SYSTEM_UNLOCK(env);
    if (master == DB_EID_INVALID) {
        if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
            return DB_RUNRECOVERY;
        ret = 0;
    } else {
        /*
         * We're making an ALL_REQ.  But now that we've
         * cleared the flags, we're likely receiving new
         * log records from the master, resulting in a gap
         * immediately.  So to avoid multiple data streams,
         * set the wait_ts value high now to give the master
         * a chance to start sending us these records before
         * the gap code re-requests the same gap.  Wait_recs
         * will get reset once we start receiving these
         * records.
         */
        lp->wait_ts = rep->rep_max_gap;
        if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
            return DB_RUNRECOVERY;
        (void)__rep_send_message(env, master, REP_ALL_REQ, reclsnp, NULL, 0, DB_REP_ANYWHERE);
    }
    if (event)
        __rep_fire_event(env, DB_EVENT_REP_INIT_DONE, NULL);
    if (0) {
errunlock2:
        do { if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0) return DB_RUNRECOVERY; } while (0);
errunlock:
        REP_SYSTEM_UNLOCK(env);
    }
out:
    return ret;
}
