#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2006, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_repmgr_conn_err.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"

typedef int (*HEARTBEAT_ACTION)(struct __env *);

static int accept_handshake(struct __env *, REPMGR_CONNECTION *, char *);
static int accept_v1_handshake(struct __env *, REPMGR_CONNECTION *, char *);
static void check_min_log_file(struct __env *);
static int dispatch_msgin(struct __env *, REPMGR_CONNECTION *);
static int prepare_input(struct __env *, REPMGR_CONNECTION *);
static int process_own_msg(struct __env *, REPMGR_CONNECTION *);
static int process_parameters __P((struct __env *, REPMGR_CONNECTION *, char *, unsigned int, uint32_t, int,
                                   uint32_t));
static int read_version_response(struct __env *, REPMGR_CONNECTION *);
static int record_permlsn(struct __env *, REPMGR_CONNECTION *);
static int __repmgr_call_election(struct __env *);
static int __repmgr_connector_main(struct __env *, REPMGR_RUNNABLE *);
static void *__repmgr_connector_thread(void *);
static int __repmgr_next_timeout __P((struct __env *, struct timespec *, HEARTBEAT_ACTION *));
static int __repmgr_retry_connections(struct __env *);
static int __repmgr_send_heartbeat(struct __env *);
static int __repmgr_try_one(struct __env *, int);
static int resolve_collision(struct __env *, REPMGR_SITE *, REPMGR_CONNECTION *);
static int send_version_response(struct __env *, REPMGR_CONNECTION *);

#define ONLY_HANDSHAKE(env, conn)                                                                  \
    do {                                                                                           \
        if (conn->msg_type != REPMGR_HANDSHAKE) {                                                  \
            __db_errx(env, DB_STR_A("3613", "unexpected msg type %d in state %d", "%d %d"),        \
                      (int)conn->msg_type, conn->state);                                           \
            return DB_REP_UNAVAIL;                                                               \
        }                                                                                          \
    } while (0)

void *__repmgr_select_thread(void *argsp)
{
    int ret;

    REPMGR_RUNNABLE *args = argsp;
    struct __env *env = args->env;

    ret = __repmgr_select_loop(env);
    if (ret != 0) {
        __db_err(env, ret, DB_STR("3614", "select loop failed"));
        (void)__repmgr_thread_failure(env, ret);
    }
    return NULL;
}

int __repmgr_bow_out(struct __env *env)
{

    DB_REP *db_rep = env->env_rep_handle;
    LOCK_MUTEX(db_rep->mutex);
    int ret = __repmgr_stop_threads(env);
    UNLOCK_MUTEX(db_rep->mutex);
    DB_EVENT(env, DB_EVENT_REP_LOCAL_SITE_REMOVED, NULL);
    return ret;
}

int __repmgr_accept(struct __env *env)
{
    REPMGR_CONNECTION *conn;
    ACCEPT_ADDR siaddr;
    int s;
    int ret;

    DB_REP *db_rep = env->env_rep_handle;
    socklen_t addrlen = sizeof(siaddr);
    s = accept(db_rep->listen_fd, (struct sockaddr *)&siaddr, &addrlen);
    if (s == -1) {
        /*
         * Some errors are innocuous and so should be ignored.  MSDN
         * Library documents the Windows ones; the Unix ones are
         * advocated in Stevens' UNPv1, section 16.6; and Linux
         * Application Development, p. 416.
         */
        switch (ret = net_errno) {
        case EINTR:
        case EWOULDBLOCK:
        case ECONNABORTED:
        case ENETDOWN:
#ifdef EPROTO
        case EPROTO:
#endif
        case ENOPROTOOPT:
        case EHOSTDOWN:
#ifdef ENONET
        case ENONET:
#endif
        case EHOSTUNREACH:
        case EOPNOTSUPP:
        case ENETUNREACH:
            VPRINT(env, (env, DB_VERB_REPMGR_MISC, "accept error %d considered innocuous", ret));
            return 0;
        default:
            __db_err(env, ret, DB_STR("3615", "accept error"));
            return ret;
        }
    }
    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "accepted a new connection"));

    if ((ret = __repmgr_new_connection(env, &conn, s, CONN_NEGOTIATE)) != 0) {
        (void)closesocket(s);
        return ret;
    }
    ret = __repmgr_set_keepalive(env, conn);
    if (ret != 0) {
        (void)__repmgr_destroy_conn(env, conn);
        return ret;
    }
    ret = __repmgr_set_nonblock_conn(conn);
    if (ret != 0) {
        __db_err(env, ret, DB_STR("3616", "can't set nonblock after accept"));
        (void)__repmgr_destroy_conn(env, conn);
        return ret;
    }

    /*
     * We don't yet know which site this connection is coming from.  So for
     * now, put it on the "orphans" list; we'll move it to the appropriate
     * site struct later when we discover who we're talking with, and what
     * type of connection it is.
     */
    conn->eid = -1;
    connq_insert_tail(&db_rep->connections, conn);
    conn->ref_count++;

    return 0;
}

/*
 * Computes how long we should wait for input, in other words how long until we
 * have to wake up and do something.  Returns TRUE if timeout is set; FALSE if
 * there is nothing to wait for.
 *
 * Note that the resulting timeout could be zero; but it can't be negative.
 */
int __repmgr_compute_timeout(struct __env *env, struct timespec *timeout)
{
    REPMGR_RETRY *retry;
    struct timespec now, t;

    DB_REP *db_rep = env->env_rep_handle;

    /*
     * There are two factors to consider: are heartbeats in use?  and, do we
     * have any sites with broken connections that we ought to retry?
     */
    int have_timeout = __repmgr_next_timeout(env, &t, NULL);

    /* List items are in order, so we only have to examine the first one. */
    if (!retryq_empty(&db_rep->retries)) {
        retry = retryq_first(&db_rep->retries);
        if (have_timeout) {
            /* Choose earliest timeout deadline. */
            t = timespec_cmp(&retry->time, &t) < 0 ? retry->time : t;
        } else {
            t = retry->time;
            have_timeout = TRUE;
        }
    }

    if (have_timeout) {
        __os_gettime(env, &now, CLOCK_MONOTONIC);
        if (timespec_cmp(&now, &t) >= 0)
            timespecclear(timeout);
        else {
            *timeout = t;
            timespecsub(timeout, &now);
        }
    }

    return have_timeout;
}

/*
 * Figures out the next heartbeat-related thing to be done, and when it should
 * be done.  The code is factored this way because this computation needs to be
 * done both before each select() call, and after (when we're checking for timer
 * expiration).
 */
static int __repmgr_next_timeout(struct __env *env, struct timespec *deadline, HEARTBEAT_ACTION *action)
{
    HEARTBEAT_ACTION my_action;
    REPMGR_CONNECTION *conn;
    REPMGR_SITE *master;
    struct timespec t;
    uint32_t version;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    if (rep->rep_master_id == db_rep->self_eid && rep->rep_heartbeat_frequency > 0) {
        t = db_rep->last_bcast;
        timespec_add_timeout(&t, rep->rep_heartbeat_frequency);
        my_action = __repmgr_send_heartbeat;
    } else if ((master = __repmgr_connected_master(env)) != NULL && !IS_SUBORDINATE(db_rep) &&
               rep->rep_heartbeat_monitor_timeout > 0) {
        version = 0;
        if ((conn = master->ref.conn.in) != NULL && IS_READY_STATE(conn->state))
            version = conn->version;
        if ((conn = master->ref.conn.out) != NULL && IS_READY_STATE(conn->state) &&
            conn->version > version)
            version = conn->version;
        if (version >= HEARTBEAT_MIN_VERSION) {
            /*
             * If we have a working connection to a heartbeat-aware
             * master, let's monitor it.  Otherwise there's really
             * nothing we can do.
             */
            t = master->last_rcvd_timestamp;
            timespec_add_timeout(&t, rep->rep_heartbeat_monitor_timeout);
            my_action = __repmgr_call_election;
        } else
            return FALSE;
    } else
        return FALSE;

    *deadline = t;
    if (action != NULL)
        *action = my_action;
    return TRUE;
}

/*
 * Sends a heartbeat message.
 *
 * repmgr also uses the heartbeat facility to manage rerequests.  We
 * send the master's current generation and max_perm_lsn with the heartbeat
 * message to help a client determine whether it has all master transactions.
 * When a client receives a heartbeat message, it also checks whether it
 * needs to rerequest anything.  Note that heartbeats must be enabled for
 * this rerequest processing to occur.
 */
