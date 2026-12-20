#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include "dbinc/lock.h"

static int pthread_mutex_lock_internal(DB_MUTEX *mutexp)
{
#ifndef HAVE_MUTEX_HYBRID
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        return pthread_rwlock_wrlock(&mutexp->u.rwlock);
#endif
    return pthread_mutex_lock(&mutexp->u.m.mutex);
}

static int pthread_mutex_trylock_internal(DB_MUTEX *mutexp)
{
#ifndef HAVE_MUTEX_HYBRID
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        return pthread_rwlock_trywrlock(&mutexp->u.rwlock);
#endif
    return pthread_mutex_trylock(&mutexp->u.m.mutex);
}


/*
 *	Initialize a pthread mutex: either a native one or
 *	just the mutex for block/wakeup of a hybrid test-and-set mutex
 */
int __db_pthread_mutex_init(struct __env *env, db_mutex_t mutex, uint32_t flags)
{

    DB_MUTEX *mutexp = mutex_get(env, mutex);
    int ret = 0;

#ifndef HAVE_MUTEX_HYBRID
    /* Can't have self-blocking shared latches.  */
    DB_ASSERT(env, !flags_isset(flags, DB_MUTEX_SELF_BLOCK) || !flags_isset(flags, DB_MUTEX_SHARED));
#endif

    {
#ifndef HAVE_MUTEX_THREAD_ONLY
        pthread_condattr_t condattr;
        pthread_mutexattr_t mutexattr;
#endif
        pthread_condattr_t *condattrp = NULL;
        pthread_mutexattr_t *mutexattrp = NULL;

#ifndef HAVE_MUTEX_HYBRID
        if (flags_isset(flags, DB_MUTEX_SHARED)) {
            pthread_rwlockattr_t rwlockattr, *rwlockattrp = NULL;
#ifndef HAVE_MUTEX_THREAD_ONLY
            if (!flags_isset(flags, DB_MUTEX_PROCESS_ONLY)) {
                ret = pthread_rwlockattr_init(&rwlockattr;
                if (ret != 0)
                    goto err;
                ret = pthread_rwlockattr_setpshared(&rwlockattr, PTHREAD_PROCESS_SHARED;
                rwlockattrp = &rwlockattr;
            }
#endif

            if (ret == 0)
                ret = pthread_rwlock_init(&mutexp->u.rwlock, rwlockattrp;
            if (rwlockattrp != NULL)
                (void)pthread_rwlockattr_destroy(rwlockattrp);

            mutex_set_flags(mutexp, DB_MUTEX_SHARED);
            /* For rwlocks, we're done - cannot use the mutex or cond */
            goto err;
        }
#endif
#ifndef HAVE_MUTEX_THREAD_ONLY
        if (!flags_isset(flags, DB_MUTEX_PROCESS_ONLY)) {
            ret = pthread_mutexattr_init(&mutexattr);
            if (ret != 0)
                goto err;
            ret = pthread_mutexattr_setpshared(&mutexattr, PTHREAD_PROCESS_SHARED);
            mutexattrp = &mutexattr;
        }
#endif

        if (ret == 0)
            ret = pthread_mutex_init(&mutexp->u.m.mutex, mutexattrp);

        if (mutexattrp != NULL)
            (void)pthread_mutexattr_destroy(mutexattrp);
        if (ret != 0)
            goto err;
        if (flags_isset(flags, DB_MUTEX_SELF_BLOCK)) {
#ifndef HAVE_MUTEX_THREAD_ONLY
            if (!flags_isset(flags, DB_MUTEX_PROCESS_ONLY)) {
                ret = pthread_condattr_init(&condattr);
                if (ret != 0)
                    goto err;

                condattrp = &condattr;
                ret = pthread_condattr_setpshared(&condattr, PTHREAD_PROCESS_SHARED);
            }
#endif

            if (ret == 0)
                ret = pthread_cond_init(&mutexp->u.m.cond, condattrp);

            mutex_set_flags(mutexp, DB_MUTEX_SELF_BLOCK);
            if (condattrp != NULL)
                (void)pthread_condattr_destroy(condattrp);
        }
    }

err:
    if (ret != 0) {
        __db_err(env, ret, DB_STR("2021", "unable to initialize mutex"));
    }
    return ret;
}

/*
 *	Prepare to use a pthread-based DB_MUTEX.
 *
 *	This exclusively locks a DB_MUTEX's pthread_mutex_t or pthread_rwlock_t,
 *	before locking, unlocking, or waiting for the struct db mutex to be become
 *	available in the requested mode (exclusive == 1, shared == 0).
 *
 *	Test for failchk concerns here too, to avoid hanging on a dead pid/tid.
 */
inline static int __db_pthread_mutex_prep(struct __env *env, db_mutex_t mutex __attribute__((unused)), DB_MUTEX *mutexp,
    int exclusive __attribute__((unused)))
{
    DB_THREAD_INFO *ip;
    int ret;

    DB_ENV *dbenv = env->env_dbenv;
    if (f_isset(dbenv->flags, DB_ENV_FAILCHK)) {
        for (;;) {
            ret = pthread_mutex_trylock_internal(mutexp);
            if (ret != EBUSY)
                break;
            if (dbenv->is_alive(dbenv, mutexp->pid, mutexp->tid, 0) == 0) {
                ret = __env_set_state(env, &ip, THREAD_VERIFY);
                if (ret != 0 || ip->dbth_state == THREAD_FAILCHK) {
                    ret = DB_RUNRECOVERY;
                } else {
                    /*
                     * Some thread other than the true
                     * FAILCHK thread in this process is
                     * asking for the mutex held by the
                     * dead process/thread.  We will block
                     * here until someone else does the
                     * cleanup.  Same behavior as if we
                     * hadn't gone down the 'if
                     * DB_ENV_FAILCHK' path to start with.
                     */
                    ret = pthread_mutex_lock_internal(mutexp);
                    break;
                }
            }
        }
    } else
        ret = pthread_mutex_lock_internal(mutexp);

    return ret;
}

/*
 *	Perform a pthread condition wait for a DB_MUTEX.
 *
 *	This will be a timed wait when a timespec has been specified. EINTR and
 *	spurious ETIME* values are mapped to 0, and hence success.  The
 *	mutexp->u.m.mutex must be locked upon entry. When returning a success
 *	or timeout status it will have been locked again.
 *
 *	Returns:
 *		0 if it is safe to retry to get the mutex
 *		DB_TIMEOUT if the timeout exceeded
 *		<other> a fatal error. The mutexp->u.m.mutex has been unlocked.
 */
inline static int __db_pthread_mutex_condwait(struct __env *env __attribute__((unused)), db_mutex_t mutex __attribute__((unused)), DB_MUTEX *mutexp,
    struct timespec *timespec)
{
    int ret;

#ifdef MUTEX_DIAG
    printf("condwait %ld %x wait busy %x count %d\n", mutex, pthread_self(),
           mutex_busy_field(mutexp), atomic_load_explicit(&mutexp->wait, memory_order_relaxed));
#endif

    if (timespec != NULL) {
        ret = pthread_cond_timedwait(&mutexp->u.m.cond,
            &mutexp->u.m.mutex, (struct timespec *)timespec);
        if (ret == ETIMEDOUT) {
            ret = DB_TIMEOUT;
            goto ret;
        }
    } else
        ret = pthread_cond_wait(&mutexp->u.m.cond, &mutexp->u.m.mutex);
#ifdef MUTEX_DIAG
    printf("condwait %ld %x wait returns %d busy %x\n", mutex, pthread_self(), ret,
           mutex_busy_field(mutexp));
#endif
    /*
     * !!!
     * Solaris bug workaround: pthread_cond_wait() sometimes returns ETIME
     * -- out  of sheer paranoia, check both ETIME and ETIMEDOUT.  We
     * believe this happens when the application uses SIGALRM for some
     * purpose, e.g., the C library sleep call, and Solaris delivers the
     * signal to the wrong  LWP.
     */
    if (ret != 0) {
        if (ret == ETIMEDOUT ||
#ifdef ETIME
            ret == ETIME ||
#endif
            ret == EINTR)
            ret = 0;
        else
            /* Failure, caller shouldn't condwait again. */
            (void)pthread_mutex_unlock(&mutexp->u.m.mutex);
    }

ret:

    return ret;
}

#ifndef HAVE_MUTEX_HYBRID
/*
 *	Lock on a mutex, blocking if necessary.
 *	Timeouts are supported only for self-blocking mutexes.
 *
 *	Self-blocking shared latches are not supported.
 */
int __db_pthread_mutex_lock(env, mutex, timeout)
struct __env *env;
db_mutex_t mutex;
db_timeout_t timeout;
{
    DB_ENV *dbenv;
    DB_MUTEX *mutexp;
    struct timespec timespec;
    int ret, t_ret;

    dbenv = env->dbenv;

    if (!env_mutex_on(env) || f_isset(dbenv->flags, DB_ENV_NOLOCKING))
        return 0;

    t_ret = 0;
    mutexp = mutex_get(env, mutex);

    CHECK_MTX_THREAD(env, mutexp);

#if defined(HAVE_STATISTICS)
    /*
     * We want to know which mutexes are contentious, but don't want to
     * do an interlocked test here -- that's slower when the underlying
     * system has adaptive mutexes and can perform optimizations like
     * spinning only if the thread holding the mutex is actually running
     * on a CPU.  Make a guess, using a normal load instruction.
     */
    if (mutex_isset_flags(mutexp, DB_MUTEX_LOCKED))
        STAT_INC(env, mutex, set_wait, mutexp->mutex_set_wait, mutex);
    else
        STAT_INC(env, mutex, set_nowait, mutexp->mutex_set_nowait, mutex);
#endif

    /* Single-thread the next block, except during the possible condwait. */
    if ((ret = __db_pthread_mutex_prep(env, mutex, mutexp, TRUE)) != 0)
        goto err;

    if (mutex_isset_flags(mutexp, DB_MUTEX_SELF_BLOCK)) {
        if (timeout != 0)
            timespecclear(&timespec);
        while (mutex_is_busy(mutexp)) {
            /* Set expiration timer upon first need. */
            if (timeout != 0 && !timespecisset(&timespec)) {
                timespecclear(&timespec);
                __clock_set_expires(env, &timespec, timeout);
            }
            t_ret =
                __db_pthread_mutex_condwait(env, mutex, mutexp, timeout == 0 ? NULL : &timespec);
            if (t_ret != 0) {
                if (t_ret == DB_TIMEOUT)
                    goto out;
                ret = t_ret;
                goto err;
            }
        }

        mutex_set_flags(mutexp, DB_MUTEX_LOCKED);
        dbenv->thread_id(dbenv, &mutexp->pid, &mutexp->tid);
out:
        /* #2471: HP-UX can sporadically return EFAULT. See above */
        ret = pthread_mutex_unlock(&mutexp->u.m.mutex);
        if (ret != 0)
            goto err;
    } else {
#ifndef NDEBUG
        if (mutex_isset_flags(mutexp, DB_MUTEX_LOCKED)) {
            char buf[DB_THREADID_STRLEN];
            (void)dbenv->thread_id_string(dbenv, mutexp->pid, mutexp->tid, buf);
            __db_errx(
                env,
                DB_STR_A("2022", "pthread lock failed: lock currently in use: pid/tid: %s", "%s"),
                buf);
            ret = EINVAL;
            goto err;
        }
#endif
        mutex_set_flags(mutexp, DB_MUTEX_LOCKED);
        dbenv->thread_id(dbenv, &mutexp->pid, &mutexp->tid);
    }

#ifndef NDEBUG
    /*
     * We want to switch threads as often as possible.  Yield every time
     * we get a mutex to ensure contention.
     */
    if (f_isset(dbenv->flags, DB_ENV_YIELDCPU))
        __os_yield(env, 0, 0);
#endif
    return t_ret;

err:
    __db_err(env, ret, DB_STR("2023", "pthread lock failed"));
    return (__env_panic(env, ret));
}
#endif

#if defined(HAVE_SHARED_LATCHES) && !defined(HAVE_MUTEX_HYBRID)
/*
 *	Take a shared lock on a mutex, blocking if necessary.
 */
int __db_pthread_mutex_readlock(env, mutex)
struct __env *env;
db_mutex_t mutex;
{
    DB_ENV *dbenv;
    DB_MUTEX *mutexp;
    int ret;

    dbenv = env->dbenv;

    if (!env_mutex_on(env) || f_isset(dbenv->flags, DB_ENV_NOLOCKING))
        return 0;

    mutexp = mutex_get(env, mutex);
    DB_ASSERT(env, mutex_isset_flags(mutexp, DB_MUTEX_SHARED));

    CHECK_MTX_THREAD(env, mutexp);

#if defined(HAVE_STATISTICS)
    /*
     * We want to know which mutexes are contentious, but don't want to
     * do an interlocked test here -- that's slower when the underlying
     * system has adaptive mutexes and can perform optimizations like
     * spinning only if the thread holding the mutex is actually running
     * on a CPU.  Make a guess, using a normal load instruction.
     */
    if (mutex_isset_flags(mutexp, DB_MUTEX_LOCKED))
        STAT_INC(env, mutex, set_rd_wait, mutexp->mutex_set_rd_wait, mutex);
    else
        STAT_INC(env, mutex, set_rd_nowait, mutexp->mutex_set_rd_nowait, mutex);
#endif

    ret = pthread_rwlock_rdlock(&mutexp->u.rwlock;
    DB_ASSERT(env, !mutex_isset_flags(mutexp, DB_MUTEX_LOCKED));
    if (ret != 0)
        goto err;

#ifndef NDEBUG
    /*
     * We want to switch threads as often as possible.  Yield every time
     * we get a mutex to ensure contention.
     */
    if (f_isset(dbenv->flags, DB_ENV_YIELDCPU))
        __os_yield(env, 0, 0);
#endif
    return 0;

err:
    __db_err(env, ret, DB_STR("2024", "pthread readlock failed"));
    return (__env_panic(env, ret));
}
#endif

#ifdef HAVE_MUTEX_HYBRID
/*
 *	Suspend this thread until the mutex is free enough to give the caller a
 *	good chance of getting the mutex in the requested exclusivity mode.
 *
 *	The major difference between this and the old __db_pthread_mutex_lock()
 *	is the additional 'exclusive' parameter.
 */
int __db_hybrid_mutex_suspend(struct __env *env, db_mutex_t mutex, struct timespec *timespec, int exclusive)
{
    int ret, t_ret;

    t_ret = 0;
    DB_MUTEX *mutexp = mutex_get(env, mutex);

    if (!exclusive)
        DB_ASSERT(env, mutex_isset_flags(mutexp, DB_MUTEX_SHARED));
    DB_ASSERT(env, mutex_isset_flags(mutexp, DB_MUTEX_SELF_BLOCK));

    ret = __db_pthread_mutex_prep(env, mutex, mutexp, exclusive);
    if (ret != 0)
        goto err;

    /*
     * Since this is only for hybrid mutexes the pthread mutex
     * is only used to wait after spinning on the TAS mutex.
     * Set the wait flag before checking to see if the mutex
     * is still locked.  The holder will clear DB_MUTEX_LOCKED
     * before checking the wait counter.
     */
    atomic_fetch_add_explicit(&mutexp->wait, 1, memory_order_relaxed);
    atomic_thread_fence(memory_order_seq_cst);
    while (exclusive ? mutex_is_busy(mutexp)
                     : atomic_read(&mutexp->sharecount) == MUTEX_SHARE_ISEXCLUSIVE) {
        t_ret = __db_pthread_mutex_condwait(env, mutex, mutexp, timespec);
        if (t_ret != 0) {
            if (t_ret == DB_TIMEOUT)
                break;
            ret = t_ret;
            goto err;
        }
        atomic_thread_fence(memory_order_seq_cst);
    }

    atomic_fetch_sub_explicit(&mutexp->wait, 1, memory_order_relaxed);

    /* #2471: HP-UX can sporadically return EFAULT. See above */
    ret = pthread_mutex_unlock(&mutexp->u.m.mutex);
    if (ret != 0)
        goto err;


#ifndef NDEBUG
    /*
     * We want to switch threads as often as possible.  Yield every time
     * we get a mutex to ensure contention.
     */
    if (f_isset((env->env_dbenv)->flags, DB_ENV_YIELDCPU))
        __os_yield(env, 0, 0);
#endif
    return t_ret;

err:
    __db_err(env, ret, "pthread suspend failed");
    return (__env_panic(env, ret));
}
#endif

/*
 *	Release a mutex, or, if hybrid, wake a thread up from a suspend.
 */
int __db_pthread_mutex_unlock(struct __env *env, db_mutex_t mutex)
{
    DB_ENV *dbenv;
    DB_MUTEX *mutexp;
    int ret;
#if defined(MUTEX_DIAG) && defined(HAVE_MUTEX_HYBRID)
    int waiters;
#endif

    dbenv = env->env_dbenv;

    if (!env_mutex_on(env) || f_isset(dbenv->flags, DB_ENV_NOLOCKING))
        return 0;

    mutexp = mutex_get(env, mutex);
#if defined(MUTEX_DIAG) && defined(HAVE_MUTEX_HYBRID)
    waiters = atomic_load_explicit(&mutexp->wait, memory_order_relaxed);
#endif

#if !defined(HAVE_MUTEX_HYBRID) && !defined(NDEBUG)
    if (!mutex_isset_flags(mutexp, DB_MUTEX_LOCKED | DB_MUTEX_SHARED)) {
        __db_errx(env, DB_STR("2025", "pthread unlock failed: lock already unlocked"));
        return (__env_panic(env, EACCES));
    }
#endif
    if (mutex_isset_flags(mutexp, DB_MUTEX_SELF_BLOCK)) {
        ret = __db_pthread_mutex_prep(env, mutex, mutexp, TRUE);
        if (ret != 0)
            goto err;

#ifdef HAVE_MUTEX_HYBRID
        STAT_INC(env, mutex, hybrid_wakeup, mutexp->hybrid_wakeup, mutex);
#else
        mutex_clear_flags(mutexp, DB_MUTEX_LOCKED); /* nop if DB_MUTEX_SHARED */
#endif

        if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
            ret = pthread_cond_broadcast(&mutexp->u.m.cond);
        else
            ret = pthread_cond_signal(&mutexp->u.m.cond);
        if (ret != 0)
            goto err;
    } else {
#ifndef HAVE_MUTEX_HYBRID
        mutex_clear_flags(mutexp, DB_MUTEX_LOCKED);
#endif
    }

    /* See comment above; workaround for [#2471]. */
#if defined(HAVE_SHARED_LATCHES) && !defined(HAVE_MUTEX_HYBRID)
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        ret = pthread_rwlock_unlock(&mutexp->u.rwlock);
    else
#endif
        ret = pthread_mutex_unlock(&mutexp->u.m.mutex);

err:
    if (ret != 0) {
        __db_err(env, ret, "pthread unlock failed");
        return (__env_panic(env, ret));
    }
#if defined(MUTEX_DIAG) && defined(HAVE_MUTEX_HYBRID)
    if (!mutex_is_busy(mutexp) && atomic_load_explicit(&mutexp->wait, memory_order_relaxed) != 0)
        printf("unlock %ld %x busy %x waiters %d/%d\n", mutex, pthread_self(), ret,
               mutex_busy_field(mutexp), waiters, atomic_load_explicit(&mutexp->wait, memory_order_relaxed));
#endif
    return ret;
}

/*
 *	Destroy a mutex.
 *	If it is a native shared latch (not hybrid) then
 *	destroy only one half of the rwlock/mutex&cond union,
 *	depending whether it was allocated as shared
 */
int __db_pthread_mutex_destroy(struct __env *env, db_mutex_t mutex)
{
    DB_THREAD_INFO *ip;
    int ret, t_ret, failchk_thread;

    if (!env_mutex_on(env))
        return 0;

    DB_MUTEX *mutexp = mutex_get(env, mutex);

    ret = 0;
    failchk_thread = FALSE;
    /* Get information to determine if we are really the failchk thread. */
    if (f_isset((env->env_dbenv)->flags, DB_ENV_FAILCHK)) {
        ret = __env_set_state(env, &ip, THREAD_VERIFY);
        if (ip != NULL && ip->dbth_state == THREAD_FAILCHK)
            failchk_thread = TRUE;
    }

#ifndef HAVE_MUTEX_HYBRID
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED)) {
        /*
         * If there were dead processes waiting on the condition
         * we may not be able to destroy it.  Let failchk thread skip
         * this, unless destroy is required.
         * XXX What operating system resources might this leak?
         */
#ifdef HAVE_PTHREAD_RWLOCK_REINIT_OKAY
        if (!failchk_thread)
#endif
            ret = pthread_rwlock_destroy(&mutexp->u.rwlock;
        /* For rwlocks, we're done - must not destroy rest of union */
        return ret;
    }
#endif
    if (mutex_isset_flags(mutexp, DB_MUTEX_SELF_BLOCK)) {
        /*
         * If there were dead processes waiting on the condition
         * we may not be able to destroy it.  Let failchk thread
         * skip this, unless destroy is required.
         */
#ifdef HAVE_PTHREAD_COND_REINIT_OKAY
        if (!failchk_thread)
#endif
            ret = pthread_cond_destroy(&mutexp->u.m.cond);
        if (ret != 0)
            __db_err(env, ret, DB_STR("2026", "unable to destroy cond"));
    }
    t_ret = pthread_mutex_destroy(&mutexp->u.m.mutex);
    if (t_ret != 0 && !failchk_thread) {
        __db_err(env, t_ret, DB_STR("2027", "unable to destroy mutex"));
        if (ret == 0)
            ret = t_ret;
    }
    return ret;
}
