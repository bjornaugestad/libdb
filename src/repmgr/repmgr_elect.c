#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"

static db_timeout_t __repmgr_compute_response_time(struct __env *);
static int __repmgr_elect(struct __env *, uint32_t, struct timespec *);
static int __repmgr_elect_main(struct __env *, REPMGR_RUNNABLE *);
static void *__repmgr_elect_thread(void *);
static int send_membership(struct __env *);

/*
 * Starts an election thread.
 *
 *
 * !!!
 * Caller must hold mutex.
 */
int __repmgr_init_election(struct __env *env, uint32_t flags)
{
    REPMGR_RUNNABLE *th;
    int ret;
    unsigned int i, new_size;


    DB_REP *db_rep = env->env_rep_handle;
    if (db_rep->repmgr_status == stopped) {
        RPRINT(env, (env, DB_VERB_REPMGR_MISC,
                     "ignoring elect thread request %#lx; repmgr is stopped", (unsigned long)flags));
        return 0;
    }

    /* Find an available slot, indexed by 'i'; allocate more if needed. */
    for (i = 0; i < db_rep->aelect_threads; i++) {
        th = db_rep->elect_threads[i];
        if (th == NULL)
            break;
        if (atomic_load_explicit(&th->finished, memory_order_acquire)) {
            ret = __repmgr_thread_join(th);
            if (ret != 0)
                return ret;
            /* Reuse the space in a moment. */
            break;
        }
    }
    if (i == db_rep->aelect_threads) {
        new_size = db_rep->aelect_threads + 1;
        ret = __os_realloc(env, sizeof(REPMGR_RUNNABLE *) * new_size,
                                &db_rep->elect_threads);
        if (ret != 0)
            return ret;
        db_rep->aelect_threads = new_size;
        STAT(db_rep->region->mstat.st_max_elect_threads = new_size);
        th = db_rep->elect_threads[i] = NULL;
    }

    if (th == NULL && (th = malloc(sizeof(REPMGR_RUNNABLE))) == NULL)
        return ENOMEM;
    th->run = __repmgr_elect_thread;
    th->args.flags = flags;

    ret = __repmgr_thread_start(env, th);
    if (ret == 0)
        STAT(db_rep->region->mstat.st_elect_threads++);
    else {
        free(th);
        th = NULL;
    }
    db_rep->elect_threads[i] = th;

    return ret;
}

static void *__repmgr_elect_thread(void *argsp)
{
    int ret;

    REPMGR_RUNNABLE *th = argsp;
    struct __env *env = th->env;

    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "starting election thread"));

    ret = __repmgr_elect_main(env, th);
    if (ret != 0) {
        __db_err(env, ret, "election thread failed");
        (void)__repmgr_thread_failure(env, ret);
    }

    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "election thread is exiting"));
    atomic_store_explicit(&th->finished, true, memory_order_release);
    return NULL;
}

