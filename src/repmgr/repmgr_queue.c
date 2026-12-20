#include <stddef.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2006, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

static REPMGR_MESSAGE *inputq_first(const struct __repmgr_q_header *head)
{
    return head->stqh_first;
}

static int inputq_empty(const struct __repmgr_q_header *head)
{
    return head->stqh_first == NULL;
}

static REPMGR_MESSAGE *inputq_next(const REPMGR_MESSAGE *msg)
{
    return msg->entries.stqe_next;
}

static void inputq_insert_tail(struct __repmgr_q_header *head,
    REPMGR_MESSAGE *msg)
{
    msg->entries.stqe_next = NULL;
    *head->stqh_last = msg;
    head->stqh_last = &msg->entries.stqe_next;
}

/* Queue access must be exclusive and msg must belong to this queue. */
static void inputq_remove(struct __repmgr_q_header *head, REPMGR_MESSAGE *msg)
{
    REPMGR_MESSAGE **link = &head->stqh_first;

    while (*link != msg)
        link = &(*link)->entries.stqe_next;
    *link = msg->entries.stqe_next;
    if (*link == NULL)
        head->stqh_last = link;
}

/*
 * Deallocates memory used by all messages on the queue.
 */
int __repmgr_queue_destroy(struct __env *env)
{
    REPMGR_MESSAGE *m;
    REPMGR_CONNECTION *conn;
    int ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;

    ret = 0;
    while (!inputq_empty(&db_rep->input_queue.header)) {
        m = inputq_first(&db_rep->input_queue.header);
        inputq_remove(&db_rep->input_queue.header, m);
        if (m->msg_hdr.type == REPMGR_APP_MESSAGE) {
            if ((conn = m->v.appmsg.conn) != NULL &&
                (t_ret = __repmgr_decr_conn_ref(env, conn)) != 0 && ret == 0)
                ret = t_ret;
        }
        free(m);
    }
    return ret;
}

/*
 * Gets an "available" item of work (i.e., a message) from the input queue.  If
 * there are plenty of message threads currently available, then we simply
 * return the first thing on the queue, regardless of what type of message it
 * is.  But otherwise skip over any message type that may possibly turn out to
 * be "long-running", so that we avoid starving out the important rep message
 * processing.
 */
static REPMGR_MESSAGE *available_work(struct __env *env)
{
    REPMGR_MESSAGE *m;

    DB_REP *db_rep = env->env_rep_handle;
    if (inputq_empty(&db_rep->input_queue.header))
        return NULL;
    /*
     * The "non_rep_th" field is the dynamically varying count of threads
     * currently processing non-replication messages (a.k.a. possibly
     * long-running messages, a.k.a. "deferrable").  We always ensure that
     * db_rep->nthreads > reserved.
     */
    if (db_rep->nthreads > db_rep->non_rep_th + RESERVED_MSG_TH(env))
        return (inputq_first(&db_rep->input_queue.header));
    for (m = inputq_first(&db_rep->input_queue.header); m != NULL;
         m = inputq_next(m)) {
        if (!IS_DEFERRABLE(m->msg_hdr.type))
            return m;
    }
    return NULL;
}

/*
 * Get the first input message from the queue and return it to the caller.  The
 * caller hereby takes responsibility for the entire message buffer, and should
 * free it when done.
 *
 * Caller must hold mutex.
 */
int __repmgr_queue_get(struct __env *env, REPMGR_MESSAGE **msgp, REPMGR_RUNNABLE *th)
{
    REPMGR_MESSAGE *m;

    int ret = 0;
    DB_REP *db_rep = env->env_rep_handle;

    while ((m = available_work(env)) == NULL && db_rep->repmgr_status == running &&
           !th->quit_requested) {
        ret = pthread_cond_wait(&db_rep->msg_avail, db_rep->mutex);
        if (ret != 0)
            goto err;
    }
    if (db_rep->repmgr_status == stopped || th->quit_requested)
        ret = DB_REP_UNAVAIL;
    else {
        inputq_remove(&db_rep->input_queue.header, m);
        db_rep->input_queue.size--;
        *msgp = m;
    }

err:
    return ret;
}

/*
 * !!!
 * Caller must hold repmgr->mutex.
 */
int __repmgr_queue_put(struct __env *env, REPMGR_MESSAGE *msg)
{

    DB_REP *db_rep = env->env_rep_handle;

    inputq_insert_tail(&db_rep->input_queue.header, msg);
    db_rep->input_queue.size++;

    return (__repmgr_signal(&db_rep->msg_avail));
}

/*
 * !!!
 * Caller must hold repmgr->mutex.
 */
int __repmgr_queue_size(struct __env *env)
{
    return env->env_rep_handle->input_queue.size;
}
