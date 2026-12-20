#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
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
#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/txn.h"

/*
 * We need to check sites == nsites, not more than half
 * like we do in __rep_elect and the VOTE2 code.  The
 * reason is that we want to process all the incoming votes
 * and not short-circuit once we reach more than half.  The
 * real winner's vote may be in the last half.
 */
#define IS_PHASE1_DONE(rep) ((rep)->rep_sites >= (rep)->rep_nsites && (rep)->rep_winner != DB_EID_INVALID)

#define I_HAVE_WON(rep, winner) ((rep)->rep_votes >= (rep)->rep_nvotes && winner == (rep)->rep_eid)

static void __rep_cmp_vote __P((struct __env *, REP *, int, struct db_lsn *, uint32_t, uint32_t, uint32_t, uint32_t,
                                uint32_t));
static int __rep_elect_init(struct __env *, uint32_t, uint32_t, int *, uint32_t *);
static int __rep_fire_elected(struct __env *, REP *, uint32_t);
static void __rep_elect_master(struct __env *, REP *);
static int __rep_grow_sites(struct __env *, uint32_t);
static void __rep_send_vote __P((struct __env *, struct db_lsn *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                 uint32_t, int, uint32_t, uint32_t));
static int __rep_tally(struct __env *, REP *, int, uint32_t *, uint32_t, int);
static int __rep_wait(struct __env *, db_timeout_t *, int, uint32_t, uint32_t);

/*
 *	Called after master failure to hold/participate in an election for
 *	a new master.
 */
int __rep_elect_pp(DB_ENV *dbenv, uint32_t given_nsites, uint32_t nvotes, uint32_t flags)
{

    struct __env *env = dbenv->env;
    DB_REP *db_rep = env->env_rep_handle;
    int ret = 0;

    if (!env_rep_on(env))
        return __env_not_config(env, "DB_ENV->rep_elect", DB_INIT_REP);

    if (APP_IS_REPMGR(env)) {
        __db_errx(
            env,
            DB_STR("3527", "DB_ENV->rep_elect: cannot call from Replication Manager application"));
        return EINVAL;
    }

    /* We need a transport function because we send messages. */
    if (db_rep->send == NULL) {
        __db_errx(env, DB_STR("3528",
                              "DB_ENV->rep_elect: must be called after DB_ENV->rep_set_transport"));
        return EINVAL;
    }

    if (!IS_REP_STARTED(env)) {
        __db_errx(env, DB_STR("3529", "DB_ENV->rep_elect: must be called after DB_ENV->rep_start"));
        return EINVAL;
    }

    if (IS_USING_LEASES(env) && given_nsites != 0) {
        __db_errx(env,
                  DB_STR("3530", "DB_ENV->rep_elect: nsites must be zero if leases configured"));
        return EINVAL;
    }

    ret = __rep_elect_int(env, given_nsites, nvotes, flags);

    /*
     * The DB_REP_IGNORE return code can be of use to repmgr (which of
     * course calls __rep_elect_int directly), but it may too subtle to be
     * useful for (Base API) applications: so preserve the pre-existing API
     * behavior for applications by making this look like a 0.
     */
    if (ret == DB_REP_IGNORE)
        ret = 0;
    return ret;
}

/*
 *	Internal processing to hold/participate in an election for
 *	a new master after master failure.
 */
