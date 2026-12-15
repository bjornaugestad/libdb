/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_MUTEX_INT_H_
#define _DB_MUTEX_INT_H_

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
#if defined(HAVE_MUTEX_PTHREADS)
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
#define MUTEX_FIELDS                                                                               \
    union {                                                                                        \
        struct {                                                                                   \
            pthread_mutex_t mutex; /* Mutex */                                                     \
            pthread_cond_t cond;   /* Condition variable */                                        \
        } m;                                                                                       \
        pthread_rwlock_t rwlock; /* Read/write lock */                                             \
    } u;

#if defined(HAVE_SHARED_LATCHES) && !defined(HAVE_MUTEX_HYBRID)
#define RET_SET_PTHREAD_LOCK(mutexp, ret)                                                          \
    do {                                                                                           \
        if (F_ISSET(mutexp, DB_MUTEX_SHARED))                                                      \
            RET_SET((pthread_rwlock_wrlock(&(mutexp)->u.rwlock)), ret);                            \
        else                                                                                       \
            RET_SET((pthread_mutex_lock(&(mutexp)->u.m.mutex)), ret);                              \
    } while (0)
#define RET_SET_PTHREAD_TRYLOCK(mutexp, ret)                                                       \
    do {                                                                                           \
        if (F_ISSET(mutexp, DB_MUTEX_SHARED))                                                      \
            RET_SET((pthread_rwlock_trywrlock(&(mutexp)->u.rwlock)), ret);                         \
        else                                                                                       \
            RET_SET((pthread_mutex_trylock(&(mutexp)->u.m.mutex)), ret);                           \
    } while (0)
#else
#define RET_SET_PTHREAD_LOCK(mutexp, ret) RET_SET(pthread_mutex_lock(&(mutexp)->u.m.mutex), ret);
#define RET_SET_PTHREAD_TRYLOCK(mutexp, ret)                                                       \
    RET_SET(pthread_mutex_trylock(&(mutexp)->u.m.mutex), ret);
#endif
#endif


/*********************************************************************
 * ARM64/AArch64 gcc/clang.
 *********************************************************************/
#ifdef HAVE_MUTEX_ARM64_GCC_ASSEMBLY
typedef volatile unsigned char tsl_t;

#ifdef LOAD_ACTUAL_MUTEX_CODE
/*
 * 0 is clear, 1 is set.
 *
 * The primitives are the compiler's __atomic builtins rather than hand-written
 * asm, because the right instruction depends on the target and only the
 * compiler knows the target:
 *
 *   -march=armv8.1-a or later (Graviton2+, Neoverse, Apple M*):
 *	MUTEX_SET is one LSE `swpab' (swap byte, acquire).
 *   -march=armv8-a with outline atomics (the clang and gcc >= 10 default):
 *	a call to __aarch64_swp1_acq, which tests for LSE ONCE at load time
 *	and uses `swpab' or an `ldaxrb'/`stxrb' retry loop.
 *   -mno-outline-atomics on armv8.0:
 *	an inline `ldaxrb'/`stxrb' loop.
 * Inline `swpab' asm would SIGILL on armv8.0 cores (Cortex-A53/A72,
 * Graviton1), which still run Linux and FreeBSD.
 *
 * MEMORY ORDERING.  AArch64 is weakly ordered; the x86 TSO argument ("a plain
 * store is a release, a locked instruction is a full fence") does NOT carry
 * over.  On AArch64 plain stores to different addresses can become visible
 * out of program order, and a plain load can be satisfied before an earlier
 * plain store is visible.  So each edge is made explicit:
 *
 * 1. Acquire: MUTEX_SET is an exchange with ACQUIRE semantics.  No load or
 *    store in the critical section can be performed before the swap reads
 *    0.  That is the whole of the acquire requirement, so MEMBAR_ENTER is
 *    empty.  (The shared-latch acquire is __os_atomic_cas, SEQ_CST,
 *    os_atomic.c, which is stronger still.)
 *
 * 2. Release: MUTEX_UNSET is a store-release (`stlrb').  Every store of the
 *    critical section, INCLUDING the F_CLR(DB_MUTEX_LOCKED) that
 *    __db_tas_mutex_unlock does immediately before it, is visible before
 *    the lock byte reads 0.  A plain `*tsl = 0' -- correct on x86 -- would
 *    let the next owner see the byte clear and then read stale data.
 *
 * 3. Release of an EXCLUSIVELY held SHARED latch: __db_tas_mutex_unlock
 *    publishes it with atomic_init(&sharecount, 0), which is a RELAXED
 *    store (os_atomic.c), preceded by MEMBAR_EXIT.  On x86 MEMBAR_EXIT can
 *    be empty because TSO orders stores.  Here it is NOT optional: it is
 *    the only thing ordering the critical section's stores before the
 *    relaxed store, so it must be at least a release fence.  (Other weakly
 *    ordered TAS ports -- ARM32, PPC, MIPS -- leave MEMBAR_EXIT empty and
 *    carry this latent defect; they are not configured as hybrid here.)
 *
 * 4. The hybrid sleep/wake handshake is Dekker-shaped.  The unlocker STORES
 *    the lock free and then LOADS mutexp->wait; a sleeper
 *    (__db_hybrid_mutex_suspend) STORES wait++ and then LOADS the lock
 *    state.  If either side's load may pass its own earlier store, both can
 *    read the old value: the unlocker sees wait == 0 and signals nobody, and
 *    the sleeper sees the lock held and sleeps forever -- a lost wakeup.
 *    Acquire/release orderings do NOT forbid that outcome (it is the
 *    store-buffering litmus test); only a store->load fence does.  So
 *    MUTEX_MEMBAR is a full SEQ_CST fence (`dmb ish'), placed between the
 *    store and the load on both sides (mut_tas.c, mut_pthread.c).
 */
