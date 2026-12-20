#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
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
#include "dbinc/db_env.h"
#include "dbinc/lock.h"


static inline void mutex_pause(void)
{
#if defined(HAVE_MUTEX_ARM64_GCC_ASSEMBLY)
    __asm__ volatile("isb" : : : "memory");
#elif defined(HAVE_MUTEX_X86_64_GCC_ASSEMBLY)
    __asm__ volatile("pause" : :);
#else
    (void)0;
#endif
}

/* Acquire the latch exclusively. */
static inline bool mutex_acquire(DB_MUTEX *mutexp)
{
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        return atomic_compare_exchange(&mutexp->sharecount, 0, MUTEX_SHARE_ISEXCLUSIVE);
    return atomic_exchange_explicit(&mutexp->tas, 1, memory_order_acquire) == 0;
}

/*
 * Optional bounded exponential backoff between polls of a busy mutex.
 *
 * The spin loop polls the mutex after every mutex_pause().  With N spinners on
 * one latch, a release is seen by all N at once and all N try the
 * interlocked acquire together: N read-for-ownership requests on the line the
 * new owner must then write.  With DB_MUTEX_BACKOFF=<cap>, each failed poll
 * doubles the number of pauses before the next one, up to <cap>; the pauses
 * are charged to the same spin budget (mutex_set_tas_spins), so the time spun
 * before yielding is unchanged and only the polling rate falls.
 *
 * OFF by default (cap 1 = one pause per poll, the historical loop), because
 * it is unmeasured where it should matter.  On a 16-vCPU Graviton3, 16-64
 * threads on one latch, test/bench/spin_lat.c: cap 16 was null and cap 64
 * -7% at a 2 us critical section.  The coherence storm it targets needs
 * many more cores on one line than that box has; it is an arm of
 * test/bench/spinbench.sh for metal.  Read once per process; process-local
 * (nothing is stored in the region), so processes sharing an environment
 * may differ.
 */
static uint32_t __db_tas_backoff_max(void)
{
    static uint32_t cached = 0;
    const char *p;
    long v;

    if (cached == 0) {
        v = (p = getenv("DB_MUTEX_BACKOFF")) == NULL ? 1 : strtol(p, NULL, 10);
        cached = v < 1 ? 1 : v > 4096 ? 4096 : (uint32_t)v;
    }
    return cached;
}

/*
 * One failed poll: pause `backoff' times, charge them to the spin budget,
 * double `backoff' up to `backoff_max'.
 */
#define TAS_BACKOFF()                                                                              \
    do {                                                                                           \
        uint32_t __i;                                                                              \
        for (__i = backoff; __i > 0; --__i)                                                        \
            mutex_pause();                                                                         \
        if (nspins > backoff)                                                                      \
            nspins -= backoff - 1;                                                                 \
        else                                                                                       \
            nspins = 1;                                                                            \
        if ((backoff <<= 1) > backoff_max)                                                         \
            backoff = backoff_max;                                                                 \
    } while (0)

/*
 *	Initialize a test-and-set mutex.
 */
int __db_tas_mutex_init(struct __env *env, db_mutex_t mutex, uint32_t flags)
{
    int ret;

#ifndef HAVE_MUTEX_HYBRID
#endif

    DB_ENV *dbenv = env->env_dbenv;
    DB_MUTEX *mutexp = mutex_get(env, mutex);

    /* Check alignment. */
    if (((uintptr_t)mutexp & (dbenv->mutex_align - 1)) != 0) {
        __db_errx(env, DB_STR("2028", "TAS: mutex not appropriately aligned"));
        return EINVAL;
    }

    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        atomic_store_explicit(&mutexp->sharecount, 0, memory_order_relaxed);
    else
        atomic_store_explicit(&mutexp->tas, 0, memory_order_release);
#ifdef HAVE_MUTEX_HYBRID
    atomic_store_explicit(&mutexp->wait, 0, memory_order_relaxed);
    if ((ret = __db_pthread_mutex_init(env, mutex, flags | DB_MUTEX_SELF_BLOCK)) != 0)
        return ret;
#endif
    return 0;
}

