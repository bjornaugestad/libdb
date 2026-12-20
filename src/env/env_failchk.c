#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include <inttypes.h>
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include "dbinc/lock.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

static int __env_in_api(struct __env *);
static void __env_clear_state(struct __env *);

/*
 *	struct __env->failchk pre/post processing.
 */
int __env_failchk_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;

    struct __env *env = dbenv->env;

    if (!env_open_called(env))
        return __db_mi_open(env, "DB_ENV->failchk", 0);

    /*
     * struct __env->failchk requires self and is-alive functions.  We
     * have a default self function, but no is-alive function.
     */
    if (!env_alive_on(env)) {
        __db_errx(env, DB_STR("1503", "DB_ENV->failchk requires DB_ENV->is_alive be configured"));
        return EINVAL;
    }

    if (flags != 0)
        return (__db_ferr(env, "DB_ENV->failchk", 0));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    FAILCHK_THREAD(env, ip); /* mark as failchk thread */
    int ret = __env_failchk_int(dbenv);
    /*
     * Clear the failchk marker so env_leave retires the slot normally.
     * env_enter/env_leave preserve THREAD_FAILCHK across the nested
     * enters that the cleanup path (e.g. __dbreg_log_close -> __log_put)
     * performs, so this thread is still marked THREAD_FAILCHK here; undo
     * it explicitly since this is the frame that owns the marker.
     */
    if (ip != NULL && ip->dbth_state == THREAD_FAILCHK)
        ip->dbth_state = THREAD_ACTIVE;
    env_leave(env, ip);
    return ret;
}
/*
 *	Process the subsystem failchk routines
 */
int __env_failchk_int(DB_ENV *dbenv)
{
    int ret;

    struct __env *env = dbenv->env;
    f_set(&dbenv->flags, DB_ENV_FAILCHK);

    /*
     * We check for dead threads in the API first as this would be likely
     * to hang other things we try later, like locks and transactions.
     */
    ret = __env_in_api(env);
    if (ret != 0)
        goto err;

    if (env_locking_on(env) && (ret = __lock_failchk(env)) != 0)
        goto err;

    if (env_txn_on(env) && ((ret = __txn_failchk(env)) != 0 || (ret = __dbreg_failchk(env)) != 0))
        goto err;

    ret = __memp_failchk(env);
    if (ret != 0)
        goto err;

#ifdef HAVE_REPLICATION_THREADS
    if (env_rep_on(env) && (ret = __repmgr_failchk(env)) != 0)
        goto err;
#endif

    /* Mark any dead blocked threads as dead. */
    __env_clear_state(env);

    ret = __mut_failchk(env);

err:
    f_clear(&dbenv->flags, DB_ENV_FAILCHK);
    return ret;
}

/*
 *	Initial amount of memory for thread info blocks.
 */
size_t __env_thread_size(struct __env *env, size_t other_alloc)
{
    DB_ENV *dbenv = env->env_dbenv;
    size_t size = 0;

    uint32_t max = dbenv->thr_max;
    if (dbenv->thr_init != 0) {
        size = dbenv->thr_init * __env_alloc_size(sizeof(DB_THREAD_INFO));
        if (max < dbenv->thr_init)
            max = dbenv->thr_init;
    } else if (max == 0 && env_alive_on(env)) {
        if ((max = dbenv->tx_init) == 0) {
            /*
             * They want thread tracking, but don't say how much.
             * Arbitrarily assume 1/10 of the remaining memory
             * or at least 100.  We just use this to size
             * the hash table.
             */
            if (dbenv->memory_max != 0)
                max = (uint32_t)(((dbenv->memory_max - other_alloc) / 10) / sizeof(DB_THREAD_INFO));
            if (max < 100)
                max = 100;
        }
    }
    /*
     * Set the number of buckets to be 1/8th the number of
     * thread control blocks.  This is rather arbitrary.
     */
    dbenv->thr_max = max;
    if (max != 0)
        size += __env_alloc_size(sizeof(DB_HASHTAB) * __db_tablesize(max / 8));
    return size;
}