#define MUTEX_SET(tsl) (__atomic_exchange_n((tsl), 1, __ATOMIC_ACQUIRE) == 0)
#define MUTEX_UNSET(tsl) __atomic_store_n((tsl), 0, __ATOMIC_RELEASE)
#define MUTEX_INIT(tsl) (MUTEX_UNSET(tsl), 0)
#define MUTEX_MEMBAR(addr)                                                                         \
    ({                                                                                             \
        __atomic_thread_fence(__ATOMIC_SEQ_CST);                                                   \
        1;                                                                                         \
    })
#define MEMBAR_ENTER()
#define MEMBAR_EXIT() __atomic_thread_fence(__ATOMIC_RELEASE)

/*
 * The spin-wait hint is `isb', not `yield'.  Measured on Neoverse-V1
 * (Graviton3, test/bench/spin_hint_cost.c): `yield' costs 0.39 ns, exactly a
 * `nop' -- it is an SMT hint and these cores have no SMT -- so a `yield'
 * spin loop issues loads at full speed on the line the holder must write.
 * `isb' costs 12.7 ns, close to x86 `pause' on Ice Lake (11.9 ns, same
 * program), so the spin count means about the same wall time on both.
 */
#define MUTEX_PAUSE __asm__ volatile("isb" : : : "memory");
#endif
#endif

/*********************************************************************
 * x86/gcc (32- and 64-bit) assembly.
 *********************************************************************/
#if defined(HAVE_MUTEX_X86_GCC_ASSEMBLY) || defined(HAVE_MUTEX_X86_64_GCC_ASSEMBLY)
typedef volatile unsigned char tsl_t;

#ifdef LOAD_ACTUAL_MUTEX_CODE
/* gcc/x86: 0 is clear, 1 is set. */
#define MUTEX_SET(tsl)                                                                             \
    ({                                                                                             \
        tsl_t __r;                                                                                 \
        __asm__ volatile("movb $1, %b0\n\t"                                                        \
                         "xchgb %b0,%1"                                                            \
                         : "=&q"(__r)                                                              \
                         : "m"(*(tsl_t *)(tsl))                                                    \
                         : "memory", "cc");                                                        \
        !__r; /* return 1 on success, 0 on failure */                                              \
    })

#define MUTEX_UNSET(tsl) (*(tsl_t *)(tsl) = 0)
#define MUTEX_INIT(tsl) (MUTEX_UNSET(tsl), 0)
/*
 * We need to pass a valid address to generate the memory barrier
 * otherwise PURIFY will complain.  Use something referenced recently
 * and initialized.
 */
#if defined(HAVE_MUTEX_X86_GCC_ASSEMBLY)
#define MUTEX_MEMBAR(addr)                                                                         \
    ({                                                                                             \
        __asm__ volatile("lock; addl $0, %0" ::"m"(addr) : "memory");                              \
        1;                                                                                         \
    })