int __rep_elect_int(struct __env *env, uint32_t given_nsites, uint32_t nvotes, uint32_t flags __attribute__((unused)))
{
    struct db_log_cursor *logc;
    struct db_lsn lsn;
    DB_THREAD_INFO *ip;
    int done, elected, in_progress;
    int need_req, ret, send_vote, t_ret;
    uint32_t ack, ctlflags, data_gen, egen, nsites;
    uint32_t orig_tally, priority, realpri, repflags, tiebreaker;
    db_timeout_t timeout;


    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    elected = 0;
    egen = 0;
    ret = 0;

    /*
     * Specifying 0 for nsites signals us to use the value configured
     * previously via rep_set_nsites.  Similarly, if the given nvotes is 0,
     * it asks us to compute the value representing a simple majority.
     */
    nsites = given_nsites == 0 ? rep->rep_config_nsites : given_nsites;
    ack = nvotes == 0 ? ELECTION_MAJORITY(nsites) : nvotes;

    /*
     * XXX
     * If users give us less than a majority, they run the risk of
     * having a network partition.  However, this also allows the
     * scenario of master/1 client to elect the client.  Allow
     * sub-majority values, but give a warning.
     */
    if (ack <= (nsites / 2)) {
        __db_errx(
            env,
            DB_STR_A("3531",
                     "DB_ENV->rep_elect:WARNING: nvotes (%d) is sub-majority with nsites (%d)",
                     "%d %d"),
            nvotes, nsites);
    }

    if (nsites < ack) {
        __db_errx(
            env,
            DB_STR_A("3532", "DB_ENV->rep_elect: nvotes (%d) is larger than nsites (%d)", "%d %d"),
            ack, nsites);
        return EINVAL;
    }

    realpri = rep->rep_priority;

    RPRINT(env, (env, DB_VERB_REP_ELECT, "Start election nsites %d, ack %d, priority %d", nsites,
                 ack, realpri));

    /*
     * Special case when having an election while running with
     * sites of potentially mixed versions.  We set a bit indicating
     * we're an electable site, but set our priority to 0.
     * Old sites will never elect us, with 0 priority, but if all
     * we have are new sites, then we can elect the best electable
     * site of the group.
     *     Thus 'priority' is this special, possibly-fake, effective
     * priority that we'll use for this election, while 'realpri' is our
     * real, configured priority, as retrieved from REP region.
     */
    ctlflags = realpri != 0 ? REPCTL_ELECTABLE : 0;
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    orig_tally = 0;
    /* If we are already master, simply broadcast that fact and return. */
    if (f_isset(rep->rep_flags, REP_F_MASTER)) {
master:
        LOG_SYSTEM_LOCK(env);
        lsn = lp->lsn;
        LOG_SYSTEM_UNLOCK(env);
        (void)__rep_send_message(env, DB_EID_BROADCAST, REP_NEWMASTER, &lsn, NULL, 0, 0);
        if (IS_USING_LEASES(env))
            ret = __rep_lease_refresh(env);
        if (ret == 0)
            ret = DB_REP_IGNORE;
        goto envleave;
    }
    REP_SYSTEM_LOCK(env);

    /*
     * If leases are configured, wait for them to expire, and
     * see if we can discover the master while waiting.
     */
    if (IS_USING_LEASES(env) && (timeout = __rep_lease_waittime(env)) != 0) {
        fld_set(&(rep->rep_elect_flags), REP_E_PHASE0);
        egen = rep->rep_egen;
        REP_SYSTEM_UNLOCK(env);
        VPRINT(env, (env, DB_VERB_REP_ELECT, "PHASE0 waittime from rep_lease_waittime: %lu",
                     (unsigned long)timeout));
        (void)__rep_send_message(env, DB_EID_BROADCAST, REP_MASTER_REQ, NULL, NULL, 0, 0);

        /*
         * The only possible non-zero return from __rep_wait() is a
         * panic for a mutex failure.  So the state of the PHASE0 flag
         * doesn't matter much.  If that changes in the future, it is
         * still best not to clear the flag after an error, because
         * another thread might be in the middle of its PHASE0 wait (and
         * not getting an error), so we wouldn't want to cut short its
         * wait.  If there isn't another concurrent thread, the worst
         * that would happen would be that we would leave the flag set,
         * until the next time we came through here and completed a
         * wait.  Note that the code here is the only place where we
         * check this flag.
         */
        if ((ret = __rep_wait(env, &timeout, 0, egen, REP_E_PHASE0)) != 0)
            goto envleave;
        REP_SYSTEM_LOCK(env);
        repflags = rep->rep_elect_flags;
        fld_clear(&(rep->rep_elect_flags), REP_E_PHASE0);
        /*
         * If any other thread cleared PHASE0 while we were waiting,
         * then we're done.  Either we heard from a master, or some
         * other thread completed its PHASE0 wait.
         *
         * Or, we could have waited long enough for our lease grant to
         * expire.  Check it to make sure.
         */
        RPRINT(env, (env, DB_VERB_REP_ELECT, "after PHASE0 wait, flags 0x%x, elect_flags 0x%x",
                     rep->rep_flags, rep->rep_elect_flags));
        if (!fld_isset(repflags, REP_E_PHASE0) || __rep_islease_granted(env) || egen != rep->rep_egen) {
            VPRINT(env, (env, DB_VERB_REP_ELECT,
                         "PHASE0 Done: repflags 0x%x, egen %d rep->egen %d, lease_granted %d",
                         repflags, egen, rep->rep_egen, __rep_islease_granted(env)));
            goto unlck_lv;
        }
        f_atomic_set(&rep->rep_flags, REP_F_LEASE_EXPIRED);
    }

    /*
     * After acquiring the mutex, and possibly waiting for leases to
     * expire, without the mutex, we need to recheck our state.  It
     * may have changed.  If we are now master, we're done.
     */
    if (f_isset(rep->rep_flags, REP_F_MASTER)) {
        REP_SYSTEM_UNLOCK(env);
        goto master;
    }
    ret = __rep_elect_init(env, nsites, ack, &in_progress, &orig_tally);
    if (ret != 0)
        goto unlck_lv;
    /*
     * If another thread is in the middle of an election we
     * just quietly return and not interfere.
     */
    if (in_progress) {
        ret = DB_REP_IGNORE;
        goto unlck_lv;
    }

    /*
     * Count threads in the guts of rep_elect, so that we only clear
     * lockouts when the last thread is finishing.  The "guts" start here,
     * and do not include the above test where we "quietly return" via
     * envleave.
     *
     * Closely associated with that is the notion that the current thread
     * "owns" the right to process the election at the current egen.  We set
     * the local variable "egen" now to "our" egen; if rep->egen ever
     * advances "out from under us" we know it's time to yield to a new
     * generation.  Our egen value was vetted in __rep_elect_init(), and we
     * have not dropped the mutex since then.
     *
     * Other than occasionally checking that "our" egen still matches the
     * current latest rep->egen, there should be no use of rep->egen in this
     * function after this point.
     */
    rep->rep_elect_th++;
    egen = rep->rep_egen;
    RPRINT(env, (env, DB_VERB_REP_ELECT, "Election thread owns egen %lu", (unsigned long)egen));

    priority = lp->persist.version != DB_LOGVERSION ? 0 : realpri;
#ifdef CONFIG_TEST
    /*
     * This allows us to unit test the ELECTABLE flag simply by
     * using the priority values.
     */
    if (priority > 0 && priority <= 5) {
        RPRINT(env, (env, DB_VERB_REP_ELECT,
                     "Artificially setting priority 0 (ELECTABLE) for CONFIG_TEST mode"));
        DB_ASSERT(env, ctlflags == REPCTL_ELECTABLE);
        priority = 0;
    }
#endif
    __os_gettime(env, &rep->rep_etime, CLOCK_MONOTONIC);

    /*
     * Default to the normal timeout unless the user configured
     * a full election timeout and we think we need a full election.
     */
    rep->rep_full_elect = 0;
    timeout = rep->rep_elect_timeout;
    if (!f_isset(rep->rep_flags, REP_F_GROUP_ESTD) && rep->rep_full_elect_timeout != 0) {
        rep->rep_full_elect = 1;
        timeout = rep->rep_full_elect_timeout;
    }

    /*
     * We need to lockout applying incoming log records during
     * the election.  We need to use a special rep_lockout_apply
     * instead of rep_lockout_msg because we do not want to
     * lockout all incoming messages, like other VOTEs!
     */
    ret = __rep_lockout_apply(env, rep, 0);
    if (ret != 0)
        goto err_locked;
    ret = __rep_lockout_archive(env, rep);
    if (ret != 0)
        goto err_locked;

    /*
     * Since the lockout step (above) could have dropped the mutex, we must
     * check to see if we still own the right to proceed with the election
     * at this egen.
     */
    if (rep->rep_egen != egen) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Found egen %lu, abandon my election at egen %lu",
                     (unsigned long)rep->rep_egen, (unsigned long)egen));
        goto err_locked;
    }

    /* Generate a randomized tiebreaker value. */
    __os_unique_id(env, &tiebreaker);

    fld_set(&(rep->rep_elect_flags), REP_E_PHASE1);
    fld_clear(&(rep->rep_elect_flags), REP_E_TALLY);
    /*
     * We made sure that leases were expired before starting the
     * election, but an existing master may be slow in responding.
     * If, during lockout, acquiring mutexes, etc, the client has now
     * re-granted its lease, we're done - a master exists.
     */
    if (IS_USING_LEASES(env) && __rep_islease_granted(env)) {
        ret = 0;
        goto err_locked;
    }

    /*
     * If we are in the middle of recovering or internal
     * init, we participate, but we set our priority to 0
     * and turn off REPCTL_ELECTABLE.  Check whether we
     * are in an internal init state.  If not,
     * then that is okay, we can be elected (i.e. we are not
     * in an inconsistent state).
     */
    lsn_set_init(&lsn);
    if (ISSET_LOCKOUT_BDB(rep) || IN_INTERNAL_INIT(rep) || rep->rep_sync_state == SYNC_UPDATE) {
        RPRINT(env, (env, DB_VERB_REP_ELECT,
                     "Setting priority 0, unelectable, due to internal init/recovery"));
        priority = 0;
        ctlflags = 0;
        data_gen = 0;
    } else {
        /*
         * Use the last commit record as the LSN in the vote.
         */
        ret = __log_cursor(env, &logc);
        if (ret != 0)
            goto err_locked;
        /*
         * If we've walked back and there are no commit records,
         * then reset LSN to lsn_set_init.
         */
        if ((ret = __rep_log_backup(env, logc, &lsn, REP_REC_COMMIT)) == DB_NOTFOUND) {
            lsn_set_init(&lsn);
            ret = 0;
        }
        if ((t_ret = __logc_close(logc)) != 0 && ret == 0)
            ret = t_ret;
        if (ret != 0)
            goto err_locked;
        ret = __rep_get_datagen(env, &data_gen);
        if (ret != 0)
            goto err_locked;
    }

    /*
     * We are about to participate at this egen.  We must
     * write out the next egen before participating in this one
     * so that if we crash we can never participate in this egen
     * again.
     */
    ret = __rep_write_egen(env, rep, egen + 1);
    if (ret != 0)
        goto err_locked;

    /* Tally our own vote */
    ret = __rep_tally(env, rep, rep->rep_eid, &rep->rep_sites, egen, 1);
    if (ret != 0) {
        /*
         * __rep_tally is telling us that this vote is a duplicate.  But
         * this is our own vote in this case, and that should be
         * impossible for a given egen.
         */
        DB_ASSERT(env, ret != DB_REP_IGNORE);
        goto err_locked;
    }
    __rep_cmp_vote(env, rep, rep->rep_eid, &lsn, priority, rep->rep_gen, data_gen, tiebreaker, ctlflags);

    RPRINT(env, (env, DB_VERB_REP_ELECT, "Beginning an election"));

    /*
     * Now send vote, remembering the details in case we need them later in
     * order to send out a duplicate VOTE1.  We must save the nsites and
     * nvotes values that we originally send in the VOTE1 message, separate
     * from rep->nsites and rep->nvotes, since the latter can change when we
     * receive a VOTE1 from another site.
     */
    send_vote = DB_EID_INVALID;
    done = IS_PHASE1_DONE(rep);
    rep->rep_vote1.lsn = lsn;
    rep->rep_vote1.nsites = nsites;
    rep->rep_vote1.nvotes = ack;
    rep->rep_vote1.priority = priority;
    rep->rep_vote1.tiebreaker = tiebreaker;
    rep->rep_vote1.ctlflags = ctlflags;
    rep->rep_vote1.data_gen = data_gen;
    REP_SYSTEM_UNLOCK(env);

    __rep_send_vote(env, &lsn, nsites, ack, priority, tiebreaker, egen, data_gen, DB_EID_BROADCAST,
                    REP_VOTE1, ctlflags);
    DB_ENV_TEST_RECOVERY(env, DB_TEST_ELECTVOTE1, ret, NULL);
    if (done) {
        REP_SYSTEM_LOCK(env);
        goto vote;
    }

    ret = __rep_wait(env, &timeout, rep->rep_full_elect, egen, REP_E_PHASE1);
    REP_SYSTEM_LOCK(env);
    if (ret != 0)
        goto err_locked;
    if (rep->rep_egen > egen)
        /*
         * For one reason or another, this election cycle is over; it
         * doesn't matter why.
         */
        goto out;

    if (fld_isset(rep->rep_elect_flags, REP_E_PHASE2)) {
        /* Received enough votes while waiting to move us to phase 2. */
        REP_SYSTEM_UNLOCK(env);
        goto phase2;
    }

    /*
     * If we got here, we haven't heard from everyone, but we've
     * run out of time, so it's time to decide if we have enough
     * votes to pick a winner and if so, to send out a vote to
     * the winner.
     */
    if (rep->rep_sites >= rep->rep_nvotes) {
vote:
        /* We think we've seen enough to cast a vote. */
        send_vote = rep->rep_winner;
        /*
         * See if we won.  This will make sure we
         * don't count ourselves twice if we're racing
         * with incoming votes.
         */
        if (rep->rep_winner == rep->rep_eid) {
            if ((ret = __rep_tally(env, rep, rep->rep_eid, &rep->rep_votes, egen, 2)) != 0 &&
                ret != DB_REP_IGNORE)
                goto err_locked;
            RPRINT(env, (env, DB_VERB_REP_ELECT, "Counted my vote %d", rep->rep_votes));
        }
        fld_set(&(rep->rep_elect_flags), REP_E_PHASE2);
        fld_clear(&(rep->rep_elect_flags), REP_E_PHASE1);
    }
    if (send_vote == DB_EID_INVALID) {
        /* We do not have enough votes to elect. */
        if (rep->rep_sites >= rep->rep_nvotes)
            __db_errx(env,
                      DB_STR_A("3533",
                               "No electable site found: recvd %d of %d votes from %d sites",
                               "%d %d %d"),
                      rep->rep_sites, rep->rep_nvotes, rep->rep_nsites);
        else
            __db_errx(env,
                      DB_STR_A("3534", "Not enough votes to elect: recvd %d of %d from %d sites",
                               "%d %d %d"),
                      rep->rep_sites, rep->rep_nvotes, rep->rep_nsites);
        ret = DB_REP_UNAVAIL;
        goto err_locked;
    }
    REP_SYSTEM_UNLOCK(env);

    /*
     * We have seen enough vote1's.  Now we need to wait
     * for all the vote2's.
     */
    if (send_vote != rep->rep_eid) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Sending vote"));
        __rep_send_vote(env, NULL, 0, 0, 0, 0, egen, 0, send_vote, REP_VOTE2, 0);
        /*
         * If we are NOT the new master we want to send
         * our vote to the winner, and wait longer.  The
         * reason is that the winner may be "behind" us
         * in the election waiting and if the master is
         * down, the winner will wait the full timeout
         * and we want to give the winner enough time to
         * process all the votes.  Otherwise we could
         * incorrectly return DB_REP_UNAVAIL and start a
         * new election before the winner can declare
         * itself.
         */
        timeout = timeout * 2;
    }