static int __repmgr_elect_main(struct __env *env, REPMGR_RUNNABLE *th)
{
    DB_REP *db_rep;
    REP *rep;
    struct timespec deadline;
    struct timespec failtime, now, repstart_time, target;
    db_timeout_t delay_time, response_time, tmp_time;
    unsigned long sec, usec;
    uint32_t flags;
    int done_repstart, ret, suppress_election;


    db_rep = env->env_rep_handle;
    rep = db_rep->region;
    flags = th->args.flags;

    if (flags_isset(flags, ELECT_F_EVENT_NOTIFY))
        DB_EVENT(env, DB_EVENT_REP_MASTER_FAILURE, NULL);

    /*
     * If leases are enabled, delay the election to allow any straggler
     * messages to get processed that might grant our lease again and
     * fool the base code into thinking the master is still there.
     * Any delay here offsets the time election code will wait for a
     * lease grant to expire.  So with leases we're not adding more delay.
     */
    if (fld_isset(db_rep->region->rep_config, REP_C_LEASE)) {
        /*
         * Use the smallest of the lease timeout, ack timeout,
         * or connection retry timeout.  We want to give straggler
         * messages a chance to get processed, but get an election
         * underway as soon as possible to find a master.
         */
        if ((ret = __rep_get_timeout(env->env_dbenv, DB_REP_LEASE_TIMEOUT, &delay_time)) != 0)
            goto out;
        if ((ret = __rep_get_timeout(env->env_dbenv, DB_REP_ACK_TIMEOUT, &tmp_time)) != 0)
            goto out;
        if (tmp_time < delay_time)
            delay_time = tmp_time;
        if ((ret = __rep_get_timeout(env->env_dbenv, DB_REP_CONNECTION_RETRY, &tmp_time)) != 0)
            goto out;
        if (tmp_time < delay_time)
            delay_time = tmp_time;
        sec = delay_time / US_PER_SEC;
        usec = delay_time % US_PER_SEC;
        RPRINT(env, (env, DB_VERB_REPMGR_MISC, "Election with leases pause sec %lu, usec %lu", sec,
                     usec));
        __os_yield(env, sec, usec);
    }

    /*
     * As a freshly started thread, lay claim to the title of being
     * "preferred".  If an older thread is sleeping for retry, when it wakes
     * up it will relinquish its role (since there's no need for multiple
     * threads to sleep and retry).
     */
    LOCK_MUTEX(db_rep->mutex);
    db_rep->preferred_elect_thr = th;
    UNLOCK_MUTEX(db_rep->mutex);

    /*
     * The 'done_repstart' flag keeps track of which was our most recent
     * operation (repstart or election), so that we can alternate
     * appropriately.  There are a few different ways this thread can be
     * invoked, and all but one specify some form of immediate election be
     * called.  The one exception is at initial start-up, where we
     * first probe for a master by sending out rep_start(CLIENT) calls.
     */
    if (flags_isset(flags, ELECT_F_IMMED)) {
        /*
         * When the election succeeds, we've successfully completed
         * everything we need to do.  If it fails in an unexpected way,
         * we abort all processing as usual.  The only time we need to
         * stay in here and do some more work is on DB_REP_UNAVAIL,
         * in which case we want to wait a while and retry later.
         */
        if ((ret = __repmgr_elect(env, flags, &failtime)) == DB_REP_UNAVAIL)
            done_repstart = FALSE;
        else
            goto out;
    } else {
        /*
         * We didn't really have an election failure, because in this
         * case we haven't even done an election yet.  But the timing
         * we want turns out the same: we want to wait for the election
         * retry time and then call for an election if nothing else
         * interesting happens before then.
         */
        __os_gettime(env, &failtime, CLOCK_MONOTONIC);

        /*
         * Although we didn't do a repstart in this thread, we know that
         * our caller did one just before creating the thread.
         */
        done_repstart = TRUE;
    }

    LOCK_MUTEX(db_rep->mutex);
    for (;;) {
        ret = 0;

        if (db_rep->repmgr_status == stopped)
            goto unlock;

        /*
         * If we've become the master (which could happen after an
         * election in another election thread), or we find we have a
         * working connection to a known master, then we're quite
         * content: that's really the essential purpose of this whole
         * thread.
         */
        if (__repmgr_master_is_known(env))
            goto unlock;

        /*
         * When circumstances force us to do an immediate election, we
         * may be forced to create multiple threads in order to do so.
         * But we certainly don't need multiple threads sleeping,
         * alternating and retrying.  The "preferred election thread" is
         * the one that has the authority and responsibility to
         * persevere until our work is done.  Note that this role can
         * switch from one thread to another, depending on the timing of
         * events.  In particular, when an election fails the thread
         * that got the failure becomes the chosen one that will remain
         * to avenge the failure.
         */
        if (db_rep->preferred_elect_thr != th)
            goto unlock;

        enum { WAIT_RETRY, ELECTION, REPSTART } action;
        __os_gettime(env, &now, CLOCK_MONOTONIC);

        /*
         * See if it's time to retry the operation.  Normally it's an
         * election we're interested in retrying.  But we refrain from
         * calling for elections if so configured.
         */
        suppress_election = flags_isset(flags, ELECT_F_STARTUP) ? db_rep->init_policy == DB_REP_CLIENT
                                                      : !fld_isset(rep->rep_config, REP_C_ELECTIONS);
        repstart_time = db_rep->repstart_time;
        target = suppress_election ? repstart_time : failtime;
        timespec_add_timeout(&target, rep->rep_election_retry_wait);
        if (timespec_cmp(&now, &target) >= 0) {
            /*
             * We've surpassed our target retry time.
             * However, elections should generally alternate with
             * rep_start calls, so do that if we haven't done one
             * since the last election.
             */
            action = suppress_election ? REPSTART : (done_repstart ? ELECTION : REPSTART);

        } else if (db_rep->new_connection) {
            /* Seen a recent new connection, let's do rep_start. */
            action = REPSTART;
        } else
            action = WAIT_RETRY;

        if (action != WAIT_RETRY) {
            response_time = __repmgr_compute_response_time(env);
            target = repstart_time;
            timespec_add_timeout(&target, response_time);
            if (timespec_cmp(&now, &target) < 0) {
                /* We haven't waited long enough. */
                action = WAIT_RETRY;
            }
        }

        if (action == WAIT_RETRY) {
            deadline.tv_sec = target.tv_sec;
            deadline.tv_nsec = target.tv_nsec;
            if ((ret = pthread_cond_timedwait(&db_rep->check_election, db_rep->mutex, &deadline)) !=
                    ETIMEDOUT &&
                ret != 0)
                goto unlock;
            continue;
        }

        UNLOCK_MUTEX(db_rep->mutex);
        if (action == ELECTION) {
            db_rep->new_connection = FALSE;
            if ((ret = __repmgr_elect(env, 0, &failtime)) == DB_REP_UNAVAIL)
                done_repstart = FALSE;
            else
                goto out;
            LOCK_MUTEX(db_rep->mutex);
            db_rep->preferred_elect_thr = th;
        } else {
            DB_ASSERT(env, action == REPSTART);

            db_rep->new_connection = FALSE;
            if ((ret = __repmgr_repstart(env, DB_REP_CLIENT)) != 0)
                goto out;
            done_repstart = TRUE;

            LOCK_MUTEX(db_rep->mutex);
            __os_gettime(env, &db_rep->repstart_time, CLOCK_MONOTONIC);
        }
    }

#ifdef HAVE_STATISTICS
    /*
     * We normally don't bother taking a mutex to increment statistics.  But
     * in this case, since we're incrementing and decrementing in pairs, it
     * could be very weird if we were "off somewhat".  For example, we could
     * get a negative value.  And this is not a high-traffic, performance-
     * critical path.
     *     On the other hand, it suffices to take repmgr's (handle-based)
     * mutex, rather than the rep mutex which normally protects shared
     * memory, since all election thread activity must be occurring in the
     * single listener process, under control of one single rep handle.
     */
out:
    LOCK_MUTEX(db_rep->mutex);
unlock:
    rep->mstat.st_elect_threads--;
    UNLOCK_MUTEX(db_rep->mutex);
#else
unlock:
    UNLOCK_MUTEX(db_rep->mutex);
out:
#endif
    return ret;
}