static int __repmgr_send_heartbeat(struct __env *env)
{
    DB_REP *db_rep;
    REP *rep;
    struct db_dbt control, rec;
    __repmgr_permlsn_args permlsn;
    uint8_t buf[__REPMGR_PERMLSN_SIZE];
    unsigned int unused1, unused2;
    int ret, unused3;

    db_rep = env->env_rep_handle;
    rep = db_rep->region;

    permlsn.generation = rep->rep_gen;
    ret = __rep_get_maxpermlsn(env, &permlsn.lsn);
    if (ret != 0)
        return ret;
    __repmgr_permlsn_marshal(env, &permlsn, buf);
    control.data = buf;
    control.size = __REPMGR_PERMLSN_SIZE;

    dbt_init(&rec, NULL, 0);
    return (__repmgr_send_broadcast(env, REPMGR_HEARTBEAT, &control, &rec, &unused1, &unused2,
                                    &unused3));
}

REPMGR_SITE *__repmgr_connected_master(struct __env *env)
{

    DB_REP *db_rep = env->env_rep_handle;
    int master_id = db_rep->region->rep_master_id;

    if (!IS_KNOWN_REMOTE_SITE(master_id))
        return NULL;
    REPMGR_SITE *master = SITE_FROM_EID(master_id);
    if (master->state == SITE_CONNECTED)
        return master;
    return NULL;
}

static int __repmgr_call_election(struct __env *env)
{
    REPMGR_CONNECTION *conn;
    int ret;

    REPMGR_SITE *master = __repmgr_connected_master(env);
    if (master == NULL)
        return 0;
    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "heartbeat monitor timeout expired"));
    STAT(env->env_rep_handle->region->mstat.st_connection_drop++);
    if ((conn = master->ref.conn.in) != NULL && (ret = __repmgr_bust_connection(env, conn)) != 0)
        return ret;
    if ((conn = master->ref.conn.out) != NULL && (ret = __repmgr_bust_connection(env, conn)) != 0)
        return ret;
    return 0;
}

/*
 * !!!
 * Assumes caller holds the mutex.
 */
int __repmgr_check_timeouts(struct __env *env)
{
    struct timespec when, now;
    HEARTBEAT_ACTION action;
    int ret;

    /*
     * Figure out the next heartbeat-related thing to be done.  Then, if
     * it's time to do it, do so.
     */
    if (__repmgr_next_timeout(env, &when, &action)) {
        __os_gettime(env, &now, CLOCK_MONOTONIC);
        if (timespec_cmp(&when, &now) <= 0 && (ret = (*action)(env)) != 0)
            return ret;
    }

    return (__repmgr_retry_connections(env));
}

/*
 * Initiates connection attempts for any sites on the idle list whose retry
 * times have expired.
 */
static int __repmgr_retry_connections(struct __env *env)
{
    REPMGR_SITE *site;
    REPMGR_RETRY *retry;
    struct timespec now;
    int eid, ret;

    DB_REP *db_rep = env->env_rep_handle;
    __os_gettime(env, &now, CLOCK_MONOTONIC);

    while (!retryq_empty(&db_rep->retries)) {
        retry = retryq_first(&db_rep->retries);
        if (timespec_cmp(&retry->time, &now) >= 0)
            break; /* since items are in time order */

        retryq_remove(&db_rep->retries, retry);

        eid = retry->eid;
        free(retry);
        DB_ASSERT(env, IS_VALID_EID(eid));
        site = SITE_FROM_EID(eid);
        DB_ASSERT(env, site->state == SITE_PAUSING);

        if (site->membership == SITE_PRESENT) {
            ret = __repmgr_try_one(env, eid);
            if (ret != 0)
                return ret;
        } else
            site->state = SITE_IDLE;
    }
    return 0;
}

/*
 * !!!
 * Assumes caller holds the mutex.
 */
int __repmgr_first_try_connections(struct __env *env)
{
    REPMGR_SITE *site;
    int eid, ret;

    DB_REP *db_rep = env->env_rep_handle;
    FOR_EACH_REMOTE_SITE_INDEX(eid)
    {
        site = SITE_FROM_EID(eid);
        /*
         * Normally all sites would be IDLE here.  But if a user thread
         * triggered an auto-start in a subordinate process, our send()
         * function may have found new sites when it sync'ed site
         * addresses, and that action causes connection attempts to be
         * scheduled (resulting in PAUSING state here, or conceivably
         * even CONNECTING or CONNECTED).
         */
        if (site->state == SITE_IDLE && site->membership == SITE_PRESENT &&
            (ret = __repmgr_try_one(env, eid)) != 0)
            return ret;
    }
    return 0;
}

/*
 * Starts a thread to open a connection to the site at the given EID.
 */
static int __repmgr_try_one(struct __env *env, int eid)
{
    int ret;

    DB_REP *db_rep = env->env_rep_handle;
    DB_ASSERT(env, IS_VALID_EID(eid));
    REPMGR_SITE *site = SITE_FROM_EID(eid);
    REPMGR_RUNNABLE *th = site->connector;
    if (th == NULL) {
        ret = __os_malloc(env, sizeof(REPMGR_RUNNABLE), &th);
        if (ret != 0)
            return ret;
        site->connector = th;
    } else if (atomic_load_explicit(&th->finished, memory_order_acquire)) {
        ret = __repmgr_thread_join(th);
        if (ret != 0)
            return ret;
    } else {
        RPRINT(env, (env, DB_VERB_REPMGR_MISC,
                     "eid %lu previous connector thread still running; will retry", (unsigned long)eid));
        return (__repmgr_schedule_connection_attempt(env, eid, FALSE));
    }

    site->state = SITE_CONNECTING;

    th->run = __repmgr_connector_thread;
    th->args.eid = eid;
    ret = __repmgr_thread_start(env, th);
    if (ret != 0) {
        free(th);
        site->connector = NULL;
    }
    return ret;
}

static void *__repmgr_connector_thread(void *argsp)
{
    int ret;

    REPMGR_RUNNABLE *th = argsp;
    struct __env *env = th->env;

    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "starting connector thread, eid %u", th->args.eid));
    ret = __repmgr_connector_main(env, th);
    if (ret != 0) {
        __db_err(env, ret, DB_STR("3617", "connector thread failed"));
        (void)__repmgr_thread_failure(env, ret);
    }
    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "connector thread is exiting"));

    atomic_store_explicit(&th->finished, true, memory_order_release);
    return NULL;
}

static int __repmgr_connector_main(struct __env *env, REPMGR_RUNNABLE *th)
{
    REPMGR_CONNECTION *conn;
    struct db_repmgr_conn_err info;
    SITE_STRING_BUFFER site_string;
    int err, ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;
    ret = 0;

    LOCK_MUTEX(db_rep->mutex);
    DB_ASSERT(env, IS_VALID_EID(th->args.eid));
    REPMGR_SITE *site = SITE_FROM_EID(th->args.eid);
    if (site->state != SITE_CONNECTING && db_rep->repmgr_status == stopped)
        goto unlock;

    /*
     * Drop the mutex during operations that could block.  During those
     * times, the site struct could move (if we had to grow the sites
     * array), but host wouldn't.
     *
     * Also, during those times we might receive an incoming connection from
     * the site, which would change its state.  So, check state each time we
     * reacquire the mutex, and quit if the state of the world changed while
     * we were away.
     */
    repmgr_netaddr_t netaddr = site->net_addr;
    RPRINT(env, (env, DB_VERB_REPMGR_MISC, "connecting to %s",
                 __repmgr_format_site_loc(site, site_string)));
    UNLOCK_MUTEX(db_rep->mutex);

    ret = __repmgr_connect(env, &netaddr, &conn, &err);
    if (ret == 0) {
        DB_EVENT(env, DB_EVENT_REP_CONNECT_ESTD, &th->args.eid);
        LOCK_MUTEX(db_rep->mutex);
        ret = __repmgr_set_nonblock_conn(conn);
        if (ret != 0) {
            __db_err(env, ret, DB_STR("3618", "set_nonblock in connnect thread"));
            goto cleanup;
        }
        conn->type = REP_CONNECTION;
        site = SITE_FROM_EID(th->args.eid);
        if (site->state != SITE_CONNECTING || db_rep->repmgr_status == stopped)
            goto cleanup;

        conn->eid = th->args.eid;
        site = SITE_FROM_EID(th->args.eid);
        site->ref.conn.out = conn;
        site->state = SITE_CONNECTED;
        __os_gettime(env, &site->last_rcvd_timestamp, CLOCK_MONOTONIC);
        ret = __repmgr_wake_main_thread(env);
    } else if (ret == DB_REP_UNAVAIL) {
        /* Retryable error while trying to connect: retry later. */
        info.eid = th->args.eid;
        info.error = err;
        DB_EVENT(env, DB_EVENT_REP_CONNECT_TRY_FAILED, &info);
        STAT(db_rep->region->mstat.st_connect_fail++);

        LOCK_MUTEX(db_rep->mutex);
        site = SITE_FROM_EID(th->args.eid);
        if (site->state != SITE_CONNECTING || db_rep->repmgr_status == stopped) {
            ret = 0;
            goto unlock;
        }
        ret = __repmgr_schedule_connection_attempt(env, th->args.eid, FALSE);
    } else
        goto out;

    if (0) {
cleanup:
        if ((t_ret = __repmgr_destroy_conn(env, conn)) != 0 && ret == 0)
            ret = t_ret;
    }

unlock:
    UNLOCK_MUTEX(db_rep->mutex);
out:
    return ret;
}