phase2:
    if (I_HAVE_WON(rep, rep->rep_winner)) {
        RPRINT(env,
               (env, DB_VERB_REP_ELECT, "Skipping phase2 wait: already got %d votes", rep->rep_votes));
        REP_SYSTEM_LOCK(env);
        goto i_won;
    }
    ret = __rep_wait(env, &timeout, rep->rep_full_elect, egen, REP_E_PHASE2);
    REP_SYSTEM_LOCK(env);
    /*
     * Since at "err_lock" we're expected to have the lock, it's convenient
     * to acquire it before testing "ret" here, since we need it anyway for
     * the following stuff.
     */
    if (ret != 0)
        goto err_locked;
    if (rep->rep_egen > egen || !IN_ELECTION(rep))
        goto out;

    /* We must have timed out. */
    ret = DB_REP_UNAVAIL;

    RPRINT(env, (env, DB_VERB_REP_ELECT, "After phase 2: votes %d, nvotes %d, nsites %d",
                 rep->rep_votes, rep->rep_nvotes, rep->rep_nsites));

    if (I_HAVE_WON(rep, rep->rep_winner)) {
i_won:
        __rep_elect_master(env, rep);
        ret = 0;
        elected = 1;
    }
err_locked:
    /*
     * If we get here because of a non-election error, then we did not tally
     * our vote.  In that case we do not want to discard all known election
     * info.
     */
    if (ret == 0 || ret == DB_REP_UNAVAIL)
        __rep_elect_done(env, rep);
    else if (orig_tally)
        fld_set(&(rep->rep_elect_flags), orig_tally);