/*
 *	Return the amount of extra memory to hold thread information.
 */
size_t __env_thread_max(struct __env *env)
{
    size_t size;

    DB_ENV *dbenv = env->env_dbenv;

    /*
     * Allocate space for thread info blocks.  Max is only advisory,
     * so we allocate 25% more.
     */
    if (dbenv->thr_max > dbenv->thr_init) {
        size = dbenv->thr_max - dbenv->thr_init;
        size += size / 4;
    } else {
        dbenv->thr_max = dbenv->thr_init;
        size = dbenv->thr_init / 4;
    }

    size = size * __env_alloc_size(sizeof(DB_THREAD_INFO));
    return size;
}

/*
 *	Initialize the thread control block table.
 */
int __env_thread_init(struct __env *env, int during_creation)
{
    DB_HASHTAB *htab;
    THREAD_INFO *thread;
    int ret;

    DB_ENV *dbenv = env->env_dbenv;
    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;

    if (renv->thread_off == INVALID_ROFF) {
        if (dbenv->thr_max == 0) {
            env->env_thr_hashtab = NULL;
            if (env_alive_on(env)) {
                __db_errx(env, DB_STR("1504",
                                      "is_alive method specified but no thread region allocated"));
                return EINVAL;
            }
            return 0;
        }

        if (!during_creation) {
            __db_errx(
                env,
                DB_STR("1505",
                       "thread table must be allocated when the database environment is created"));
            return EINVAL;
        }

        ret = __env_alloc(infop, sizeof(THREAD_INFO), &thread);
        if (ret != 0) {
            __db_err(env, ret, DB_STR("1506", "unable to allocate a thread status block"));
            return ret;
        }
        memset(thread, 0, sizeof(*thread));
        renv->thread_off = R_OFFSET(infop, thread);
        thread->thr_nbucket = __db_tablesize(dbenv->thr_max / 8);
        ret = __env_alloc(infop, thread->thr_nbucket * sizeof(DB_HASHTAB), &htab);
        if (ret != 0)
            return ret;
        thread->thr_hashoff = R_OFFSET(infop, htab);
        __db_hashinit(htab, thread->thr_nbucket);
        thread->thr_max = dbenv->thr_max;
        thread->thr_init = dbenv->thr_init;
    } else {
        thread = R_ADDR(infop, renv->thread_off);
        htab = R_ADDR(infop, thread->thr_hashoff);
    }

    env->env_thr_hashtab = htab;
    env->env_thr_nbucket = thread->thr_nbucket;
    dbenv->thr_max = thread->thr_max;
    dbenv->thr_init = thread->thr_init;
    return 0;
}

/*
 *	Destroy the thread control block table.
 */
void __env_thread_destroy(struct __env *env)
{
    DB_HASHTAB *htab;
    DB_THREAD_INFO *ip, *np;
    uint32_t i;

    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    if (renv->thread_off == INVALID_ROFF)
        return;

    THREAD_INFO *thread = R_ADDR(infop, renv->thread_off);
    if ((htab = env->env_thr_hashtab) != NULL) {
        for (i = 0; i < env->env_thr_nbucket; i++) {
            ip = SH_TAILQ_FIRST(&htab[i], __db_thread_info);
            for (; ip != NULL; ip = np) {
                np = SH_TAILQ_NEXT(ip, dbth_links, __db_thread_info);
                __env_alloc_free(infop, ip);
            }
        }
        __env_alloc_free(infop, htab);
    }

    __env_alloc_free(infop, thread);
    return;
}

/*
 *	Look for threads which died in the api and complain.
 *	If no threads died but there are blocked threads unpin
 *	any buffers they may have locked.
 */