int __repmgr_send_v1_handshake(struct __env *env, REPMGR_CONNECTION *conn, void *buf, size_t len)
{
    DB_REPMGR_V1_HANDSHAKE buffer;
    struct db_dbt cntrl, rec;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    repmgr_netaddr_t *my_addr = &SITE_FROM_EID(db_rep->self_eid)->net_addr;

    /*
     * We're about to send from a structure that has padding holes in it.
     * Initializing it keeps Valgrind happy, plus we really shouldn't be
     * sending out random garbage anyway (pro forma privacy issue).
     */
    memset(&buffer, 0, sizeof(buffer));
    buffer.version = 1;
    buffer.priority = htonl(rep->rep_priority);
    buffer.port = my_addr->port;
    cntrl.data = &buffer;
    cntrl.size = sizeof(buffer);

    rec.data = buf;
    rec.size = (uint32_t)len;

    /*
     * It would of course be disastrous to block the select() thread, so
     * pass the "maxblock" argument as 0.  Fortunately blocking should
     * never be necessary here, because the hand-shake is always the first
     * thing we send.  Which is a good thing, because it would be almost as
     * disastrous if we allowed ourselves to drop a handshake.
     */
    return (__repmgr_send_one(env, conn, REPMGR_HANDSHAKE, &cntrl, &rec, 0));
}

/*
 * !!!
 * Caller is assumed to hold repmgr->mutex, 'cuz we call queue_put() from here.
 */
int __repmgr_read_from_site(struct __env *env, REPMGR_CONNECTION *conn)
{
    REPMGR_SITE *site;
    int ret;

    DB_REP *db_rep = env->env_rep_handle;

    /*
     * Loop, just in case we get EINTR and need to restart the I/O.  (All
     * other branches return.)
     */
    for (;;) {
        switch ((ret = __repmgr_read_conn(conn))) {
        case EINTR:
            continue;

#if defined(DB_REPMGR_EAGAIN) && DB_REPMGR_EAGAIN != WOULDBLOCK
        case DB_REPMGR_EAGAIN:
#endif
        case WOULDBLOCK:
            return 0;

        case DB_REP_UNAVAIL:
            /* Error 0 is understood to mean EOF. */
            __repmgr_fire_conn_err_event(env, conn, 0);
            STAT(env->env_rep_handle->region->mstat.st_connection_drop++);
            return DB_REP_UNAVAIL;

        case 0:
            if (IS_VALID_EID(conn->eid)) {
                site = SITE_FROM_EID(conn->eid);
                __os_gettime(env, &site->last_rcvd_timestamp, CLOCK_MONOTONIC);
            }
            return (conn->reading_phase == SIZES_PHASE ? prepare_input(env, conn)
                                                       : dispatch_msgin(env, conn));

        default:
#ifdef EBADF
            DB_ASSERT(env, ret != EBADF);
#endif
            __repmgr_fire_conn_err_event(env, conn, ret);
            STAT(db_rep->region->mstat.st_connection_drop++);
            return DB_REP_UNAVAIL;
        }
    }
}

/*
 * Reads in the current input phase, as defined by the connection's IOVECS
 * struct.
 *
 * Returns DB_REP_UNAVAIL for EOF.
 *
 * Makes no assumption about synchronization: it's up to the caller to hold
 * mutex if necessary.
 */
int __repmgr_read_conn(REPMGR_CONNECTION *conn)
{
    size_t nr;
    int ret;

    /*
     * Keep reading pieces as long as we're making some progress, or until
     * we complete the current read phase as defined in iovecs.
     */
    for (;;) {
        ret = __repmgr_readv(conn->fd, &conn->iovecs.vectors[conn->iovecs.offset],
                                  conn->iovecs.count - conn->iovecs.offset, &nr);
        if (ret != 0)
            return ret;

        if (nr == 0)
            return DB_REP_UNAVAIL;

        if (__repmgr_update_consumed(&conn->iovecs, nr)) {
            /* We've fully read as much as we wanted. */
            return 0;
        }
    }
}

/*
 * Having finished reading the 9-byte message header, figure out what kind of
 * message we're about to receive, and prepare input buffers accordingly.  The
 * header includes enough information for us to figure out how much buffer space
 * we need to allocate (though in some cases we need to do a bit of computation
 * to arrive at the answer).
 *
 * Caller must hold mutex.
 */