#ifdef CONFIG_TEST
    if (0) {
        DB_TEST_RECOVERY_LABEL
        REP_SYSTEM_LOCK(env);
    }
#endif

out:
    /*
     * We're leaving, so decrement thread count.  If it's still >0 after
     * that, another thread has come along to handle a later egen.  Only the
     * last thread to come through here should clear the lockouts.
     */
    need_req = 0;
    DB_ASSERT(env, rep->rep_elect_th > 0);
    rep->rep_elect_th--;
    if (rep->rep_elect_th == 0) {
        need_req = f_isset(rep->rep_flags, REP_F_SKIPPED_APPLY) && !I_HAVE_WON(rep, rep->rep_winner);
        fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_APPLY);
        f_atomic_clear(&rep->rep_flags, REP_F_SKIPPED_APPLY);
    }
    /*
     * Only clear archiving lockout if the election failed.  If
     * it succeeded, we keep archiving disabled until we either
     * become master or complete synchronization with a master.
     */
    if (ret != 0 && rep->rep_elect_th == 0)
        fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_ARCHIVE);
    REP_SYSTEM_UNLOCK(env);
    /*
     * If we skipped any log records, request them now.
     */
    if (need_req && (t_ret = __rep_resend_req(env, 0)) != 0 &&
        (ret == 0 || ret == DB_REP_UNAVAIL || ret == DB_REP_IGNORE))
        ret = t_ret;

    /* Note that "elected" implies ret cannot be DB_REP_UNAVAIL here. */
    if (elected) {
        /*
         * The only way ret can be non-zero is if __rep_resend_req()
         * failed.  So we don't have to check for UNAVAIL and IGNORE in
         * deciding whether we're overwriting ret, as we did above.
         */
        DB_ASSERT(env, ret != DB_REP_UNAVAIL && ret != DB_REP_IGNORE);
        if ((t_ret = __rep_fire_elected(env, rep, egen)) != 0 && ret == 0)
            ret = t_ret;
    }

    RPRINT(env, (env, DB_VERB_REP_ELECT,
                 "%s %d, e_th %lu, egen %lu, flag 0x%lx, e_fl 0x%lx, lo_fl 0x%lx",
                 "Ended election with ", ret, (unsigned long)rep->rep_elect_th, (unsigned long)rep->rep_egen,
                 (unsigned long)rep->rep_flags, (unsigned long)rep->rep_elect_flags, (unsigned long)rep->rep_lockout_flags));

    if (0) {
unlck_lv:
        REP_SYSTEM_UNLOCK(env);
    }
envleave:
    env_leave(env, ip);
    return ret;
}

/*
 *	Handle incoming vote1 message on a client.
 */