#else
#define MUTEX_MEMBAR(addr)                                                                         \
    ({                                                                                             \
        __asm__ volatile("mfence" ::: "memory");                                                   \
        1;                                                                                         \
    })
#endif

/*
 * From Intel's performance tuning documentation (and see SR #6975):
 * ftp://download.intel.com/design/perftool/cbts/appnotes/sse2/w_spinlock.pdf
 *
 * "For this reason, it is highly recommended that you insert the PAUSE
 * instruction into all spin-wait code immediately. Using the PAUSE
 * instruction does not affect the correctness of programs on existing
 * platforms, and it improves performance on Pentium 4 processor platforms."
 */
#define MUTEX_PAUSE __asm__ volatile("rep; nop" : :);
#endif
#endif

/* End of operating system & hardware architecture-specific definitions */

/*
 * Mutex alignment defaults to sizeof(unsigned int).
 *
 * !!!
 * Various systems require different alignments for mutexes (the worst we've
 * seen so far is 16-bytes on some HP architectures).  Malloc(3) is assumed
 * to return reasonable alignment, all other mutex users must ensure proper
 * alignment locally.
 */
#ifndef MUTEX_ALIGN
#define MUTEX_ALIGN sizeof(unsigned int)
#endif

/*
 * Mutex destruction defaults to a no-op.
 */
#ifndef MUTEX_DESTROY
#define MUTEX_DESTROY(x)
#endif

/*
 * Mutex pause defaults to a no-op.
 */
#ifndef MUTEX_PAUSE
#define MUTEX_PAUSE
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
    MUTEX_LOCK(dbenv, ((DB_MUTEXREGION *)(dbenv)->mutex_handle->reginfo.primary)->mtx_region)
#define MUTEX_SYSTEM_UNLOCK(dbenv)                                                                 \
    MUTEX_UNLOCK(dbenv, ((DB_MUTEXREGION *)(dbenv)->mutex_handle->reginfo.primary)->mtx_region)

/*
 * DB_MUTEXREGION --
 *	The primary mutex data structure in the shared memory region.
 */
typedef struct __db_mutexregion { /* SHARED */
    /* These fields are initialized at create time and never modified. */
    roff_t mutex_off_alloc; /* Offset of mutex array */
    roff_t mutex_off;       /* Adjusted offset of mutex array */
    db_size_t mutex_size;   /* Size of the aligned mutex */
    roff_t thread_off;      /* Offset of the thread area. */

    db_mutex_t mtx_region; /* Region mutex. */

    /* Protected using the region mutex. */
    db_mutex_t mutex_next; /* Next free mutex */


    DB_MUTEX_STAT stat; /* Mutex statistics */
} DB_MUTEXREGION;

#ifdef HAVE_MUTEX_SUPPORT
struct __db_mutex_t { /* SHARED */ /* Mutex. */
#ifdef MUTEX_FIELDS
    MUTEX_FIELDS /* Opaque thread mutex structures. */
#endif
#ifndef HAVE_MUTEX_FCNTL
#if defined(HAVE_MUTEX_HYBRID) || (defined(HAVE_SHARED_LATCHES) && !defined(HAVE_MUTEX_PTHREADS))
        /*
     * For hybrid and test-and-set shared latches it is a counter:
     * 0 means it is free,
     * -1 is exclusively locked,
     * > 0 is the number of shared readers.
     * Pthreads shared latches use pthread_rwlock instead.
     */
        tsl_t tas;
    db_atomic_t sharecount;
#elif !defined(MUTEX_FIELDS)
        /*
     * This is the Test and Set flag for exclusive latches (mutexes):
     * there is a free value (often 0, 1, or -1) and a set value.
     */
        tsl_t tas;
#endif
#endif
#ifdef HAVE_MUTEX_HYBRID
    volatile uint32_t wait; /* Count of waiters. */
#endif
    pid_t pid;         /* Process owning mutex */
    db_threadid_t tid; /* Thread owning mutex */

    db_mutex_t mutex_next_link; /* Linked list of free mutexes. */

#ifdef HAVE_STATISTICS
    int alloc_id; /* Allocation ID. */

    uint32_t mutex_set_wait;   /* Granted after wait. */
    uint32_t mutex_set_nowait; /* Granted without waiting. */
#ifdef HAVE_SHARED_LATCHES
    uint32_t mutex_set_rd_wait;   /* Granted shared lock after wait. */
    uint32_t mutex_set_rd_nowait; /* Granted shared lock w/out waiting. */
#endif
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
    volatile uint32_t flags; /* MUTEX_XXX */
};
#endif