static int prepare_input(struct __env *env, REPMGR_CONNECTION *conn)
{
#define MEM_ALIGN sizeof(double)
    struct db_dbt *dbt;
    __repmgr_msg_hdr_args msg_hdr;
    REPMGR_RESPONSE *resp;
    uint32_t control_size, rec_size, size;
    size_t memsize, control_offset, rec_offset;
    void *membase;

    DB_ASSERT(env, conn->reading_phase == SIZES_PHASE);

    /*
     * We can only get here after having read the full 9 bytes that we
     * expect, so this can't fail.
     */
    int ret = __repmgr_msg_hdr_unmarshal(env, &msg_hdr, conn->msg_hdr_buf, __REPMGR_MSG_HDR_SIZE, NULL);
    DB_ASSERT(env, ret == 0);

    __repmgr_iovec_init(&conn->iovecs);
    int skip = FALSE;

    switch ((conn->msg_type = msg_hdr.type)) {
    case REPMGR_HEARTBEAT:
        /*
         * The underlying byte-receiving mechanism will already have
         * noted the fact that we got some traffic on this connection,
         * which is all that is needed to monitor the heartbeat.  But
         * we also put the heartbeat message on the message queue so
         * that it will perform rerequest processing.
         */
    case REPMGR_REP_MESSAGE:
        env->env_rep_handle->seen_repmsg = TRUE;
        control_size = REP_MSG_CONTROL_SIZE(msg_hdr);
        rec_size = REP_MSG_REC_SIZE(msg_hdr);
        if (control_size == 0) {
            if (conn->msg_type == REPMGR_HEARTBEAT) {
                /*
                 * Got an old-style heartbeat without payload,
                 * nothing to do.
                 */
                skip = TRUE;
                break;
            } else {
                __db_errx(env, DB_STR("3619", "illegal size for rep msg"));
                return DB_REP_UNAVAIL;
            }
        }
        /*
         * Allocate a block of memory large enough to hold a
         * DB_REPMGR_MESSAGE wrapper, plus the (one or) two struct db_dbt
         * data areas that it points to.  Start by calculating
         * the total memory needed.
         */
        memsize = DB_ALIGN(sizeof(REPMGR_MESSAGE), MEM_ALIGN);
        control_offset = memsize;
        memsize += control_size;
        if (rec_size > 0) {
            memsize = DB_ALIGN(memsize, MEM_ALIGN);
            rec_offset = memsize;
            memsize += rec_size;
        }

        ret = __os_malloc(env, memsize, &membase);
        if (ret != 0)
            return ret;

        conn->input.rep_message = membase;
        conn->input.rep_message->msg_hdr = msg_hdr;
        conn->input.rep_message->v.repmsg.originating_eid = conn->eid;

        dbt_init(&conn->input.rep_message->v.repmsg.control, (uint8_t *)membase + control_offset,
                    control_size);
        __repmgr_add_dbt(&conn->iovecs, &conn->input.rep_message->v.repmsg.control);

        if (rec_size > 0) {
            dbt_init(&conn->input.rep_message->v.repmsg.rec,
                        (rec_size > 0 ? (uint8_t *)membase + rec_offset : NULL), rec_size);
            __repmgr_add_dbt(&conn->iovecs, &conn->input.rep_message->v.repmsg.rec);
        } else
            dbt_init(&conn->input.rep_message->v.repmsg.rec, NULL, 0);
        break;

    case REPMGR_APP_MESSAGE:
        /*
         * We need a buffer big enough to hold the REPMGR_MESSAGE struct
         * and the data that we expect to receive on the wire.  We must
         * extend the struct size for the variable-length struct db_dbt array at
         * the end.
         */
        size = DB_ALIGN(
            (size_t)(sizeof(REPMGR_MESSAGE) + APP_MSG_SEGMENT_COUNT(msg_hdr) * sizeof(struct db_dbt)),
            MEM_ALIGN);
        memsize = size + APP_MSG_BUFFER_SIZE(msg_hdr);
        ret = __os_malloc(env, memsize, &membase);
        if (ret != 0)
            return ret;
        conn->input.rep_message = membase;
        conn->input.rep_message->msg_hdr = msg_hdr;
        conn->input.rep_message->v.appmsg.conn = conn;

        dbt_init(&conn->input.rep_message->v.appmsg.buf, (uint8_t *)membase + size,
                    APP_MSG_BUFFER_SIZE(msg_hdr));
        __repmgr_add_dbt(&conn->iovecs, &conn->input.rep_message->v.appmsg.buf);
        break;

    case REPMGR_OWN_MSG:
        size = sizeof(REPMGR_MESSAGE) + REPMGR_OWN_BUF_SIZE(msg_hdr);
        ret = __os_malloc(env, size, &membase);
        if (ret != 0)
            return ret;
        conn->input.rep_message = membase;
        conn->input.rep_message->msg_hdr = msg_hdr;

        /*
         * Save "conn" pointer in case this turns out to be a one-shot
         * request.  If it isn't, it won't matter.
         */
        /*
         * An OWN msg that arrives in PARAMETERS state has bypassed the
         * final handshake, implying that this connection is to be used
         * for a one-shot GMDB request.
         */
        if (REPMGR_OWN_BUF_SIZE(msg_hdr) == 0) {
            __db_errx(env, DB_STR_A("3680", "invalid own buf size %lu in prepare_input", "%lu"),
                      (unsigned long)REPMGR_OWN_BUF_SIZE(msg_hdr));
            return DB_REP_UNAVAIL;
        }
        dbt_init(&conn->input.rep_message->v.gmdb_msg.request,
                    (uint8_t *)membase + sizeof(REPMGR_MESSAGE), REPMGR_OWN_BUF_SIZE(msg_hdr));
        __repmgr_add_dbt(&conn->iovecs, &conn->input.rep_message->v.gmdb_msg.request);
        break;

    case REPMGR_APP_RESPONSE:
        size = APP_RESP_BUFFER_SIZE(msg_hdr);
        conn->cur_resp = APP_RESP_TAG(msg_hdr);
        if (conn->cur_resp >= conn->aresp) {
            __db_errx(env, DB_STR_A("3681", "invalid cur resp %lu in prepare_input", "%lu"),
                      (unsigned long)conn->cur_resp);
            return DB_REP_UNAVAIL;
        }
        resp = &conn->responses[conn->cur_resp];
        DB_ASSERT(env, f_isset(resp->flags, RESP_IN_USE));

        dbt = &resp->dbt;

        /*
         * Prepare to read message body into either the user-supplied
         * buffer, or one we allocate here.
         */
        ret = 0;
        if (!f_isset(resp->flags, RESP_THREAD_WAITING)) {
            /* Caller already timed out; allocate dummy buffer. */
            if (size > 0) {
                memset(dbt, 0, sizeof(*dbt));
                ret = __os_malloc(env, size, &dbt->data);
                f_set(&resp->flags, RESP_DUMMY_BUF);
            } else
                f_clear(&resp->flags, RESP_IN_USE);
        } else if (f_isset(dbt->flags, DB_DBT_MALLOC))
            ret = __os_umalloc(env, size, &dbt->data);
        else if (f_isset(dbt->flags, DB_DBT_REALLOC)) {
            if (dbt->data == NULL || dbt->size < size)
                ret = __os_urealloc(env, size, &dbt->data);
        } else if (f_isset(dbt->flags, DB_DBT_USERMEM)) {
            /* Recipient should have checked size limit. */
            DB_ASSERT(env, size <= dbt->ulen);
        }
        dbt->size = size;
        if (ret != 0)
            return ret;

        if (size > 0) {
            __repmgr_add_dbt(&conn->iovecs, dbt);
            f_set(&resp->flags, RESP_READING);
        } else {
            skip = TRUE;
            if (f_isset(resp->flags, RESP_THREAD_WAITING)) {
                f_set(&resp->flags, RESP_COMPLETE);
                ret = __repmgr_wake_waiters(env, &conn->response_waiters);
                if (ret != 0)
                    return ret;
            }
        }
        break;

    case REPMGR_RESP_ERROR:
        DB_ASSERT(env, RESP_ERROR_TAG(msg_hdr) < conn->aresp && conn->responses != NULL);
        resp = &conn->responses[RESP_ERROR_TAG(msg_hdr)];
        DB_ASSERT(env, !f_isset(resp->flags, RESP_READING));
        if (f_isset(resp->flags, RESP_THREAD_WAITING)) {
            f_set(&resp->flags, RESP_COMPLETE);

            /*
             * struct db errors are always negative, but we only send
             * unsigned values on the wire.
             */
            resp->ret = -((int)RESP_ERROR_CODE(msg_hdr));
            ret = __repmgr_wake_waiters(env, &conn->response_waiters);
            if (ret != 0)
                return ret;
        } else
            f_clear(&resp->flags, RESP_IN_USE);
        skip = TRUE;
        break;

    case REPMGR_HANDSHAKE:
    case REPMGR_PERMLSN:
        if ((ret = __repmgr_prepare_simple_input(env, conn, &msg_hdr)) != 0)
            return ret;
        break;

    default:
        __db_errx(env, DB_STR_A("3676", "unexpected msg type %lu in prepare_input", "%lu"),
                  (unsigned long)conn->msg_type);
        return DB_REP_UNAVAIL;
    }

    if (skip) {
        /*
         * We can skip the DATA_PHASE, because the current message type
         * only has a header, no following data.
         */
        __repmgr_reset_for_reading(conn);
    } else
        conn->reading_phase = DATA_PHASE;

    return 0;
}

int __repmgr_prepare_simple_input(struct __env *env, REPMGR_CONNECTION *conn, __repmgr_msg_hdr_args *msg_hdr)
{
    int ret;

    uint32_t control_size = REP_MSG_CONTROL_SIZE(*msg_hdr);
    uint32_t rec_size = REP_MSG_REC_SIZE(*msg_hdr);

    struct db_dbt *dbt = &conn->input.repmgr_msg.cntrl;
    if ((dbt->size = control_size) > 0) {
        ret = __os_malloc(env, dbt->size, &dbt->data);
        if (ret != 0)
            return ret;
        __repmgr_add_dbt(&conn->iovecs, dbt);
    }

    dbt = &conn->input.repmgr_msg.rec;
    if ((dbt->size = rec_size) > 0) {
        ret = __os_malloc(env, dbt->size, &dbt->data);
        if (ret != 0) {
            dbt = &conn->input.repmgr_msg.cntrl;
            if (dbt->size > 0)
                free(dbt->data);
            return ret;
        }
        __repmgr_add_dbt(&conn->iovecs, dbt);
    }
    return 0;
}

/*
 * Processes an incoming message, depending on our current state.
 *
 * Caller must hold mutex.
 */