int __rep_vote1(struct __env *env, __rep_control_args *rp, struct db_dbt *rec, int eid)
{
    struct db_dbt data_dbt;
    DB_LOG *dblp;
    struct db_lsn lsn;
    DB_REP *db_rep;
    LOG *lp;
    REP *rep;
    REP_OLD_VOTE_INFO *ovi;
    VOTE1_CONTENT vote1;
    __rep_egen_args egen_arg;
    __rep_vote_info_v5_args tmpvi5;
    __rep_vote_info_args tmpvi, *vi;
    int elected, master, resend, ret;
    uint8_t buf[__REP_MAXMSG_SIZE];
    size_t len;


    elected = resend = ret = 0;
    db_rep = env->env_rep_handle;
    rep = db_rep->region;
    dblp = env->env_lg_handle;
    lp = dblp->reginfo.primary;

    if (f_isset(rep->rep_flags, REP_F_MASTER)) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Master received vote"));
        LOG_SYSTEM_LOCK(env);
        lsn = lp->lsn;
        LOG_SYSTEM_UNLOCK(env);
        (void)__rep_send_message(env, DB_EID_BROADCAST, REP_NEWMASTER, &lsn, NULL, 0, 0);
        return ret;
    }

    /*
     * In 4.7 we changed to having fixed sized uint32_t's from
     * non-fixed 'int' fields in the vote structure.
     */
    if (rp->rep_version < DB_REPVERSION_47) {
        ovi = (REP_OLD_VOTE_INFO *)rec->data;
        tmpvi.egen = ovi->egen;
        tmpvi.nsites = (uint32_t)ovi->nsites;
        tmpvi.nvotes = (uint32_t)ovi->nvotes;
        tmpvi.priority = (uint32_t)ovi->priority;
        tmpvi.tiebreaker = ovi->tiebreaker;
        tmpvi.data_gen = 0;
    } else if (rp->rep_version < DB_REPVERSION_52) {
        if ((ret = __rep_vote_info_v5_unmarshal(env, &tmpvi5, rec->data, rec->size, NULL)) != 0)
            return ret;
        tmpvi.egen = tmpvi5.egen;
        tmpvi.nsites = tmpvi5.nsites;
        tmpvi.nvotes = tmpvi5.nvotes;
        tmpvi.priority = tmpvi5.priority;
        tmpvi.tiebreaker = tmpvi5.tiebreaker;
        tmpvi.data_gen = 0;
    } else if ((ret = __rep_vote_info_unmarshal(env, &tmpvi, rec->data, rec->size, NULL)) != 0)
        return ret;
    vi = &tmpvi;
    REP_SYSTEM_LOCK(env);

    /*
     * If we get a vote from a later election gen, we
     * clear everything from the current one, and we'll
     * start over by tallying it.  If we get an old vote,
     * send an ALIVE to the old participant.
     */
    RPRINT(env, (env, DB_VERB_REP_ELECT, "Received vote1 egen %lu, egen %lu", (unsigned long)vi->egen,
                 (unsigned long)rep->rep_egen));
    if (vi->egen < rep->rep_egen) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Received old vote %lu, egen %lu, ignoring vote1",
                     (unsigned long)vi->egen, (unsigned long)rep->rep_egen));
        egen_arg.egen = rep->rep_egen;
        REP_SYSTEM_UNLOCK(env);
        if (rep->rep_version < DB_REPVERSION_47)
            dbt_init(&data_dbt, &egen_arg.egen, sizeof(egen_arg.egen));
        else {
            if ((ret = __rep_egen_marshal(env, &egen_arg, buf, __REP_EGEN_SIZE, &len)) != 0)
                return ret;
            dbt_init(&data_dbt, buf, len);
        }
        (void)__rep_send_message(env, eid, REP_ALIVE, &rp->lsn, &data_dbt, 0, 0);
        return 0;
    }
    if (vi->egen > rep->rep_egen) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Received VOTE1 from egen %lu, my egen %lu",
                     (unsigned long)vi->egen, (unsigned long)rep->rep_egen));
        /*
         * Terminate an election that may be in progress at the old
         * egen.  Whether or not there was one, this call will result in
         * HOLDELECTION (assuming no unexpected failures crop up).
         */
        __rep_elect_done(env, rep);
        rep->rep_egen = vi->egen;
    }
    uint32_t egen = rep->rep_egen;

    /*
     * If this site (sender of the VOTE1) is the first to the party, simply
     * initialize values from the message.  Otherwise, see if the site knows
     * about more sites, and/or requires more votes, than we do.
     */
    if (!IN_ELECTION_TALLY(rep)) {
        fld_set(&(rep->rep_elect_flags), REP_E_TALLY);
        rep->rep_nsites = vi->nsites;
        rep->rep_nvotes = vi->nvotes;
    } else {
        if (vi->nsites > rep->rep_nsites)
            rep->rep_nsites = vi->nsites;
        if (vi->nvotes > rep->rep_nvotes)
            rep->rep_nvotes = vi->nvotes;
    }

    /*
     * Ignore vote1's if we're in phase 2.
     */
    if (fld_isset(rep->rep_elect_flags, REP_E_PHASE2)) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "In phase 2, ignoring vote1"));
        goto err;
    }

    /*
     * Record this vote.  If we're ignoring it, there's nothing more we need
     * to do.
     */
    ret = __rep_tally(env, rep, eid, &rep->rep_sites, vi->egen, 1);
    if (ret != 0) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Tally returned %d, sites %d", ret, rep->rep_sites));
        if (ret == DB_REP_IGNORE)
            ret = 0;
        goto err;
    }

    RPRINT(env,
           (env, DB_VERB_REP_ELECT,
            "Incoming vote: (eid)%d (pri)%lu %s (gen)%lu (egen)%lu (datagen)%lu [%lu,%lu]", eid,
            (unsigned long)vi->priority, f_isset(rp->flags, REPCTL_ELECTABLE) ? "ELECTABLE" : "", (unsigned long)rp->gen,
            (unsigned long)vi->egen, (unsigned long)vi->data_gen, (unsigned long)rp->lsn.file, (unsigned long)rp->lsn.offset));
    if (rep->rep_sites > 1)
        RPRINT(env,
               (env, DB_VERB_REP_ELECT,
                "Existing vote: (eid)%d (pri)%lu (gen)%lu (datagen)%lu (sites)%d [%lu,%lu]",
                rep->rep_winner, (unsigned long)rep->rep_w_priority, (unsigned long)rep->rep_w_gen, (unsigned long)rep->rep_w_datagen,
                rep->rep_sites, (unsigned long)rep->rep_w_lsn.file, (unsigned long)rep->rep_w_lsn.offset));

    __rep_cmp_vote(env, rep, eid, &rp->lsn, vi->priority, rp->gen, vi->data_gen, vi->tiebreaker,
                   rp->flags);
    /*
     * If you get a vote and you're not yet "in an election" at the proper
     * egen, we've already recorded this vote.  But that is all we need to
     * do.  But if you are in an election, check to see if we ought to send
     * an extra VOTE1.  We know that the VOTE1 we have received is not a
     * duplicated, because of the successful return from __rep_tally(),
     * above.
     */
    if (IN_ELECTION(rep)) {
        /*
         * If we're doing a full election, and we're into phase 1 (no
         * REP_E_TALLY), then resend, in case the sender of this VOTE1
         * missed our VOTE1.
         */
        if (rep->rep_full_elect && fld_isset((rep)->rep_elect_flags, REP_E_PHASE1)) {
            resend = 1;
            vote1 = rep->rep_vote1;
        }
    } else {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Not in election, but received vote1 0x%x 0x%x",
                     rep->rep_flags, rep->rep_elect_flags));
        ret = DB_REP_HOLDELECTION;
        goto err;
    }

    master = rep->rep_winner;
    lsn = rep->rep_w_lsn;
    if (IS_PHASE1_DONE(rep)) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Phase1 election done"));
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Voting for %d%s", master,
                     master == rep->rep_eid ? "(self)" : ""));
        fld_set(&(rep->rep_elect_flags), REP_E_PHASE2);
        fld_clear(&(rep->rep_elect_flags), REP_E_PHASE1);
        if (master == rep->rep_eid) {
            if ((ret = __rep_tally(env, rep, rep->rep_eid, &rep->rep_votes, egen, 2)) != 0 &&
                ret != DB_REP_IGNORE)
                goto err;
            ret = 0;
            RPRINT(env, (env, DB_VERB_REP_ELECT, "After phase 1 done: counted vote %d of %d",
                         rep->rep_votes, rep->rep_nvotes));
            if (I_HAVE_WON(rep, rep->rep_winner)) {
                __rep_elect_master(env, rep);
                elected = 1;
            }
            goto err;
        }
        REP_SYSTEM_UNLOCK(env);

        /* Vote for someone else. */
        __rep_send_vote(env, NULL, 0, 0, 0, 0, egen, 0, master, REP_VOTE2, 0);
    } else
err:
        REP_SYSTEM_UNLOCK(env);

    /*
     * Note that if we're elected, there's no need for resending our VOTE1,
     * even if we thought it might have been necessary a moment ago.
     */
    if (elected)
        ret = __rep_fire_elected(env, rep, egen);
    else if (resend)
        __rep_send_vote(env, &vote1.lsn, vote1.nsites, vote1.nvotes, vote1.priority,
                        vote1.tiebreaker, egen, vote1.data_gen, eid, REP_VOTE1, vote1.ctlflags);
    return ret;
}

/*
 *	Handle incoming vote2 message on a client.
 */