/*
 *     Internal function to lock a mutex, or just try to lock it without waiting
 */
inline static int __db_tas_mutex_lock_int(struct __env *env, db_mutex_t mutex, db_timeout_t timeout,
    int nowait)
{
    DB_ENV *dbenv;
    DB_MUTEX *mutexp;
    DB_MUTEXMGR *mtxmgr;
    DB_MUTEXREGION *mtxregion;
    DB_THREAD_INFO *ip;
    struct timespec now, timespec;
    uint32_t backoff, backoff_max, nspins;
    int ret;
#ifdef HAVE_MUTEX_HYBRID
    const unsigned long micros = 0;
#else
    unsigned long micros, max_micros;
    db_timeout_t time_left;
#endif

    dbenv = env->env_dbenv;

    if (!env_mutex_on(env) || f_isset(dbenv->flags, DB_ENV_NOLOCKING))
        return 0;

    mtxmgr = env->env_mutex_handle;
    mtxregion = mtxmgr->reginfo.primary;
    mutexp = mutex_get(env, mutex);

    CHECK_MTX_THREAD(env, mutexp);

#ifdef HAVE_STATISTICS
    if (mutex_isset_flags(mutexp, DB_MUTEX_LOCKED))
        STAT_INC(env, mutex, set_wait, mutexp->mutex_set_wait, mutex);
    else
        STAT_INC(env, mutex, set_nowait, mutexp->mutex_set_nowait, mutex);
#endif

#ifndef HAVE_MUTEX_HYBRID
    /*
     * Wait 1ms initially, up to 10ms for mutexes backing logical database
     * locks, and up to 25 ms for mutual exclusion data structure mutexes.
     * SR: #7675
     */
    micros = 1000;
    max_micros = mutex_isset_flags(mutexp, DB_MUTEX_LOGICAL_LOCK) ? 10000 : 25000;
#endif

    /* Clear the ending timespec so it'll be initialed upon first need. */
    if (timeout != 0)
        timespecclear(&timespec);

    /*
     * Only check the thread state once, by initializing the thread
     * control block pointer to null.  If it is not the failchk
     * thread, then ip will have a valid value subsequent times
     * in the loop.
     */
    ip = NULL;
    backoff = 1;
    backoff_max = __db_tas_backoff_max();

loop: /* Attempt to acquire the resource for N spins. */
    for (nspins = mtxregion->stat.st_mutex_tas_spins; nspins > 0; --nspins) {

        /*
         * Avoid interlocked instructions until they're likely to
         * succeed by first checking whether it is held
         */
        if (mutex_is_busy(mutexp) || !mutex_acquire(mutexp)) {
            if (f_isset(dbenv->flags, DB_ENV_FAILCHK) && ip == NULL &&
                dbenv->is_alive(dbenv, mutexp->pid, mutexp->tid, 0) == 0) {
                ret = __env_set_state(env, &ip, THREAD_VERIFY);
                if (ret != 0 || ip->dbth_state == THREAD_FAILCHK)
                    return DB_RUNRECOVERY;
            }
            if (nowait)
                return DB_LOCK_NOTGRANTED;
            /*
             * Some systems (notably those with newer Intel CPUs)
             * need a small pause here. [#6975]  With the default
             * backoff_max of 1 this is exactly one mutex_pause().
             */
            TAS_BACKOFF();
            continue;
        }


#ifndef NDEBUG
        if (mutex_isset_flags(mutexp, DB_MUTEX_LOCKED)) {
            char buf[DB_THREADID_STRLEN];
            __db_errx(
                env,
                DB_STR_A("2030", "TAS lock failed: lock %ld currently in use: ID: %s", "%ld %s"),
                (long)mutex, dbenv->thread_id_string(dbenv, mutexp->pid, mutexp->tid, buf));
            return (__env_panic(env, EACCES));
        }
#endif
        mutex_set_flags(mutexp, DB_MUTEX_LOCKED);
        dbenv->thread_id(dbenv, &mutexp->pid, &mutexp->tid);

#ifndef NDEBUG
        /*
         * We want to switch threads as often as possible.  Yield
         * every time we get a mutex to ensure contention.
         */
        if (f_isset(dbenv->flags, DB_ENV_YIELDCPU))
            __os_yield(env, 0, 0);
#endif
        return 0;
    }

    /*
     * We need to wait for the lock to become available.
     * Possibly setup timeouts if this is the first wait, or
     * check expiration times for the second and subsequent waits.
     */
    if (timeout != 0) {
        /* Set the expiration time if this is the first sleep . */
        if (!timespecisset(&timespec))
            __clock_set_expires(env, &timespec, timeout);
        else {
            timespecclear(&now);
            if (__clock_expired(env, &now, &timespec))
                return DB_TIMEOUT;
#ifndef HAVE_MUTEX_HYBRID
            timespecsub(&now, &timespec);
            time_left = timespec_to_timeout(&now, 0);
            time_left = timeout - time_left;
            if (micros > time_left)
                micros = time_left;
#endif
        }
    }

    /*
     * This yields for a while for tas mutexes, and just gives up the
     * processor for hybrid mutexes.
     * By yielding here we can get the other thread to give up the
     * mutex before calling the more expensive library mutex call.
     * Tests have shown this to be a big win when there is contention.
     */
    __os_yield(env, 0, micros);

#if defined(HAVE_MUTEX_HYBRID)
    if (!mutex_is_busy(mutexp))
        goto loop;
    /* Wait until the mutex can be obtained exclusively or it times out. */
    if ((ret = __db_hybrid_mutex_suspend(env, mutex, timeout == 0 ? NULL : &timespec, TRUE)) != 0)
        return ret;
#else
    if ((micros <<= 1) > max_micros)
        micros = max_micros;
#endif

    /*
     * We're spinning.  The environment might be hung, and somebody else
     * has already recovered it.  The first thing recovery does is panic
     * the environment.  Check to see if we're never going to get this
     * mutex.
     */
    PANIC_CHECK(env);

    goto loop;
}