static int dispatch_msgin(struct __env *env, REPMGR_CONNECTION *conn)
{
    REPMGR_SITE *site;
    REPMGR_RUNNABLE *th;
    REPMGR_RESPONSE *resp;
    struct db_dbt *dbt;
    char *hostname;
    int eid, ret;

    DB_ASSERT(env, conn->reading_phase == DATA_PHASE);
    DB_REP *db_rep = env->env_rep_handle;

    switch (conn->state) {
    case CONN_CONNECTED:
        /*
         * In this state, we know we're working with an outgoing
         * connection.  We've sent a version proposal, and now expect
         * the response (which could be a dumb old V1 handshake).
         */
        ONLY_HANDSHAKE(env, conn);

        /*
         * Here is a good opportunity to clean up this site's connector
         * thread, because we generally come through here after making
         * an outgoing connection, yet we're out of the main loop, so we
         * don't hit this often.
         */
        eid = conn->eid;
        DB_ASSERT(env, IS_KNOWN_REMOTE_SITE(conn->eid));
        site = SITE_FROM_EID(eid);
        th = site->connector;
        if (th != NULL && atomic_load_explicit(&th->finished, memory_order_acquire)) {
            ret = __repmgr_thread_join(th);
            if (ret != 0)
                return ret;
            free(th);
            site->connector = NULL;
        }

        ret = read_version_response(env, conn);
        if (ret != 0)
            return ret;
        break;

    case CONN_NEGOTIATE:
        /*
         * Since we're in this state, we know we're working with an
         * incoming connection, and this is the first message we've
         * received.  So it must be a version negotiation proposal (or a
         * legacy V1 handshake).  (We'll verify this of course.)
         */
        ONLY_HANDSHAKE(env, conn);
        ret = send_version_response(env, conn);
        if (ret != 0)
            return ret;
        break;

    case CONN_PARAMETERS:
        /*
         * We've previously agreed on a (>1) version, so we expect
         * either the other side's parameters handshake, or possibly a
         * GMDB request on a one-shot, dedicated connection.
         */
        switch (conn->msg_type) {
        case REPMGR_HANDSHAKE:
            dbt = &conn->input.repmgr_msg.rec;
            hostname = dbt->data;
            hostname[dbt->size - 1] = '\0';
            ret = accept_handshake(env, conn, hostname);
            if (ret != 0)
                return ret;
            conn->state = CONN_READY;
            break;
        case REPMGR_OWN_MSG:
            /*
             * GM change requests arrive in their own dedicated
             * connections, and when they're served the entire
             * connection isn't needed any more.  So the message
             * processing thread will do the entire job of serving
             * the request and finishing off the connection; so we
             * don't have to read it any more.  Note that normally
             * whenever we remove a connection from our list we
             * decrement the reference count; but we also increment
             * it whenever we pass a reference over to the message
             * processing threads' queue.  So in this case it's a
             * wash.
             */
            conn->input.rep_message->v.gmdb_msg.conn = conn;
            connq_remove(&db_rep->connections, conn);
            ret = __repmgr_queue_put(env, conn->input.rep_message);
            if (ret != 0)
                return ret;
            break;

        default:
            __db_errx(env, DB_STR_A("3620", "unexpected msg type %d in PARAMETERS state", "%d"),
                      (int)conn->msg_type);
            return DB_REP_UNAVAIL;
        }

        break;

    case CONN_READY:
    case CONN_CONGESTED:
        /*
         * We have a complete message, so process it.  Acks and
         * handshakes get processed here, in line.  Regular rep messages
         * get posted to a queue, to be handled by a thread from the
         * message thread pool.
         */
        switch (conn->msg_type) {
        case REPMGR_PERMLSN:
            if ((ret = record_permlsn(env, conn)) != 0)
                return ret;
            break;

        case REPMGR_HEARTBEAT:
        case REPMGR_APP_MESSAGE:
        case REPMGR_REP_MESSAGE:
            if ((ret = __repmgr_queue_put(env, conn->input.rep_message)) != 0)
                return ret;
            /*
             * The queue has taken over responsibility for the
             * rep_message buffer, and will free it later.
             */
            if (conn->msg_type == REPMGR_APP_MESSAGE)
                conn->ref_count++;
            break;

        case REPMGR_OWN_MSG:
            /*
             * Since we're in one of the "ready" states we know this
             * isn't a one-shot request, so we are not giving
             * ownership of this connection over to the message
             * thread queue; we're going to keep reading on it
             * ourselves.  The message thread that processes this
             * request has no need for a connection anyway, since
             * there is no response that needs to be returned.
             */
            conn->input.rep_message->v.gmdb_msg.conn = NULL;
            ret = process_own_msg(env, conn);
            if (ret != 0)
                return ret;
            break;

        case REPMGR_APP_RESPONSE:
            DB_ASSERT(env, conn->cur_resp < conn->aresp && conn->responses != NULL);
            resp = &conn->responses[conn->cur_resp];
            DB_ASSERT(env, f_isset(resp->flags, RESP_READING));
            f_clear(&resp->flags, RESP_READING);
            if (f_isset(resp->flags, RESP_THREAD_WAITING)) {
                f_set(&resp->flags, RESP_COMPLETE);
                ret = __repmgr_wake_waiters(env, &conn->response_waiters);
                if (ret != 0)
                    return ret;
            } else {
                /*
                 * If the calling thread is no longer with us,
                 * yet we're reading, it can only mean we're
                 * reading into a dummy buffer, so free it now.
                 */
                DB_ASSERT(env, f_isset(resp->flags, RESP_DUMMY_BUF));
                free(resp->dbt.data);
                f_clear(&resp->flags, RESP_IN_USE);
            }
            break;

        case REPMGR_RESP_ERROR:
        default:
            __db_errx(env, DB_STR_A("3621", "unexpected msg type rcvd in ready state: %d", "%d"),
                      (int)conn->msg_type);
            return DB_REP_UNAVAIL;
        }
        break;

    case CONN_DEFUNCT:
        break;

    default:
        DB_ASSERT(env, FALSE);
    }

    switch (conn->msg_type) {
    case REPMGR_HANDSHAKE:
    case REPMGR_PERMLSN:
        dbt = &conn->input.repmgr_msg.cntrl;
        if (dbt->size > 0)
            free(dbt->data);
        dbt = &conn->input.repmgr_msg.rec;
        if (dbt->size > 0)
            free(dbt->data);
        break;
    default:
        /*
         * Some messages in REPMGR_OWN_MSG format are also handled
         */
        break;
    }
    __repmgr_reset_for_reading(conn);
    return 0;
}

/*
 * Process one of repmgr's "own" message types, and one that occurs on a regular
 * (not one-shot) connection.
 */
static int process_own_msg(struct __env *env, REPMGR_CONNECTION *conn)
{
    DB_REP *db_rep;
    struct db_dbt *dbt;
    REPMGR_SITE *site;
    REPMGR_MESSAGE *msg;
    __repmgr_connect_reject_args reject;
    __repmgr_parm_refresh_args parms;

    int ret = 0;
    /*
     * Set "msg" to point to the message struct.  If we do all necessary
     * processing here now, leave it set so that it can be freed.  On the
     * other hand, if we pass it off to the message queue for later
     * processing by a message thread, we want to avoid freeing the memory
     * here, so clear the pointer in such a case.
     */
    switch (REPMGR_OWN_MSG_TYPE((msg = conn->input.rep_message)->msg_hdr)) {
    case REPMGR_CONNECT_REJECT:
        dbt = &msg->v.gmdb_msg.request;
        if ((ret = __repmgr_connect_reject_unmarshal(env, &reject, dbt->data, dbt->size, NULL)) !=
            0)
            return DB_REP_UNAVAIL;

        /*
         * If we're being rejected by someone who has more up-to-date
         * membership information than we do, it means we have been
         * removed from the group.  If we've just gotten started, we can
         * make one attempt at automatically rejoining; otherwise we bow
         * out gracefully.
         */
        RPRINT(env, (env, DB_VERB_REPMGR_MISC, "got rejection msg citing version %lu/%lu",
                     (unsigned long)reject.gen, (unsigned long)reject.version));

        if (__repmgr_gmdb_version_cmp(env, reject.gen, reject.version) > 0) {
            if (env->env_rep_handle->seen_repmsg)
                ret = DB_DELETED;
            else if ((ret = __repmgr_defer_op(env, REPMGR_REJOIN)) == 0)
                ret = DB_REP_UNAVAIL;
        } else
            ret = DB_REP_UNAVAIL;
        DB_ASSERT(env, ret != 0);
        return ret;

    case REPMGR_SHARING:
        if ((ret = __repmgr_queue_put(env, msg)) != 0)
            return ret;
        /* Show that we no longer own this memory. */
        msg = NULL;
        break;

    case REPMGR_PARM_REFRESH:
        dbt = &conn->input.rep_message->v.gmdb_msg.request;
        if ((ret = __repmgr_parm_refresh_unmarshal(env, &parms, dbt->data, dbt->size, NULL)) != 0)
            return DB_REP_UNAVAIL;
        db_rep = env->env_rep_handle;
        DB_ASSERT(env, conn->type == REP_CONNECTION && IS_KNOWN_REMOTE_SITE(conn->eid));
        site = SITE_FROM_EID(conn->eid);
        site->ack_policy = (int)parms.ack_policy;
        if (f_isset((&parms)->flags, ELECTABLE_SITE))
            f_set(&site->flags, SITE_ELECTABLE);
        else
            f_clear(&site->flags, SITE_ELECTABLE);
        f_set(&site->flags, SITE_HAS_PRIO);
        break;

    case REPMGR_GM_FAILURE:
    case REPMGR_GM_FORWARD:
    case REPMGR_JOIN_REQUEST:
    case REPMGR_JOIN_SUCCESS:
    case REPMGR_REMOVE_REQUEST:
    case REPMGR_RESOLVE_LIMBO:
    default:
        __db_errx(env, DB_STR_A("3677", "unexpected msg type %lu in process_own_msg", "%lu"),
                  (unsigned long)REPMGR_OWN_MSG_TYPE(msg->msg_hdr));
        return DB_REP_UNAVAIL;
    }
    /*
     * If we haven't given ownership of the msg buffer to another thread,
     * free it now.
     */
    if (msg != NULL)
        free(msg);
    return ret;
}