static db_timeout_t __repmgr_compute_response_time(struct __env *env)
{

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    /*
     * Avoid crowding operations too close together.  If we've just recently
     * done a rep_start, wait a moment in case there's a master out there,
     * to give it a chance to respond with a NEWMASTER message.  This is
     * particularly an issue at start-up time, when we're likely to have
     * several "new connection establishment" events bombarding us with lots
     * of rep_start requests in quick succession.
     *
     * We don't have a separate user configuration for rep_start response,
     * but it's reasonable to expect it to be similar to either the ack
     * timeout or the election timeout, whichever is smaller.  However, only
     * consider the ack timeout if all signs point to it being in use.
     */
    db_timeout_t ato = rep->rep_ack_timeout;
    db_timeout_t eto = rep->rep_elect_timeout;
    if (ato > 0 && rep->rep_perm_policy != DB_REPMGR_ACKS_NONE && rep->rep_priority > 0 && ato < eto)
        return ato;

    return eto;
}

static int __repmgr_elect(struct __env *env, uint32_t flags, struct timespec *failtimep)
{
    REP *rep;
    uint32_t invitation, nsites, nvotes;
    int ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;
    nsites = db_rep->region->rep_config_nsites;
    DB_ASSERT(env, nsites > 0);

    /*
     * With only 2 sites in the group, even a single failure could make it
     * impossible to get a majority.  So, fudge a little, unless the user
     * really wants strict safety.
     */
    if (nsites == 2 && !fld_isset(db_rep->region->rep_config, REP_C_2SITE_STRICT))
        nvotes = 1;
    else
        nvotes = ELECTION_MAJORITY(nsites);

    if (flags_isset(flags, ELECT_F_INVITEE)) {
        /*
         * We're going to the election party because we were invited by
         * another site.  Accept the other site's suggested value, if
         * it's reasonable.  (I.e., the other site may have wanted to do
         * a "fast" election after losing contact with the master.  If
         * so, let's not spoil it by imposing our own full nsites count
         * on it.)
         */
        rep = db_rep->region;
        invitation = rep->rep_nsites;
        if (invitation == nsites || invitation == nsites - 1) {
            nsites = invitation;
        }
    }
    if (flags_isset(flags, ELECT_F_FAST) && nsites > nvotes) {
        /*
         * If we're doing an election because we noticed that the master
         * failed, it's reasonable to expect that the master won't
         * participate.  By not waiting for its vote, we can probably
         * complete the election faster.  But note that we shouldn't
         * allow this to affect nvotes calculation.
         *
         * However, if we have 2 sites, and strict majority is turned
         * on, now nvotes would be 2, and it doesn't make sense to
         * rep_elect to see nsites of 1 in that case.  So only decrement
         * nsites if it currently exceeds nvotes.
         */
        nsites--;
    }
    /* The rule for leases overrides all of the above. */
    if (IS_USING_LEASES(env))
        nsites = 0;

    switch (ret = __rep_elect_int(env, nsites, nvotes, 0)) {
    case DB_REP_UNAVAIL:
        __os_gettime(env, failtimep, CLOCK_MONOTONIC);
        DB_EVENT(env, DB_EVENT_REP_ELECTION_FAILED, NULL);
        t_ret = send_membership(env);
        if (t_ret != 0)
            ret = t_ret;
        break;

    case 0:
        if (db_rep->takeover_pending)
            ret = __repmgr_claim_victory(env);
        break;

    case DB_REP_IGNORE:
        ret = 0;
        break;

    default:
        __db_err(env, ret, DB_STR("3629", "unexpected election failure"));
        break;
    }
    return ret;
}