int __rep_vote2(struct __env *env, __rep_control_args *rp, struct db_dbt *rec, int eid)
{
    struct db_lsn lsn;
    REP_OLD_VOTE_INFO *ovi;
    __rep_vote_info_args tmpvi, *vi;

    int ret = 0;
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    RPRINT(env, (env, DB_VERB_REP_ELECT, "We received a vote%s",
                 f_isset(rep->rep_flags, REP_F_MASTER) ? " (master)" : ""));
    if (f_isset(rep->rep_flags, REP_F_MASTER)) {
        LOG_SYSTEM_LOCK(env);
        lsn = lp->lsn;
        LOG_SYSTEM_UNLOCK(env);
        (void)__rep_send_message(env, DB_EID_BROADCAST, REP_NEWMASTER, &lsn, NULL, 0, 0);
        if (IS_USING_LEASES(env))
            ret = __rep_lease_refresh(env);
        return ret;
    }

    REP_SYSTEM_LOCK(env);
    uint32_t egen = rep->rep_egen;

    /*
     * We might be the last to the party and we haven't had
     * time to tally all the vote1's, but others have and
     * decided we're the winner.  So, if we're in the process
     * of tallying sites, keep the vote so that when our
     * election thread catches up we'll have the votes we
     * already received.
     */
    /*
     * In 4.7 we changed to having fixed sized uint32_t's from
     * non-fixed 'int' fields in the vote structure.
     */
    if (rp->rep_version < DB_REPVERSION_47) {
        ovi = (REP_OLD_VOTE_INFO *)rec->data;
        tmpvi.egen = ovi->egen;
        tmpvi.nsites = (uint32_t)ovi->nsites;
        tmpvi.nvotes = (uint32_t)ovi->nvotes;
        tmpvi.priority = (uint32_t)ovi->priority;
        tmpvi.tiebreaker = ovi->tiebreaker;
    } else if ((ret = __rep_vote_info_unmarshal(env, &tmpvi, rec->data, rec->size, NULL)) != 0)
        return ret;
    vi = &tmpvi;
    if (!IN_ELECTION_TALLY(rep) && vi->egen >= rep->rep_egen) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Not in election gen %lu, at %lu, got vote",
                     (unsigned long)vi->egen, (unsigned long)rep->rep_egen));
        ret = DB_REP_HOLDELECTION;
        goto err;
    }

    /*
     * Record this vote.  In a VOTE2, the only valid entry
     * in the vote information is the election generation.
     *
     * There are several things which can go wrong that we
     * need to account for:
     * 1. If we receive a latent VOTE2 from an earlier election,
     * we want to ignore it.
     * 2. If we receive a VOTE2 from a site from which we never
     * received a VOTE1, we want to record it, because we simply
     * may be processing messages out of order or its vote1 got lost,
     * but that site got all the votes it needed to send it.
     * 3. If we have received a duplicate VOTE2 from this election
     * from the same site we want to ignore it.
     * 4. If this is from the current election and someone is
     * really voting for us, then we finally get to record it.
     */
    /*
     * Case 1.
     */
    if (vi->egen != rep->rep_egen) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Bad vote egen %lu.  Mine %lu", (unsigned long)vi->egen,
                     (unsigned long)rep->rep_egen));
        ret = 0;
        goto err;
    }

    /*
     * __rep_tally takes care of cases 2, 3 and 4.
     */
    ret = __rep_tally(env, rep, eid, &rep->rep_votes, vi->egen, 2);
    if (ret != 0) {
        if (ret == DB_REP_IGNORE)
            ret = 0;
        goto err;
    }
    RPRINT(env, (env, DB_VERB_REP_ELECT, "Counted vote %d of %d", rep->rep_votes, rep->rep_nvotes));
    if (I_HAVE_WON(rep, rep->rep_winner)) {
        __rep_elect_master(env, rep);
        ret = DB_REP_NEWMASTER;
    }

err:
    REP_SYSTEM_UNLOCK(env);
    if (ret == DB_REP_NEWMASTER)
        ret = __rep_fire_elected(env, rep, egen);
    return ret;
}

/*
 *	Handle incoming vote message on a client.  This will record either a
 *	VOTE1 or a VOTE2, depending on the "phase" value the caller passed in.
 *
 *	This function will return:
 *	    0                if we successfully tally the vote;
 *	    DB_REP_IGNORE    if the vote is properly ignored;
 *	    (anything else)  in case of an unexpected error.
 *
 *	!!! Caller must hold REP_SYSTEM_LOCK.
 */
static int __rep_tally(struct __env *env, REP *rep, int eid, uint32_t *countp, uint32_t egen, int phase)
{
    REP_VTALLY *tally, *vtp;
    uint32_t i;
    int ret;

    if (rep->rep_nsites > rep->rep_asites && (ret = __rep_grow_sites(env, rep->rep_nsites)) != 0) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Grow sites returned error %d", ret));
        return ret;
    }
    if (phase == 1)
        tally = R_ADDR(env->env_reginfo, rep->rep_tally_off);
    else
        tally = R_ADDR(env->env_reginfo, rep->rep_v2tally_off);
    vtp = &tally[0];
    for (i = 0; i < *countp;) {
        /*
         * Ignore votes from earlier elections (i.e. we've heard
         * from this site in this election, but its vote from an
         * earlier election got delayed and we received it now).
         * However, if we happened to hear from an earlier vote
         * and we recorded it and we're now hearing from a later
         * election we want to keep the updated one.  Note that
         * updating the entry will not increase the count.
         * Also ignore votes that are duplicates.
         */
        if (vtp->eid == eid) {
            RPRINT(env, (env, DB_VERB_REP_ELECT, "Tally found[%d] (%d, %lu), this vote (%d, %lu)",
                         i, vtp->eid, (unsigned long)vtp->egen, eid, (unsigned long)egen));
            if (vtp->egen >= egen)
                return DB_REP_IGNORE;
            else {
                vtp->egen = egen;
                return 0;
            }
        }
        i++;
        vtp = &tally[i];
    }

    /*
     * If we get here, we have a new voter we haven't seen before.  Tally
     * this vote.
     */
    RPRINT(env,
           (env, DB_VERB_REP_ELECT, "Tallying VOTE%d[%d] (%d, %lu)", phase, i, eid, (unsigned long)egen));

    vtp->eid = eid;
    vtp->egen = egen;
    (*countp)++;
    return 0;
}

/*
 *	Compare incoming vote1 message on a client.  Called with the db_rep
 *	mutex held.
 */