/*
 * Examine and verify the incoming version proposal message, and send an
 * appropriate response.
 */
static int send_version_response(struct __env *env, REPMGR_CONNECTION *conn)
{
    DB_REP *db_rep;
    __repmgr_version_proposal_args versions;
    __repmgr_version_confirmation_args conf;
    repmgr_netaddr_t *my_addr;
    char *hostname;
    uint8_t buf[__REPMGR_VERSION_CONFIRMATION_SIZE + 1];
    struct db_dbt vi;
    int ret;

    db_rep = env->env_rep_handle;
    my_addr = &SITE_FROM_EID(db_rep->self_eid)->net_addr;

    ret = __repmgr_find_version_info(env, conn, &vi);
    if (ret != 0)
        return ret;
    if (vi.size == 0) {
        /* No version info, so we must be talking to a v1 site. */
        hostname = conn->input.repmgr_msg.rec.data;
        ret = accept_v1_handshake(env, conn, hostname);
        if (ret != 0)
            return ret;
        ret = __repmgr_send_v1_handshake(env, conn, my_addr->host,
                                              strlen(my_addr->host) + 1);
        if (ret != 0)
            return ret;
        conn->state = CONN_READY;
    } else {
        if ((ret = __repmgr_version_proposal_unmarshal(env, &versions, vi.data, vi.size, NULL)) !=
            0)
            return DB_REP_UNAVAIL;

        if (DB_REPMGR_VERSION >= versions.min && DB_REPMGR_VERSION <= versions.max)
            conf.version = DB_REPMGR_VERSION;
        else if (versions.max >= DB_REPMGR_MIN_VERSION && versions.max <= DB_REPMGR_VERSION)
            conf.version = versions.max;
        else {
            /*
             * User must have wired up a combination of versions
             * exceeding what we said we'd support.
             */
            __db_errx(env, DB_STR_A("3622", "No available version between %lu and %lu", "%lu %lu"),
                      (unsigned long)versions.min, (unsigned long)versions.max);
            return DB_REP_UNAVAIL;
        }
        conn->version = conf.version;

        __repmgr_version_confirmation_marshal(env, &conf, buf);
        buf[__REPMGR_VERSION_CONFIRMATION_SIZE] = '\0';
        DB_ASSERT(env, !IS_SUBORDINATE(db_rep));
        ret = __repmgr_send_handshake(env, conn, buf, sizeof(buf), 0);
        if (ret != 0)
            return ret;

        conn->state = CONN_PARAMETERS;
    }
    return ret;
}

/*
 * Sends a version-aware handshake to the remote site, only after we've verified
 * that it is indeed version-aware.  We can send either v2 or v3 handshake,
 * depending on the connection's version.
 */
int __repmgr_send_handshake(struct __env *env, REPMGR_CONNECTION *conn, void *opt, size_t optlen,
    uint32_t flags)
{
    struct db_dbt cntrl, rec;
    __repmgr_handshake_args hs;
    __repmgr_v2handshake_args v2hs;
    __repmgr_v3handshake_args v3hs;
    size_t hostname_len, rec_len;
    void *buf;
    uint8_t *p;
    uint32_t cntrl_len;
    int ret;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    repmgr_netaddr_t *my_addr = &SITE_FROM_EID(db_rep->self_eid)->net_addr;

    /*
     * The cntrl part has various parameters (varies by version).  The rec
     * part has the host name, followed by whatever optional extra data was
     * passed to us.
     *
     * Version awareness was introduced with protocol version 2 (so version
     * 1 is handled elsewhere).
     */
    switch (conn->version) {
    case 2:
        cntrl_len = __REPMGR_V2HANDSHAKE_SIZE;
        break;
    case 3:
        cntrl_len = __REPMGR_V3HANDSHAKE_SIZE;
        break;
    case 4:
        cntrl_len = __REPMGR_HANDSHAKE_SIZE;
        break;
    default:
        __db_errx(env, DB_STR_A("3678", "unexpected conn version %lu in send_handshake", "%lu"),
                  (unsigned long)conn->version);
        return DB_REP_UNAVAIL;
    }
    hostname_len = strlen(my_addr->host);
    rec_len = hostname_len + 1 + (opt == NULL ? 0 : optlen);

    ret = __os_malloc(env, cntrl_len + rec_len, &buf);
    if (ret != 0)
        return ret;

    cntrl.data = p = buf;
    switch (conn->version) {
    case 2:
        /* Not allowed to use multi-process feature in v2 group. */
        DB_ASSERT(env, !IS_SUBORDINATE(db_rep));
        v2hs.port = my_addr->port;
        v2hs.priority = rep->rep_priority;
        __repmgr_v2handshake_marshal(env, &v2hs, p);
        break;
    case 3:
        v3hs.port = my_addr->port;
        v3hs.priority = rep->rep_priority;
        v3hs.flags = flags;
        __repmgr_v3handshake_marshal(env, &v3hs, p);
        break;
    case 4:
        hs.port = my_addr->port;
        hs.alignment = MEM_ALIGN;
        hs.ack_policy = (uint32_t)rep->rep_perm_policy;
        hs.flags = flags;
        if (rep->rep_priority > 0)
            f_set(&(&hs)->flags, ELECTABLE_SITE);
        __repmgr_handshake_marshal(env, &hs, p);
        break;
    default:
        DB_ASSERT(env, FALSE);
        break;
    }
    cntrl.size = cntrl_len;

    p = rec.data = &p[cntrl_len];
    (void)strcpy((char *)p, my_addr->host);
    p += hostname_len + 1;
    if (opt != NULL) {
        memcpy(p, opt, optlen);
        p += optlen;
    }
    rec.size = (uint32_t)(p - (uint8_t *)rec.data);

    /* Never block on select thread: pass maxblock as 0. */
    ret = __repmgr_send_one(env, conn, REPMGR_HANDSHAKE, &cntrl, &rec, 0);
    free(buf);
    return ret;
}

static int read_version_response(struct __env *env, REPMGR_CONNECTION *conn)
{
    __repmgr_version_confirmation_args conf;
    struct db_dbt vi;
    uint32_t flags;
    int ret;

    DB_REP *db_rep = env->env_rep_handle;

    ret = __repmgr_find_version_info(env, conn, &vi);
    if (ret != 0)
        return ret;
    char *hostname = conn->input.repmgr_msg.rec.data;
    if (vi.size == 0) {
        ret = accept_v1_handshake(env, conn, hostname);
        if (ret != 0)
            return ret;
    } else {
        if ((ret = __repmgr_version_confirmation_unmarshal(env, &conf, vi.data, vi.size, NULL)) !=
            0)
            return DB_REP_UNAVAIL;
        if (conf.version >= DB_REPMGR_MIN_VERSION && conf.version <= DB_REPMGR_VERSION)
            conn->version = conf.version;
        else {
            /*
             * Remote site "confirmed" a version outside of the
             * range we proposed.  It should never do that.
             */
            __db_errx(env, DB_STR_A("3623", "Can't support confirmed version %lu", "%lu"),
                      (unsigned long)conf.version);
            return DB_REP_UNAVAIL;
        }

        ret = accept_handshake(env, conn, hostname);
        if (ret != 0)
            return ret;
        flags = IS_SUBORDINATE(db_rep) ? REPMGR_SUBORDINATE : 0;
        if ((ret = __repmgr_send_handshake(env, conn, NULL, 0, flags)) != 0)
            return ret;
    }
    conn->state = CONN_READY;
    return ret;
}