static int __env_in_api(struct __env *env)
{
    DB_HASHTAB *htab;
    DB_THREAD_INFO *ip;
    uint32_t i;
    int unpin, ret;

    if ((htab = env->env_thr_hashtab) == NULL)
        return EINVAL;

    DB_ENV *dbenv = env->env_dbenv;
    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    THREAD_INFO *thread = R_ADDR(infop, renv->thread_off);
    unpin = 0;

    for (i = 0; i < env->env_thr_nbucket; i++)
        SH_TAILQ_FOREACH(ip, &htab[i], dbth_links, __db_thread_info)
        {
            if (ip->dbth_state == THREAD_SLOT_NOT_IN_USE ||
                (ip->dbth_state == THREAD_OUT && thread->thr_count < thread->thr_max))
                continue;
            if (dbenv->is_alive(dbenv, ip->dbth_pid, ip->dbth_tid, 0))
                continue;
            if (ip->dbth_state == THREAD_BLOCKED) {
                ip->dbth_state = THREAD_BLOCKED_DEAD;
                unpin = 1;
                continue;
            }
            if (ip->dbth_state == THREAD_OUT) {
                ip->dbth_state = THREAD_SLOT_NOT_IN_USE;
                continue;
            }
            return (__db_failed(env, DB_STR("1507", "Thread died in Berkeley struct db library"),
                                ip->dbth_pid, ip->dbth_tid));
        }

    if (unpin == 0)
        return 0;

    for (i = 0; i < env->env_thr_nbucket; i++)
        SH_TAILQ_FOREACH(ip, &htab[i], dbth_links, __db_thread_info)
    if (ip->dbth_state == THREAD_BLOCKED_DEAD && (ret = __memp_unpin_buffers(env, ip)) != 0)
        return ret;

    return 0;
}

/*
 *	Look for threads which died while blockedi and clear them..
 */
static void __env_clear_state(struct __env *env)
{
    DB_THREAD_INFO *ip;
    uint32_t i;

    DB_HASHTAB *htab = env->env_thr_hashtab;
    for (i = 0; i < env->env_thr_nbucket; i++)
        SH_TAILQ_FOREACH(ip, &htab[i], dbth_links, __db_thread_info)
    if (ip->dbth_state == THREAD_BLOCKED_DEAD)
        ip->dbth_state = THREAD_SLOT_NOT_IN_USE;
}

struct __db_threadid {
    pid_t pid;
    db_threadid_t tid;
};

/*
 * Enter the environment and register the current thread when tracking is
 * enabled. The caller must handle the error before continuing.
 */
int env_enter(struct __env *env, DB_THREAD_INFO **ipp)
{
    *ipp = NULL;

    if (PANIC_ISSET(env))
        return __env_panic_msg(env);
    if (env->env_thr_hashtab == NULL)
        return 0;

    return __env_set_state(env, ipp, THREAD_ACTIVE);
}

void env_leave(struct __env *env, DB_THREAD_INFO *ip)
{
    (void)env; /* DB_ASSERT may be disabled. */

    if (ip == NULL)
        return;

    DB_ASSERT(env, ip->dbth_state == THREAD_ACTIVE ||
        ip->dbth_state == THREAD_FAILCHK);
    if (ip->dbth_state != THREAD_FAILCHK)
        ip->dbth_state = THREAD_OUT;
}