/*
 *	Lock on a mutex, blocking if necessary.
 */
int __db_tas_mutex_lock(struct __env *env, db_mutex_t mutex, db_timeout_t timeout)
{
    return (__db_tas_mutex_lock_int(env, mutex, timeout, 0));
}

/*
 *	Try to exclusively lock a mutex without ever blocking - ever!
 *
 *	Returns 0 on success,
 *		DB_LOCK_NOTGRANTED on timeout
 *		Possibly DB_RUNRECOVERY if DB_ENV_FAILCHK or panic.
 *
 *	This will work for DB_MUTEX_SHARED, though it always tries
 *	for exclusive access.
 */
int __db_tas_mutex_trylock(struct __env *env, db_mutex_t mutex)
{
    return (__db_tas_mutex_lock_int(env, mutex, 0, 1));
}

/*
 *    Internal function to get a shared lock on a latch, blocking if necessary.
 */
static inline int __db_tas_mutex_readlock_int(struct __env *env, db_mutex_t mutex, int nowait)
{
    DB_ENV *dbenv;
    DB_MUTEX *mutexp;
    DB_MUTEXMGR *mtxmgr;
    DB_MUTEXREGION *mtxregion;
    DB_THREAD_INFO *ip;
    int lock;
    uint32_t backoff, backoff_max, nspins;
    int ret;
#ifndef HAVE_MUTEX_HYBRID
    unsigned long micros, max_micros;
#endif
    dbenv = env->env_dbenv;

    if (!env_mutex_on(env) || f_isset(dbenv->flags, DB_ENV_NOLOCKING))
        return 0;

    mtxmgr = env->env_mutex_handle;
    mtxregion = mtxmgr->reginfo.primary;
    mutexp = mutex_get(env, mutex);

    CHECK_MTX_THREAD(env, mutexp);

    DB_ASSERT(env, mutex_isset_flags(mutexp, DB_MUTEX_SHARED));
#ifdef HAVE_STATISTICS
    if (mutex_isset_flags(mutexp, DB_MUTEX_LOCKED))
        STAT_INC(env, mutex, set_rd_wait, mutexp->mutex_set_rd_wait, mutex);
    else
        STAT_INC(env, mutex, set_rd_nowait, mutexp->mutex_set_rd_nowait, mutex);
#endif

#ifndef HAVE_MUTEX_HYBRID
    /*
     * Wait 1ms initially, up to 10ms for mutexes backing logical database
     * locks, and up to 25 ms for mutual exclusion data structure mutexes.
     * SR: #7675
     */
    micros = 1000;
    max_micros = mutex_isset_flags(mutexp, DB_MUTEX_LOGICAL_LOCK) ? 10000 : 25000;
#endif
    backoff = 1;
    backoff_max = __db_tas_backoff_max();

loop: /* Attempt to acquire the resource for N spins. */
    for (nspins = mtxregion->stat.st_mutex_tas_spins; nspins > 0; --nspins) {
        lock = atomic_read(&mutexp->sharecount);
        if (lock == MUTEX_SHARE_ISEXCLUSIVE ||
            !atomic_compare_exchange(&mutexp->sharecount, lock, lock + 1)) {
            /*
             * Some systems (notably those with newer Intel CPUs)
             * need a small pause here. [#6975]
             */
            TAS_BACKOFF();
            continue;
        }

        /* For shared latches the threadid is the last requestor's id.
         */
        dbenv->thread_id(dbenv, &mutexp->pid, &mutexp->tid);

        return 0;
    }

    /*
     * Waiting for the latched must be avoided when it could allow a
     * 'failchk'ing thread to hang.
     */
    if (f_isset(dbenv->flags, DB_ENV_FAILCHK) &&
        dbenv->is_alive(dbenv, mutexp->pid, mutexp->tid, 0) == 0) {
        ret = __env_set_state(env, &ip, THREAD_VERIFY);
        if (ret != 0 || ip->dbth_state == THREAD_FAILCHK)
            return DB_RUNRECOVERY;
    }

    /*
     * It is possible to spin out when the latch is just shared, due to
     * many threads or interrupts interfering with the compare&exchange.
     * Avoid spurious DB_LOCK_NOTGRANTED returns by retrying.
     */
    if (nowait) {
        if (atomic_read(&mutexp->sharecount) != MUTEX_SHARE_ISEXCLUSIVE)
            goto loop;
        return DB_LOCK_NOTGRANTED;
    }

    /* Wait for the lock to become available. */
#ifdef HAVE_MUTEX_HYBRID
    /*
     * By yielding here we can get the other thread to give up the
     * mutex before calling the more expensive library mutex call.
     * Tests have shown this to be a big win when there is contention.
     */
    __os_yield(env, 0, 0);
    if (atomic_read(&mutexp->sharecount) != MUTEX_SHARE_ISEXCLUSIVE)
        goto loop;
    /* Wait until the mutex is no longer exclusively locked. */
    if ((ret = __db_hybrid_mutex_suspend(env, mutex, NULL, FALSE)) != 0)
        return ret;
#else
    __os_yield(env, 0, micros);
    if ((micros <<= 1) > max_micros)
        micros = max_micros;
#endif

    /*
     * We're spinning.  The environment might be hung, and somebody else
     * has already recovered it.  The first thing recovery does is panic
     * the environment.  Check to see if we're never going to get this
     * mutex.
     */
    PANIC_CHECK(env);

    goto loop;
}