/*
 * Examine the rec part of a handshake message to see if it has any version
 * information in it.  This is the magic that lets us allows version-aware sites
 * to exchange information, and yet avoids tripping up v1 sites, which don't
 * know how to look for it.
 */
int __repmgr_find_version_info(struct __env *env, REPMGR_CONNECTION *conn, struct db_dbt *vi)
{

    struct db_dbt *dbt = &conn->input.repmgr_msg.rec;
    if (dbt->size == 0) {
        __db_errx(env, DB_STR("3624", "handshake is missing rec part"));
        return DB_REP_UNAVAIL;
    }
    char *hostname = dbt->data;
    hostname[dbt->size - 1] = '\0';
    uint32_t hostname_len = (uint32_t)strlen(hostname);
    if (hostname_len + 1 == dbt->size) {
        /*
         * The rec struct db_dbt held only the host name.  This is a simple legacy
         * V1 handshake; it contains no version information.
         */
        vi->size = 0;
    } else {
        /*
         * There's more data than just the host name.  The remainder is
         * available to be treated as a normal byte buffer (and read in
         * by one of the unmarshal functions).  Note that the remaining
         * length should not include the padding byte that we have
         * already clobbered.
         */
        vi->data = &((uint8_t *)dbt->data)[hostname_len + 1];
        vi->size = (dbt->size - (hostname_len + 1)) - 1;
    }
    return 0;
}

static int accept_handshake(struct __env *env, REPMGR_CONNECTION *conn, char *hostname)
{
    __repmgr_handshake_args hs;
    __repmgr_v2handshake_args hs2;
    __repmgr_v3handshake_args hs3;
    unsigned int port;
    uint32_t ack, flags;
    int electable;

    switch (conn->version) {
    case 2:
        if (__repmgr_v2handshake_unmarshal(env, &hs2, conn->input.repmgr_msg.cntrl.data,
                                           conn->input.repmgr_msg.cntrl.size, NULL) != 0)
            return DB_REP_UNAVAIL;
        port = hs2.port;
        electable = hs2.priority > 0;
        ack = flags = 0;
        break;
    case 3:
        if (__repmgr_v3handshake_unmarshal(env, &hs3, conn->input.repmgr_msg.cntrl.data,
                                           conn->input.repmgr_msg.cntrl.size, NULL) != 0)
            return DB_REP_UNAVAIL;
        port = hs3.port;
        electable = hs3.priority > 0;
        flags = hs3.flags;
        ack = 0;
        break;
    case 4:
        if (__repmgr_handshake_unmarshal(env, &hs, conn->input.repmgr_msg.cntrl.data,
                                         conn->input.repmgr_msg.cntrl.size, NULL) != 0)
            return DB_REP_UNAVAIL;
        port = hs.port;
        electable = f_isset((&hs)->flags, ELECTABLE_SITE);
        flags = hs.flags;
        ack = hs.ack_policy;
        break;
    default:
        __db_errx(env, DB_STR_A("3679", "unexpected conn version %lu in accept_handshake", "%lu"),
                  (unsigned long)conn->version);
        return DB_REP_UNAVAIL;
    }

    return (process_parameters(env, conn, hostname, port, ack, electable, flags));
}

static int accept_v1_handshake(struct __env *env, REPMGR_CONNECTION *conn, char *hostname)
{

    DB_REPMGR_V1_HANDSHAKE *handshake = conn->input.repmgr_msg.cntrl.data;
    if (conn->input.repmgr_msg.cntrl.size != sizeof(*handshake) || handshake->version != 1) {
        __db_errx(env, DB_STR("3625", "malformed V1 handshake"));
        return DB_REP_UNAVAIL;
    }

    conn->version = 1;
    uint32_t prio = ntohl(handshake->priority);
    int electable = prio > 0;
    return (process_parameters(env, conn, hostname, handshake->port, 0, electable, 0));
}

/* Caller must hold mutex. */
static int process_parameters(struct __env *env, REPMGR_CONNECTION *conn, char *host, unsigned int port,
    uint32_t ack, int electable, uint32_t flags)
{
    DB_REP *db_rep;
    REPMGR_RETRY *retry;
    REPMGR_SITE *site;
    __repmgr_connect_reject_args reject;
    uint8_t reject_buf[__REPMGR_CONNECT_REJECT_SIZE];
    int eid, ret;

    db_rep = env->env_rep_handle;

    /* Connection state can be used to discern incoming versus outgoing. */
    if (conn->state == CONN_CONNECTED) {
        /*
         * Since we initiated this as an outgoing connection, we
         * obviously already know the host, port and site.  We just need
         * the other site's electability flag (which we'll grab below,
         * after the big "else" clause).
         */
        DB_ASSERT(env, IS_KNOWN_REMOTE_SITE(conn->eid));
        site = SITE_FROM_EID(conn->eid);
        RPRINT(env, (env, DB_VERB_REPMGR_MISC, "handshake from connection to %s:%lu EID %u",
                     site->net_addr.host, (unsigned long)site->net_addr.port, conn->eid));
    } else {
        DB_ASSERT(env, conn->state == CONN_NEGOTIATE || conn->state == CONN_PARAMETERS);
        /*
         * Incoming connection: until now we haven't known what kind of
         * connection we're dealing with (and in the case of a
         * REP_CONNECTION, what its EID is); so it must be on the
         * "orphans" list.  But now that we've received the parameters
         * we'll be able to figure all that out.
         */
        if (flags_isset(flags, APP_CHANNEL_CONNECTION)) {
            conn->type = APP_CONNECTION;
            return 0;
        } else
            conn->type = REP_CONNECTION;

        /*
         * Now that we've been given the host and port, use them to find
         * the site.
         */
        if ((site = __repmgr_lookup_site(env, host, port)) != NULL &&
            site->membership == SITE_PRESENT) {
            connq_remove(&db_rep->connections, conn);
            conn->ref_count--;

            eid = EID_FROM_SITE(site);
            if (flags_isset(flags, REPMGR_SUBORDINATE)) {
                /*
                 * Accept it, as a supplementary source of
                 * input, but nothing else.
                 */
                connq_insert_tail(&site->sub_conns, conn);
                conn->eid = eid;
            } else {
                DB_EVENT(env, DB_EVENT_REP_CONNECT_ESTD, &eid);
                switch (site->state) {
                case SITE_PAUSING:
                    RPRINT(env, (env, DB_VERB_REPMGR_MISC,
                                 "handshake from paused site %s:%u EID %u", host, port, eid));
                    retry = site->ref.retry;
                    retryq_remove(&db_rep->retries, retry);
                    free(retry);
                    break;
                case SITE_CONNECTED:
                    /*
                     * We got an incoming connection for a
                     * site we were already connected to; at
                     * least we thought we were.
                     */
                    RPRINT(env, (env, DB_VERB_REPMGR_MISC,
                                 "connection from %s:%u EID %u while already connected", host, port,
                                 eid));
                    ret = resolve_collision(env, site, conn);
                    if (ret != 0)
                        return ret;
                    break;
                case SITE_CONNECTING:
                    RPRINT(env, (env, DB_VERB_REPMGR_MISC,
                                 "handshake from connecting site %s:%u EID %u", host, port, eid));
                    /*
                     * Connector thread will give up when it
                     * sees this site's state change, so we
                     * don't have to do anything else here.
                     */
                    break;
                default:
                    DB_ASSERT(env, FALSE);
                }
                conn->eid = eid;
                site->state = SITE_CONNECTED;
                site->ref.conn.in = conn;
                __os_gettime(env, &site->last_rcvd_timestamp, CLOCK_MONOTONIC);
            }
        } else {
            RPRINT(env,
                   (env, DB_VERB_REPMGR_MISC,
                    "rejecting connection from unknown or provisional site %s:%u", host, port));
            reject.version = db_rep->membership_version;
            reject.gen = db_rep->member_version_gen;
            __repmgr_connect_reject_marshal(env, &reject, reject_buf);

            if ((ret = __repmgr_send_own_msg(env, conn, REPMGR_CONNECT_REJECT, reject_buf,
                                             __REPMGR_CONNECT_REJECT_SIZE)) != 0)
                return ret;

            /*
             * Since we haven't set conn->eid, bust_connection will
             * not schedule a retry for this "failure", which is
             * exactly what we want.
             */
            return DB_REP_UNAVAIL;
        }
    }

    if (electable)
        f_set(&site->flags, SITE_ELECTABLE);
    else
        f_clear(&site->flags, SITE_ELECTABLE);
    f_set(&site->flags, SITE_HAS_PRIO);
    site->ack_policy = (int)ack;

    /*
     * If we're moping around wishing we knew who the master was, then
     * getting in touch with another site might finally provide sufficient
     * connectivity to find out.
     */
    if (!IS_SUBORDINATE(db_rep) &&                                         /* us */
        !__repmgr_master_is_known(env) && !flags_isset(flags, REPMGR_SUBORDINATE)) { /* the remote site */
        RPRINT(env, (env, DB_VERB_REPMGR_MISC,
                     "handshake with no known master to wake election thread"));
        db_rep->new_connection = TRUE;
        ret = __repmgr_signal(&db_rep->check_election);
        if (ret != 0)
            return ret;
    }

    return 0;
}

