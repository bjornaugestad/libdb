#include <stddef.h>
#include <stdint.h>
/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_MUTEX_INT_H_
#define _DB_MUTEX_INT_H_

#include "dbinc/db_env.h"

#include "dbinc/atomic.h"

#if defined(__cplusplus)
extern "C" {
#endif

/*
 * Mutexes and Shared Latches
 *
 * Mutexes may be test-and-set (spinning & yielding when busy),
 * native versions (pthreads, WaitForSingleObject)
 * or a hybrid which has the lower no-contention overhead of test-and-set
 * mutexes, using operating system calls only to block and wakeup.
 *
 * Hybrid exclusive-only mutexes include a 'tas' field.
 * Hybrid DB_MUTEX_SHARED latches also include a 'shared' field.
 */

/*********************************************************************
 * POSIX.1 pthreads interface.
 *********************************************************************/
/*
 * Pthreads-based mutexes (exclusive-only) and latches (possibly shared)
 * have the same MUTEX_FIELDS union. Different parts of the union are used
 * depending on:
 *    -	whether HAVE_SHARED_LATCHES is defined, and
 *    - if HAVE_SHARED_LATCHES, whether this particular instance of a mutex
 *	is a shared mutexDB_MUTEX_SHARED.
 *
 * The rwlock part of the union is used *only* for non-hybrid shared latches;
 * in all other cases the mutex and cond fields are the only ones used.
 *
 *  configuration &	Who uses the field
 *  mutex
 *			mutex	cond	rwlock	tas
 * Native mutex		y	y
 * Hybrid mutexes	y	y		y
 * Native sharedlatches			y
 * Hybrid sharedlatches	y	y		y
 *
 * They all have a condition variable which is used only for
 * DB_MUTEX_SELF_BLOCK waits.
 *
 * There can be no self-blocking shared latches: the pthread_cond_wait() would
 * require getting a pthread_mutex_t, also it would not make sense.
 */



/*
 * The TAS lock byte is 0 when free and 1 when held.
 * Acquisition uses an acquire exchange; release uses a release store.
 * Shared latches use the atomic sharecount instead.
 * The hybrid sleep/wake handshake requires sequentially consistent
 * fences between publishing state and observing the other party.
 */
_Static_assert(ATOMIC_CHAR_LOCK_FREE == 2,
    "Lock-free char atomics required");
_Static_assert(sizeof(_Atomic unsigned char) == sizeof(unsigned char),
    "Atomic char size mismatch");
_Static_assert(_Alignof(_Atomic unsigned char) == _Alignof(unsigned char),
    "Atomic char alignment mismatch");

#if defined(HAVE_MUTEX_ARM64_GCC_ASSEMBLY)
#define MUTEX_PAUSE __asm__ volatile("isb" : : : "memory");
#elif defined(HAVE_MUTEX_X86_64_GCC_ASSEMBLY)
#define MUTEX_PAUSE __asm__ volatile("pause" : :);
#else
#define MUTEX_PAUSE (void)0;
#endif


/*
 * DB_MUTEXMGR --
 *	The mutex manager encapsulates the mutex system.
 */
struct __db_mutexmgr {
    /* These fields are never updated after creation, so not protected. */
    DB_ENV *dbenv;   /* Environment */
    REGINFO reginfo; /* Region information */

    void *mutex_array; /* Base of the mutex array */
};

/* Macros to lock/unlock the mutex region as a whole. */
#define MUTEX_SYSTEM_LOCK(dbenv)                                                                   \
    do { if ((((DB_MUTEXREGION *)(dbenv)->env_mutex_handle->reginfo.primary)->mtx_region) != MUTEX_INVALID && mutex_lock(dbenv, ((DB_MUTEXREGION *)(dbenv)->env_mutex_handle->reginfo.primary)->mtx_region, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0)
#define MUTEX_SYSTEM_UNLOCK(dbenv)                                                                 \
    do { if ((((DB_MUTEXREGION *)(dbenv)->env_mutex_handle->reginfo.primary)->mtx_region) != MUTEX_INVALID && mutex_unlock(dbenv, ((DB_MUTEXREGION *)(dbenv)->env_mutex_handle->reginfo.primary)->mtx_region) != 0) return DB_RUNRECOVERY; } while (0)

/*
 * DB_MUTEXREGION --
 *	The primary mutex data structure in the shared memory region.
 */
typedef struct __db_mutexregion { /* SHARED */
    /* These fields are initialized at create time and never modified. */
    roff_t mutex_off_alloc; /* Offset of mutex array */
    roff_t mutex_off;       /* Adjusted offset of mutex array */
    size_t mutex_size;   /* Size of the aligned mutex */
    roff_t thread_off;      /* Offset of the thread area. */

    db_mutex_t mtx_region; /* Region mutex. */

    /* Protected using the region mutex. */
    db_mutex_t mutex_next; /* Next free mutex */


    struct db_mutex_stat stat; /* Mutex statistics */
} DB_MUTEXREGION;

_Static_assert(sizeof(_Atomic uint32_t) == sizeof(uint32_t),
    "Atomic uint32_t size mismatch");
_Static_assert(_Alignof(_Atomic uint32_t) == _Alignof(uint32_t),
    "Atomic uint32_t alignment mismatch");

struct __db_mutex_t { /* SHARED */ /* Mutex. */
    union {
        struct {
            pthread_mutex_t mutex;
            pthread_cond_t cond;
        } m;
        pthread_rwlock_t rwlock;
    } u;
#ifdef HAVE_MUTEX_HYBRID
        /*
     * For hybrid and test-and-set shared latches it is a counter:
     * 0 means it is free,
     * -1 is exclusively locked,
     * > 0 is the number of shared readers.
     * Pthreads shared latches use pthread_rwlock instead.
     */
        _Atomic unsigned char tas;
    _Atomic int sharecount;
#endif
#ifdef HAVE_MUTEX_HYBRID
    _Atomic uint32_t wait; /* Count of waiters. */
#endif
    pid_t pid;         /* Process owning mutex */
    db_threadid_t tid; /* Thread owning mutex */

    db_mutex_t mutex_next_link; /* Linked list of free mutexes. */

#ifdef HAVE_STATISTICS
    int alloc_id; /* Allocation ID. */

    uint32_t mutex_set_wait;   /* Granted after wait. */
    uint32_t mutex_set_nowait; /* Granted without waiting. */
    uint32_t mutex_set_rd_wait;   /* Granted shared lock after wait. */
    uint32_t mutex_set_rd_nowait; /* Granted shared lock w/out waiting. */
#ifdef HAVE_MUTEX_HYBRID
    uint32_t hybrid_wait;
    uint32_t hybrid_wakeup; /* for counting spurious wakeups */
#endif
#endif

    /*
     * A subset of the flag arguments for __mutex_alloc().
     *
     * Flags should be an unsigned integer even if it's not required by
     * the possible flags values, getting a single byte on some machines
     * is expensive, and the mutex structure is a MP hot spot.
     */
    _Atomic uint32_t flags; /* MUTEX_XXX */
};

static inline uint32_t mutex_get_flags(const DB_MUTEX *mutexp)
{
    return atomic_load_explicit(&mutexp->flags, memory_order_seq_cst);
}

static inline uint32_t mutex_isset_flags(const DB_MUTEX *mutexp, uint32_t mask)
{
    return mutex_get_flags(mutexp) & mask;
}

static inline void mutex_set_flags(DB_MUTEX *mutexp, uint32_t mask)
{
    atomic_fetch_or_explicit(&mutexp->flags, mask, memory_order_seq_cst);
}

static inline void mutex_clear_flags(DB_MUTEX *mutexp, uint32_t mask)
{
    atomic_fetch_and_explicit(&mutexp->flags, ~mask, memory_order_seq_cst);
}

static inline void mutex_reset_flags(DB_MUTEX *mutexp, memory_order order)
{
    atomic_store_explicit(&mutexp->flags, 0, order);
}

/* Macro to get a reference to a specific mutex. */
#define MUTEXP_SET(env, indx)                                                                      \
    (env_isset_flags((env), ENV_PRIVATE)                                                                     \
         ? (DB_MUTEX *)indx                                                                        \
         : (DB_MUTEX *)((uint8_t *)env->env_mutex_handle->mutex_array +                               \
                        (indx) *                                                                   \
                            ((DB_MUTEXREGION *)env->env_mutex_handle->reginfo.primary)->mutex_size))

/*
 * Check that a particular mutex is exclusively held at least by someone, not
 * necessarily the current thread.
 */
#define MUTEX_IS_OWNED(env, mutex)                                                                 \
    (mutex == MUTEX_INVALID || !env_mutex_on(env) || f_isset((env->env_dbenv)->flags, DB_ENV_NOLOCKING) ||          \
     mutex_isset_flags(MUTEXP_SET(env, mutex), DB_MUTEX_LOCKED))

#ifdef HAVE_MUTEX_HYBRID
#define MUTEXP_IS_BUSY(mutexp)                                                                     \
    (mutex_isset_flags((mutexp), DB_MUTEX_SHARED) ? (atomic_read(&(mutexp)->sharecount) != 0)                  \
                                      : mutex_isset_flags((mutexp), DB_MUTEX_LOCKED))
#define MUTEXP_BUSY_FIELD(mutexp)                                                                  \
    (mutex_isset_flags((mutexp), DB_MUTEX_SHARED) ? (atomic_read(&(mutexp)->sharecount)) : mutex_get_flags((mutexp)))
#else
/* Pthread_rwlocks don't have an low-cost 'is it being shared?' predicate. */
#define MUTEXP_IS_BUSY(mutexp) (mutex_isset_flags((mutexp), DB_MUTEX_LOCKED))
#define MUTEXP_BUSY_FIELD(mutexp) (mutex_get_flags((mutexp)))
#endif

#define MUTEX_IS_BUSY(env, mutex)                                                                  \
    (mutex == MUTEX_INVALID || !env_mutex_on(env) || f_isset((env->dbenv)->flags, DB_ENV_NOLOCKING) ||          \
     MUTEXP_IS_BUSY(MUTEXP_SET(env, mutex)))

#define MUTEX_REQUIRED(env, mutex) DB_ASSERT(env, MUTEX_IS_OWNED(env, mutex))

#define MUTEX_REQUIRED_READ(env, mutex)                                                            \
    DB_ASSERT(env, MUTEX_IS_OWNED(env, mutex) || MUTEX_IS_BUSY(env, mutex))

/*
 * Test and set (and thus hybrid) shared latches use compare & exchange
 * to acquire; the others the mutex-setting primitive defined above.
 */

/* This is the value of the 'sharecount' of an exclusively held tas latch.
 * The particular value is not special; it is just unlikely to be caused
 * by releasing or acquiring a shared latch too many times.
 */
#define MUTEX_SHARE_ISEXCLUSIVE (-1024)

/*
 * Get an exclusive lock on a possibly sharable latch. We use the native
 * atomic exchange operation for non-sharable latches; it usually is faster.
 */
#define MUTEXP_ACQUIRE(mutexp)                                                                     \
    (mutex_isset_flags((mutexp), DB_MUTEX_SHARED)                                                              \
         ? atomic_compare_exchange(&(mutexp)->sharecount, 0, MUTEX_SHARE_ISEXCLUSIVE)         \
         : atomic_exchange_explicit(&(mutexp)->tas, 1, memory_order_acquire) == 0)



#if defined(__cplusplus)
}
#endif
#endif /* !_DB_MUTEX_INT_H_ */