/*
 *	Get a shared lock on a latch, waiting if necessary.
 */
int __db_tas_mutex_readlock(struct __env *env, db_mutex_t mutex)
{
    return (__db_tas_mutex_readlock_int(env, mutex, 0));
}

/*
 *	Try to get a shared lock on a latch; don't wait when busy.
 */
int __db_tas_mutex_tryreadlock(struct __env *env, db_mutex_t mutex)
{
    return (__db_tas_mutex_readlock_int(env, mutex, 1));
}

/*
 *	Release a mutex.
 *
 *
 * Hybrid shared latch wakeup
 *	When an exclusive requester waits for the last shared holder to
 *	release, it increments mutexp->wait and pthread_cond_wait()'s. The
 *	last shared unlock calls __db_pthread_mutex_unlock() to wake it.
 */
int __db_tas_mutex_unlock(struct __env *env, db_mutex_t mutex)
{
    DB_ENV *dbenv;
    DB_MUTEX *mutexp;
#ifdef HAVE_MUTEX_HYBRID
    int ret;
#ifdef MUTEX_DIAG
    int waiters;
#endif
#endif
    int sharecount;
    dbenv = env->env_dbenv;

    if (!env_mutex_on(env) || f_isset(dbenv->flags, DB_ENV_NOLOCKING))
        return 0;

    mutexp = mutex_get(env, mutex);
#if defined(HAVE_MUTEX_HYBRID) && defined(MUTEX_DIAG)
    waiters = atomic_load_explicit(&mutexp->wait, memory_order_relaxed);
#endif

#if !defined(NDEBUG)
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED)) {
        if (atomic_read(&mutexp->sharecount) == 0) {
            __db_errx(env, DB_STR_A("2031", "shared unlock %ld already unlocked", "%ld"),
                      (long)mutex);
            return (__env_panic(env, EACCES));
        }
    } else
        if (!mutex_isset_flags(mutexp, DB_MUTEX_LOCKED)) {
        __db_errx(env, DB_STR_A("2032", "unlock %ld already unlocked", "%ld"), (long)mutex);
        return (__env_panic(env, EACCES));
    }