static int resolve_collision(struct __env *env, REPMGR_SITE *site, REPMGR_CONNECTION *conn)
{
    int ret;

    /*
     * No need for site-oriented recovery, since we now have a replacement
     * connection; so skip bust_connection() and call disable_conn()
     * directly.
     *
     * If we already had an incoming connection, this new one always
     * replaces it.  Whether it also/alternatively replaces an outgoing
     * connection depends on whether we're client or server (so as to avoid
     * connection collisions resulting in no remaining connections).  (If
     * it's an older version that doesn't know about our collision
     * resolution protocol, it will behave like a client.)
     */
    if (site->ref.conn.in != NULL) {
        ret = __repmgr_disable_connection(env, site->ref.conn.in);
        site->ref.conn.in = NULL;
        if (ret != 0)
            return ret;
    }
    if (site->ref.conn.out != NULL && conn->version >= CONN_COLLISION_VERSION &&
        __repmgr_is_server(env, site)) {
        ret = __repmgr_disable_connection(env, site->ref.conn.out);
        site->ref.conn.out = NULL;
        if (ret != 0)
            return ret;
    }
    return 0;
}

static int record_permlsn(struct __env *env, REPMGR_CONNECTION *conn)
{
    __repmgr_permlsn_args *ackp, ack;
    SITE_STRING_BUFFER location;
    int ret;

    DB_REP *db_rep = env->env_rep_handle;
    unsigned int do_log_check = 0;

    if (conn->version == 0 || !IS_READY_STATE(conn->state) || !IS_VALID_EID(conn->eid)) {
        __db_errx(env, DB_STR("3682", "unexpected connection info in record_permlsn"));
        return DB_REP_UNAVAIL;
    }
    REPMGR_SITE *site = SITE_FROM_EID(conn->eid);

    /*
     * Extract the LSN.  Save it only if it is an improvement over what the
     * site has already ack'ed.
     */
    if (conn->version == 1) {
        ackp = conn->input.repmgr_msg.cntrl.data;
        if (conn->input.repmgr_msg.cntrl.size != sizeof(ack) ||
            conn->input.repmgr_msg.rec.size != 0) {
            __db_errx(env, DB_STR("3627", "bad ack msg size"));
            return DB_REP_UNAVAIL;
        }
    } else {
        ackp = &ack;
        if ((ret = __repmgr_permlsn_unmarshal(env, ackp, conn->input.repmgr_msg.cntrl.data,
                                              conn->input.repmgr_msg.cntrl.size, NULL)) != 0)
            return DB_REP_UNAVAIL;
    }

    /* Ignore stale acks. */
    uint32_t gen = db_rep->region->rep_gen;
    if (ackp->generation < gen) {
        VPRINT(env,
               (env, DB_VERB_REPMGR_MISC, "ignoring stale ack (%lu<%lu), from %s",
                (unsigned long)ackp->generation, (unsigned long)gen, __repmgr_format_site_loc(site, location)));
        return 0;
    }
    VPRINT(env, (env, DB_VERB_REPMGR_MISC, "got ack [%lu][%lu](%lu) from %s",
                 (unsigned long)ackp->lsn.file, (unsigned long)ackp->lsn.offset, (unsigned long)ackp->generation,
                 __repmgr_format_site_loc(site, location)));

    if (ackp->generation == gen && log_compare(&ackp->lsn, &site->max_ack) == 1) {
        /*
         * If file number for this site changed, check lowest log
         * file needed after recording new permlsn for this site.
         */
        if (ackp->lsn.file > site->max_ack.file)
            do_log_check = 1;
        memcpy(&site->max_ack, &ackp->lsn, sizeof(struct db_lsn));
        if (do_log_check)
            check_min_log_file(env);
        ret = __repmgr_wake_waiters(env, &db_rep->ack_waiters);
        if (ret != 0)
            return ret;
    }
    return 0;
}

/*
 * Maintains lowest log file still needed by the repgroup.  This is stored
 * in shared rep region so that it is accessible to repmgr subordinate
 * processes that may not themselves have connections to other sites
 * (e.g. a separate db_archive process.)
 */
static void check_min_log_file(struct __env *env)
{
    REPMGR_CONNECTION *conn;
    REPMGR_SITE *site;
    int eid;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    uint32_t min_log = 0;

    /*
     * Record the lowest log file number from all connected sites.  If this
     * is a client, ignore the master because the master does not maintain
     * nor send out its repmgr perm LSN in this way.  Consider connections
     * so that we don't allow a site that has been down a long time to
     * indefinitely prevent log archiving.
     */
    FOR_EACH_REMOTE_SITE_INDEX(eid)
    {
        if (eid == rep->rep_master_id)
            continue;
        site = SITE_FROM_EID(eid);
        if (site->state == SITE_CONNECTED &&
            (((conn = site->ref.conn.in) != NULL && conn->state == CONN_READY) ||
             ((conn = site->ref.conn.out) != NULL && conn->state == CONN_READY)) &&
            !lsn_is_zero(site->max_ack) && (min_log == 0 || site->max_ack.file < min_log))
            min_log = site->max_ack.file;
    }
    /*
     * During normal operation min_log should increase over time, but it
     * is possible if a site returns after being disconnected for a while
     * that min_log could decrease.
     */
    if (min_log != 0 && min_log != rep->rep_min_log_file)
        rep->rep_min_log_file = min_log;
}

int __repmgr_write_some(struct __env *env, REPMGR_CONNECTION *conn)
{
    QUEUED_OUTPUT *output;
    REPMGR_FLAT *msg;
    int bytes, ret;

    while (!outq_empty(&conn->outbound_queue)) {
        output = outq_first(&conn->outbound_queue);
        msg = output->msg;
        if ((bytes = sendsocket(conn->fd, &msg->data[output->offset], msg->length - output->offset,
                                0)) == SOCKET_ERROR) {
            switch (ret = net_errno) {
            case WOULDBLOCK:
#if defined(DB_REPMGR_EAGAIN) && DB_REPMGR_EAGAIN != WOULDBLOCK
            case DB_REPMGR_EAGAIN:
#endif
                return 0;
            default:
                __repmgr_fire_conn_err_event(env, conn, ret);
                STAT(env->env_rep_handle->region->mstat.st_connection_drop++);
                return DB_REP_UNAVAIL;
            }
        }

        if ((output->offset += (size_t)bytes) >= msg->length) {
            outq_remove_head(&conn->outbound_queue);
            free(output);
            conn->out_queue_length--;
            if (--msg->ref_count <= 0)
                free(msg);

            /*
             * We've achieved enough movement to free up at least
             * one space in the outgoing queue.  Wake any message
             * threads that may be waiting for space.  Leave
             * CONGESTED state so that when the queue reaches the
             * high-water mark again, the filling thread will be
             * allowed to try waiting again.
             */
            conn->state = CONN_READY;
            ret = __repmgr_signal(&conn->drained);
            if (ret != 0)
                return ret;
        }
    }

    return 0;
}