/*
 * If an election fails with DB_REP_UNAVAIL, it could be because a participating
 * site has an obsolete, too-high notion of the group size.  (This could happen
 * if the site was down/disconnected during removal of some (other) sites.)  To
 * remedy this, broadcast a current copy of the membership list.  Since all
 * sites are doing this, and we always ratchet to the most up-to-date version,
 * this should bring all sites up to date.  We only do this after a failure,
 * during what will normally be an idle period anyway, so that we don't slow
 * down a first election following the loss of an active master.
 */
static int send_membership(struct __env *env)
{
    size_t len;
    int ret;

    DB_REP *db_rep = env->env_rep_handle;
    uint8_t *buf = NULL;
    LOCK_MUTEX(db_rep->mutex);
    ret = __repmgr_marshal_member_list(env, &buf, &len);
    if (ret != 0)
        goto out;
    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "Broadcast latest membership list"));
    ret = __repmgr_bcast_own_msg(env, REPMGR_SHARING, buf, len);
out:
    UNLOCK_MUTEX(db_rep->mutex);
    if (buf != NULL)
        free(buf);
    return ret;
}

/*
 * Becomes master after we've won an election, if we can.
 */
int __repmgr_claim_victory(struct __env *env)
{
    int ret;

    env->env_rep_handle->takeover_pending = FALSE;
    if ((ret = __repmgr_become_master(env)) == DB_REP_UNAVAIL) {
        ret = 0;
        RPRINT(env, (env, DB_VERB_REPMGR_MISC,
                     "Won election but lost race with DUPMASTER client intent"));
    }
    return ret;
}

/*
 * When turning on elections in an already-running system, check to see if we're
 * in a state where we need an election (i.e., we would have started one
 * previously if elections hadn't been turned off), and if so start one.
 */
int __repmgr_turn_on_elections(struct __env *env)
{

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    int ret = 0;

    DB_ASSERT(env, env_rep_on(env));
    LOCK_MUTEX(db_rep->mutex);
    if (db_rep->selector == NULL || !fld_isset(rep->rep_config, REP_C_ELECTIONS) ||
        __repmgr_master_is_known(env))
        goto out;

    ret = __repmgr_init_election(env, ELECT_F_IMMED);

out:
    UNLOCK_MUTEX(db_rep->mutex);
    return ret;
}