static void __rep_cmp_vote(struct __env *env, REP *rep, int eid, struct db_lsn *lsnp, uint32_t priority,
    uint32_t gen, uint32_t data_gen, uint32_t tiebreaker, uint32_t flags)
{
    int better, cmp, electable;

    cmp = log_compare(lsnp, &rep->rep_w_lsn);

    /*
     * Choose the election winner by a single TOTAL ORDER, so that every
     * site that tallies the same set of votes picks the same winner no
     * matter what order the votes arrived in.  The previous code (1) made
     * the first vote the winner outright and (2) let its last arm (equal
     * LSN => higher priority / tiebreaker) fire REGARDLESS of data_gen, so
     * a vote with an OLDER data_gen but an equal LSN and a higher priority
     * or tiebreaker could beat a vote with a NEWER data_gen.  Both make the
     * result order-dependent; (2) can elect a site with older data and roll
     * back a commit the newer site already had -- a durability bug, not
     * just a failure to settle.  The order below is the lexicographic one
     * the comment has always claimed, now applied uniformly:
     *
     *   1. electable beats not-electable;
     *   2. non-zero priority beats zero priority (mixed-version case: an
     *      old site sets priority 0 but ELECTABLE so it can still vote,
     *      yet a current-version non-zero-priority site should win);
     *   3. higher data_gen (more recent generation of data) wins;
     *   4. higher LSN wins;
     *   5. higher priority value wins;
     *   6. higher tiebreaker wins;
     *   7. higher eid wins -- the final discriminator, so the order is
     *      TOTAL on this site even if two votes tie on everything above.
     *      eids are local (repmgr numbers sites in the order it learns of
     *      them; base API eids are the application's), so this step makes
     *      each site independent of arrival order but does not make
     *      different sites agree.  The random 32-bit tiebreaker does that,
     *      except on an exact collision; a collision costs at most an
     *      extra election round, never a second master.
     *
     * A vote is electable iff it has non-zero priority OR carries the
     * ELECTABLE flag (the mixed-version semantics the comment describes).
     * rep->sites is the arrival position of this vote (__rep_tally does
     * (*countp)++ before calling us), so sites==1 is the first vote of this
     * election; it is compared against an empty winner the same way as the
     * rest, so there is no first-vote special case to make the choice
     * order-dependent.  (rep->winner is NOT reset between elections, so we
     * key the "empty winner" test off sites==1, not off rep->winner.)  A
     * non-electable vote never becomes the winner, so whenever there is a
     * running winner (sites>1) it is electable.
     */
    electable = (priority != 0 || flags_isset(flags, REPCTL_ELECTABLE));

    if (rep->rep_sites == 1) {
        /*
         * First vote: an electable vote becomes the winner; a
         * non-electable one leaves the winner empty.  We must set the
         * winner fields explicitly (they are stale from a prior
         * election), so handle this case directly rather than via the
         * "better" comparison below.
         */
        if (electable) {
            rep->rep_winner = eid;
            rep->rep_w_priority = priority;
            rep->rep_w_lsn = *lsnp;
            rep->rep_w_gen = gen;
            rep->rep_w_datagen = data_gen;
            rep->rep_w_tiebreaker = tiebreaker;
        } else {
            rep->rep_winner = DB_EID_INVALID;
            rep->rep_w_priority = 0;
            rep->rep_w_gen = 0;
            rep->rep_w_datagen = 0;
            lsn_set_zero(&rep->rep_w_lsn);
            rep->rep_w_tiebreaker = 0;
        }
        return;
    }

    /*
     * sites>1: compare this vote against the running (electable) winner by
     * the total order.  A non-electable vote never displaces the winner.
     */
    if (!electable)
        better = 0;
    else if (rep->rep_winner == DB_EID_INVALID)
        /* Winner slot is empty (every earlier vote was non-electable):
         * any electable vote takes it. */
        better = 1;
    else if ((priority != 0) != (rep->rep_w_priority != 0))
        /* 2: non-zero priority beats zero priority. */
        better = (priority != 0 && rep->rep_w_priority == 0);
    else if (data_gen != rep->rep_w_datagen)
        /* 3: higher data_gen wins. */
        better = (data_gen > rep->rep_w_datagen);
    else if (cmp != 0)
        /* 4: higher LSN wins. */
        better = (cmp > 0);
    else if (priority != rep->rep_w_priority)
        /* 5: higher priority value wins. */
        better = (priority > rep->rep_w_priority);
    else if (tiebreaker != rep->rep_w_tiebreaker)
        /* 6: higher tiebreaker wins. */
        better = (tiebreaker > rep->rep_w_tiebreaker);
    else
        /* 7: higher eid wins -- local, so it fixes the order on this
         * site only (see step 7 above). */
        better = (eid > rep->rep_winner);

    if (better) {
        RPRINT(env, (env, DB_VERB_REP_ELECT, "Accepting new vote"));
        rep->rep_winner = eid;
        rep->rep_w_priority = priority;
        rep->rep_w_lsn = *lsnp;
        rep->rep_w_gen = gen;
        rep->rep_w_datagen = data_gen;
        rep->rep_w_tiebreaker = tiebreaker;
    }
}

/*
 *	Initialize an election.  Sets beginp non-zero if the election is
 * already in progress; makes it 0 otherwise.  Leaves it untouched if we return
 * DB_REP_NEWMASTER.
 *
 * Caller holds the REP_SYSTEM mutex, and relies on us not dropping it.
 */
static int __rep_elect_init(struct __env *env, uint32_t nsites, uint32_t nvotes, int *beginp,
    uint32_t *otally)
{

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    int ret = 0;

    if (otally != NULL)
        *otally = fld_isset(rep->rep_elect_flags, REP_E_TALLY);

    DB_ASSERT(env, rep->rep_spent_egen <= rep->rep_egen);
    *beginp = rep->rep_spent_egen == rep->rep_egen;
    if (!*beginp) {
        /*
         * Make sure that we always initialize all the election fields
         * before putting ourselves in an election state.  That means
         * issuing calls that can fail (allocation) before setting all
         * the variables.
         */
        if (nsites > rep->rep_asites && (ret = __rep_grow_sites(env, nsites)) != 0)
            goto err;
        DB_ENV_TEST_RECOVERY(env, DB_TEST_ELECTINIT, ret, NULL);
        rep->rep_spent_egen = rep->rep_egen;

        STAT_INC(env, rep, election, rep->stat.st_elections, rep->egen);

        /*
         * If we're the first to the party, we simply set initial
         * values: pre-existing values would be left over from previous
         * election.
         */
        if (!IN_ELECTION_TALLY(rep)) {
            rep->rep_nsites = nsites;
            rep->rep_nvotes = nvotes;
        } else {
            if (nsites > rep->rep_nsites)
                rep->rep_nsites = nsites;
            if (nvotes > rep->rep_nvotes)
                rep->rep_nvotes = nvotes;
        }
    }
    DB_TEST_RECOVERY_LABEL
err:
    return ret;
}

/*
 *	Set up for new master from election.  Must be called with
 *	the replication region mutex held.
 */
static void __rep_elect_master(struct __env *env, REP *rep)
{
    if (f_isset(rep->rep_flags, REP_F_MASTERELECT | REP_F_MASTER)) {
        /* We've been through here already; avoid double counting. */
        return;
    }

    f_atomic_set(&rep->rep_flags, REP_F_MASTERELECT);
    STAT_INC(env, rep, election_won, rep->stat.st_elections_won, rep->egen);

    RPRINT(env, (env, DB_VERB_REP_ELECT, "Got enough votes to win; election done; (prev) gen %lu",
                 (unsigned long)rep->rep_gen));
}

static int __rep_fire_elected(struct __env *env, REP *rep, uint32_t egen)
{
    REP_EVENT_LOCK(env);
    if (rep->rep_notified_egen < egen) {
        __rep_fire_event(env, DB_EVENT_REP_ELECTED, NULL);
        rep->rep_notified_egen = egen;
    }
    REP_EVENT_UNLOCK(env);
    return 0;
}