int __env_set_state(struct __env *env, DB_THREAD_INFO **ipp, DB_THREAD_STATE state)
{
    struct __db_threadid id;
    DB_THREAD_INFO *ip;
    REGENV *renv;
    REGINFO *infop;
    THREAD_INFO *thread;

    DB_ENV *dbenv = env->env_dbenv;
    DB_HASHTAB *htab = env->env_thr_hashtab;

    if (f_isset(dbenv->flags, DB_ENV_NOLOCKING)) {
        *ipp = NULL;
        return 0;
    }
    dbenv->thread_id(dbenv, &id.pid, &id.tid);

    /*
     * Hashing of thread ids.  This is simple but could be replaced with
     * something more expensive if needed.
     */
    /*
     * A thread ID may be a pointer, so explicitly cast to a pointer of
     * the appropriate size before doing the bitwise XOR.
     */
    uint32_t indx = (uint32_t)((uintptr_t)id.pid ^ (uintptr_t)id.tid);
    indx %= env->env_thr_nbucket;
    SH_TAILQ_FOREACH(ip, &htab[indx], dbth_links, __db_thread_info)
    {
        if (id.pid == ip->dbth_pid && id.tid == ip->dbth_tid)
            break;
    }

    /*
     * If ipp is not null,  return the thread control block if found.
     * Check to ensure the thread of control has been registered.
     */
    if (state == THREAD_VERIFY) {
        DB_ASSERT(env, ip != NULL && ip->dbth_state != THREAD_OUT);
        if (ipp != NULL) {
            if (ip == NULL) /* The control block wasn't found */
                return EINVAL;
            *ipp = ip;
        }
        return 0;
    }

    *ipp = NULL;
    int ret = 0;
    if (ip == NULL) {
        infop = env->env_reginfo;
        renv = infop->primary;
        thread = R_ADDR(infop, renv->thread_off);
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;

        /*
         * If we are passed the specified max, try to reclaim one from
         * our queue.  If failcheck has marked the slot not in use, we
         * can take it, otherwise we must call is_alive before freeing
         * it.
         */
        if (thread->thr_count >= thread->thr_max) {
            SH_TAILQ_FOREACH(ip, &htab[indx], dbth_links, __db_thread_info)
            if (ip->dbth_state == THREAD_SLOT_NOT_IN_USE ||
                (ip->dbth_state == THREAD_OUT && env_alive_on(env) &&
                 !dbenv->is_alive(dbenv, ip->dbth_pid, ip->dbth_tid, 0)))
                break;

            if (ip != NULL) {
                DB_ASSERT(env, ip->dbth_pincount == 0);
                goto init;
            }
        }

        thread->thr_count++;
        ret = __env_alloc(infop, sizeof(DB_THREAD_INFO), &ip);
        if (ret == 0) {
            memset(ip, 0, sizeof(*ip));
            /*
             * This assumes we can link atomically since we do
             * no locking here.  We never use the backpointer
             * so we only need to be able to write an offset
             * atomically.
             */
            SH_TAILQ_INSERT_HEAD(&htab[indx], ip, dbth_links, __db_thread_info);
            ip->dbth_pincount = 0;
            ip->dbth_pinmax = PINMAX;
            ip->dbth_pinlist = R_OFFSET(infop, ip->dbth_pinarray);

init:
            ip->dbth_pid = id.pid;
            ip->dbth_tid = id.tid;
            ip->dbth_state = state;
            SH_TAILQ_INIT(&ip->dbth_xatxn);
        }
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
            return DB_RUNRECOVERY;
    } else if (state == THREAD_ACTIVE && ip->dbth_state == THREAD_FAILCHK)
        /*
         * A nested env_enter by the failchk thread (e.g. the failchk
         * cleanup path logging through __log_put) must not downgrade
         * the THREAD_FAILCHK marker to THREAD_ACTIVE: the mutex-destroy
         * code relies on it to recover a dead process's mutex in place
         * instead of returning a hard EBUSY.  No-op for normal threads,
         * whose state is never THREAD_FAILCHK.
         */
        ; /* preserve THREAD_FAILCHK */
    else
        ip->dbth_state = state;
    *ipp = ip;

    DB_ASSERT(env, ret == 0);
    if (ret != 0)
        __db_errx(env, DB_STR("1508", "Unable to allocate thread control block"));
    return ret;
}

/*
 *	Convert a thread id to a string.
 */
char *__env_thread_id_string(DB_ENV *dbenv __attribute__((unused)), pid_t pid, db_threadid_t tid,
    char *buf)
{
    snprintf(buf, DB_THREADID_STRLEN, "%" PRIu64 "/%" PRIu64,
        (uint64_t)pid, (uint64_t)(uintptr_t)tid);

    return buf;
}