#endif

    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED)) {
        sharecount = atomic_read(&mutexp->sharecount);
        if (sharecount == MUTEX_SHARE_ISEXCLUSIVE) {
            mutex_clear_flags(mutexp, DB_MUTEX_LOCKED);
            /* Flush flag update before zeroing count */
            atomic_store_explicit(&mutexp->sharecount, 0, memory_order_release);
        } else {
            DB_ASSERT(env, sharecount > 0);
            sharecount = atomic_dec(&mutexp->sharecount);
            DB_ASSERT(env, sharecount >= 0);
            if (sharecount > 0)
                return 0;
        }
    } else
    {
        mutex_clear_flags(mutexp, DB_MUTEX_LOCKED);
        atomic_store_explicit(&mutexp->tas, 0, memory_order_release);
    }

#ifdef HAVE_MUTEX_HYBRID
#ifndef NDEBUG
    if (f_isset(dbenv->flags, DB_ENV_YIELDCPU))
        __os_yield(env, 0, 0);
#endif

    /* Prevent the load of wait from being hoisted before releasing the lock */
    atomic_thread_fence(memory_order_seq_cst);
    if (atomic_load_explicit(&mutexp->wait, memory_order_relaxed) && (ret = __db_pthread_mutex_unlock(env, mutex)) != 0)
        return ret;

#ifdef MUTEX_DIAG
    if (atomic_load_explicit(&mutexp->wait, memory_order_relaxed))
        printf("tas_unlock %ld %x waiters! busy %x waiters %d/%d\n", mutex, pthread_self(),
               mutex_busy_field(mutexp), waiters, atomic_load_explicit(&mutexp->wait, memory_order_relaxed));
#endif
#endif

    return 0;
}

/*
 *	Destroy a mutex.
 */
int __db_tas_mutex_destroy(struct __env *env, db_mutex_t mutex)
{
#ifdef HAVE_MUTEX_HYBRID
    int ret;
#endif

    if (!env_mutex_on(env))
        return 0;



#ifdef HAVE_MUTEX_HYBRID
    ret = __db_pthread_mutex_destroy(env, mutex);
    if (ret != 0)
        return ret;
#endif

    return 0;
}