/*
 * Compute a sleep interval.
 *
 * The user specifies an overall timeout function, but checking is cheap and the
 * timeout may be a generous upper bound.  So sleep for the smaller of .5s and
 * timeout/10.  Make sure we sleep at least 1usec if timeout < 10.
 */
#define SLEEPTIME(timeout) ((timeout > 5000000) ? 500000 : ((timeout >= 10) ? timeout / 10 : 1))

/*
 * Sleep until the indicated phase is over, or the timeout expires.  The phase
 * is over when someone clears the phase flag (in the course of processing an
 * incoming message).  This could either be a normal progression one one phase
 * to the other, or it could be due to receiving a NEWMASTER or an egen change.
 * In all cases we simply return 0, and the caller should check the state of the
 * world (generally under mutex protection) to decide what to do next.
 */
static int __rep_wait(struct __env *env, db_timeout_t *timeoutp, int full_elect, uint32_t egen,
    uint32_t flags)
{

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    int done = 0;

    uint32_t timeout = *timeoutp;
    uint32_t sleeptime = SLEEPTIME(timeout);
    uint32_t sleeptotal = 0;
    while (sleeptotal < timeout) {
        __os_yield(env, 0, sleeptime);
        sleeptotal += sleeptime;
        REP_SYSTEM_LOCK(env);
        /*
         * Check if group membership changed while we were
         * sleeping.  Specifically we're trying for a full
         * election and someone is telling us we're joining
         * a previously established replication group.  (This is not
         * applicable for the phase 0 wait, which uses a completely
         * unrelated timeout value.)
         */
        if (!flags_isset(flags, REP_E_PHASE0) && full_elect && f_isset(rep->rep_flags, REP_F_GROUP_ESTD)) {
            *timeoutp = rep->rep_elect_timeout;
            timeout = *timeoutp;
            if (sleeptotal >= timeout)
                done = 1;
            else
                sleeptime = SLEEPTIME(timeout);
        }

        if (egen != rep->rep_egen || !fld_isset(rep->rep_elect_flags, flags))
            done = 1;
        REP_SYSTEM_UNLOCK(env);

        if (done)
            return 0;
    }
    return 0;
}

/*
 *	Called to allocate more space in the election tally information.
 * Called with the rep mutex held.  We need to call the region mutex, so
 * we need to make sure that we *never* acquire those mutexes in the
 * opposite order.
 */
static int __rep_grow_sites(struct __env *env, uint32_t nsites)
{
    int ret, *tally;

    REP *rep = env->env_rep_handle->region;

    /*
     * Allocate either twice the current allocation or nsites,
     * whichever is more.
     */
    uint32_t nalloc = 2 * rep->rep_asites;
    if (nalloc < nsites)
        nalloc = nsites;

    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;

    /*
     * We allocate 2 tally regions, one for tallying VOTE1's and
     * one for VOTE2's.  Always grow them in tandem, because if we
     * get more VOTE1's we'll always expect more VOTE2's then too.
     */
    ret = __env_alloc(infop, (size_t)nalloc * sizeof(REP_VTALLY), &tally);
    if (ret == 0) {
        if (rep->rep_tally_off != INVALID_ROFF)
            __env_alloc_free(infop, R_ADDR(infop, rep->rep_tally_off));
        rep->rep_tally_off = R_OFFSET(infop, tally);
        ret = __env_alloc(infop, (size_t)nalloc * sizeof(REP_VTALLY), &tally);
        if (ret == 0) {
            /* Success */
            if (rep->rep_v2tally_off != INVALID_ROFF)
                __env_alloc_free(infop, R_ADDR(infop, rep->rep_v2tally_off));
            rep->rep_v2tally_off = R_OFFSET(infop, tally);
            rep->rep_asites = nalloc;
            rep->rep_nsites = nsites;
        } else {
            /*
             * We were unable to allocate both.  So, we must
             * free the first one and reinitialize.  If
             * v2tally_off is valid, it is from an old
             * allocation and we are clearing it all out due
             * to the error.
             */
            if (rep->rep_v2tally_off != INVALID_ROFF)
                __env_alloc_free(infop, R_ADDR(infop, rep->rep_v2tally_off));
            __env_alloc_free(infop, R_ADDR(infop, rep->rep_tally_off));
            rep->rep_v2tally_off = rep->rep_tally_off = INVALID_ROFF;
            rep->rep_asites = 0;
        }
    }
    if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
        return DB_RUNRECOVERY;
    return ret;
}

/*
 *	Send this site's vote for the election.
 */
static void __rep_send_vote(struct __env *env, struct db_lsn *lsnp, uint32_t nsites, uint32_t nvotes, uint32_t pri,
    uint32_t tie, uint32_t egen, uint32_t data_gen, int eid, uint32_t vtype, uint32_t flags)
{
    DB_REP *db_rep;
    struct db_dbt vote_dbt;
    REP *rep;
    REP_OLD_VOTE_INFO ovi;
    __rep_vote_info_args vi;
    __rep_vote_info_v5_args vi5;
    uint8_t buf[__REP_VOTE_INFO_SIZE];
    size_t len;

    db_rep = env->env_rep_handle;
    rep = db_rep->region;

    memset(&vi, 0, sizeof(vi));
    memset(&vote_dbt, 0, sizeof(vote_dbt));

    /*
     * In 4.7 we went to fixed sized fields.  They may not be
     * the same as the sizes in older versions.  In 5.2 we
     * added the data_gen.
     */
    if (rep->rep_version < DB_REPVERSION_47) {
        ovi.egen = egen;
        ovi.priority = (int)pri;
        ovi.nsites = (int)nsites;
        ovi.nvotes = (int)nvotes;
        ovi.tiebreaker = tie;
        dbt_init(&vote_dbt, &ovi, sizeof(ovi));
    } else if (rep->rep_version < DB_REPVERSION_52) {
        vi5.egen = egen;
        vi5.priority = pri;
        vi5.nsites = nsites;
        vi5.nvotes = nvotes;
        vi5.tiebreaker = tie;
        (void)__rep_vote_info_v5_marshal(env, &vi5, buf, __REP_VOTE_INFO_SIZE, &len);
        dbt_init(&vote_dbt, buf, len);
    } else {
        vi.egen = egen;
        vi.priority = pri;
        vi.nsites = nsites;
        vi.nvotes = nvotes;
        vi.tiebreaker = tie;
        vi.data_gen = data_gen;
        (void)__rep_vote_info_marshal(env, &vi, buf, __REP_VOTE_INFO_SIZE, &len);
        dbt_init(&vote_dbt, buf, len);
    }

    (void)__rep_send_message(env, eid, vtype, lsnp, &vote_dbt, flags, 0);
}
