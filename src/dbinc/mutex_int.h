#include <assert.h>
#include <stdbool.h>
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
 * Hybrid mutexes spin using atomics and use a pthread mutex and
 * condition variable to sleep and wake. Native shared latches use
 * the pthread read/write lock. Shared latches cannot self-block.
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

/*
 * DB_MUTEXMGR --
 *	The mutex manager encapsulates the mutex system.
 */
struct __db_mutexmgr {
    /* These fields are never updated after creation, so not protected. */
    DB_ENV *dbenv;   /* Environment */
    REGINFO reginfo; /* Region information */

    DB_MUTEX *mm_mutex_array; /* Aligned base of mutex storage. */
};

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
    _Atomic unsigned char tas;
    /*
     * 0: free; MUTEX_SHARE_ISEXCLUSIVE: exclusively locked;
     * positive: number of shared readers.
     */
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

/* Private environments store pointers; shared environments store indices. */
static inline DB_MUTEX *mutex_get(const struct __env *env, db_mutex_t mutex)
{
    if (env_isset_flags(env, ENV_PRIVATE))
        return (DB_MUTEX *)mutex;

    const DB_MUTEXMGR *mtxmgr = env->env_mutex_handle;
    const DB_MUTEXREGION *region = mtxmgr->reginfo.primary;

    (void)region; // do avoid warnings in release builds. TODO: remove it all. boa@20261219

#if 0
    return (DB_MUTEX *)((uint8_t *)mtxmgr->mm_mutex_array + mutex * region->mutex_size);
#else
    assert(region->mutex_size == sizeof(DB_MUTEX));
    return &mtxmgr->mm_mutex_array[mutex];
#endif
}

static inline bool mutex_is_busy(const DB_MUTEX *mutexp)
{
#ifdef HAVE_MUTEX_HYBRID
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        return atomic_read(&mutexp->sharecount) != 0;
#endif
    /* Native rwlocks expose only exclusive ownership here. */
    return mutex_isset_flags(mutexp, DB_MUTEX_LOCKED) != 0;
}

#ifdef MUTEX_DIAG
static inline uint32_t mutex_busy_field(const DB_MUTEX *mutexp)
{
#ifdef HAVE_MUTEX_HYBRID
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        return (uint32_t)atomic_read(&mutexp->sharecount);
#endif
    return mutex_get_flags(mutexp);
}
#endif

/* Negative sentinel for exclusive ownership, distinct from reader counts. */
#define MUTEX_SHARE_ISEXCLUSIVE (-1024)

#if defined(__cplusplus)
}
#endif
#endif /* !_DB_MUTEX_INT_H_ */