/* Macro to get a reference to a specific mutex. */
#define MUTEXP_SET(env, indx)                                                                      \
    (F_ISSET(env, ENV_PRIVATE)                                                                     \
         ? (DB_MUTEX *)indx                                                                        \
         : (DB_MUTEX *)((uint8_t *)env->mutex_handle->mutex_array +                               \
                        (indx) *                                                                   \
                            ((DB_MUTEXREGION *)env->mutex_handle->reginfo.primary)->mutex_size))

/*
 * Check that a particular mutex is exclusively held at least by someone, not
 * necessarily the current thread.
 */
#ifdef HAVE_MUTEX_SUPPORT
#define MUTEX_IS_OWNED(env, mutex)                                                                 \
    (mutex == MUTEX_INVALID || !MUTEX_ON(env) || F_ISSET(env->dbenv, DB_ENV_NOLOCKING) ||          \
     F_ISSET(MUTEXP_SET(env, mutex), DB_MUTEX_LOCKED))
#else
#define MUTEX_IS_OWNED(env, mutex) 0
#endif

#if defined(HAVE_MUTEX_HYBRID) || defined(DB_WIN32) ||                                             \
    (defined(HAVE_SHARED_LATCHES) && !defined(HAVE_MUTEX_PTHREADS))
#define MUTEXP_IS_BUSY(mutexp)                                                                     \
    (F_ISSET(mutexp, DB_MUTEX_SHARED) ? (atomic_read(&(mutexp)->sharecount) != 0)                  \
                                      : F_ISSET(mutexp, DB_MUTEX_LOCKED))
#define MUTEXP_BUSY_FIELD(mutexp)                                                                  \
    (F_ISSET(mutexp, DB_MUTEX_SHARED) ? (atomic_read(&(mutexp)->sharecount)) : (mutexp)->flags)
#else
/* Pthread_rwlocks don't have an low-cost 'is it being shared?' predicate. */
#define MUTEXP_IS_BUSY(mutexp) (F_ISSET((mutexp), DB_MUTEX_LOCKED))
#define MUTEXP_BUSY_FIELD(mutexp) ((mutexp)->flags)
#endif

#define MUTEX_IS_BUSY(env, mutex)                                                                  \
    (mutex == MUTEX_INVALID || !MUTEX_ON(env) || F_ISSET(env->dbenv, DB_ENV_NOLOCKING) ||          \
     MUTEXP_IS_BUSY(MUTEXP_SET(env, mutex)))

#define MUTEX_REQUIRED(env, mutex) DB_ASSERT(env, MUTEX_IS_OWNED(env, mutex))

#define MUTEX_REQUIRED_READ(env, mutex)                                                            \
    DB_ASSERT(env, MUTEX_IS_OWNED(env, mutex) || MUTEX_IS_BUSY(env, mutex))

/*
 * Test and set (and thus hybrid) shared latches use compare & exchange
 * to acquire; the others the mutex-setting primitive defined above.
 */
#ifdef LOAD_ACTUAL_MUTEX_CODE

#if defined(HAVE_SHARED_LATCHES)
/* This is the value of the 'sharecount' of an exclusively held tas latch.
 * The particular value is not special; it is just unlikely to be caused
 * by releasing or acquiring a shared latch too many times.
 */
#define MUTEX_SHARE_ISEXCLUSIVE (-1024)

/*
 * Get an exclusive lock on a possibly sharable latch. We use the native
 * MUTEX_SET() operation for non-sharable latches; it usually is faster.
 */
#define MUTEXP_ACQUIRE(mutexp)                                                                     \
    (F_ISSET(mutexp, DB_MUTEX_SHARED)                                                              \
         ? atomic_compare_exchange(&(mutexp)->sharecount, 0, MUTEX_SHARE_ISEXCLUSIVE)         \
         : MUTEX_SET(&(mutexp)->tas))
#else
#define MUTEXP_ACQUIRE(mutexp) MUTEX_SET(&(mutexp)->tas)
#endif

#ifndef MEMBAR_ENTER
#define MEMBAR_ENTER()
#define MEMBAR_EXIT()
#endif

#endif

#if defined(__cplusplus)
}
#endif
#endif /* !_DB_MUTEX_INT_H_ */
