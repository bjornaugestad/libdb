#include <errno.h>
#include <stdbool.h>
/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_MUTEX_H_
#define _DB_MUTEX_H_

#include "dbinc/db_env.h"

/* The inlined trylock calls need access to the details of mutexes. */
#include "dbinc/mutex_int.h"


#if defined(__cplusplus)
extern "C" {
#endif

/*
 * By default, spin 50 times per processor if fail to acquire a test-and-set
 * mutex, we have anecdotal evidence it's a reasonable value.
 */
#define MUTEX_SPINS_PER_PROCESSOR 50

/*
 * Zero represents an unallocated mutex.
 */
#define MUTEX_INVALID 0

/*
 * True if no mutex is needed or it is marked exclusively locked.
 * This does not determine which thread holds the mutex.
 */
static inline bool mutex_lock_satisfied(struct __env *env, db_mutex_t mutex)
{
    return mutex == MUTEX_INVALID || !env_mutex_on(env) ||
        f_isset(env->env_dbenv->flags, DB_ENV_NOLOCKING) ||
        mutex_isset_flags(mutex_get(env, mutex), DB_MUTEX_LOCKED);
}

/*
 * We track mutex allocations by ID.
 */
#define MTX_APPLICATION 1
#define MTX_ATOMIC_EMULATION 2
#define MTX_DB_HANDLE 3
#define MTX_ENV_DBLIST 4
#define MTX_ENV_EXCLDBLIST 5
#define MTX_ENV_HANDLE 6
#define MTX_ENV_REGION 7
#define MTX_LOCK_REGION 8
#define MTX_LOGICAL_LOCK 9
#define MTX_LOG_FILENAME 10
#define MTX_LOG_FLUSH 11
#define MTX_LOG_HANDLE 12
#define MTX_LOG_REGION 13
#define MTX_MPOOLFILE_HANDLE 14
#define MTX_MPOOL_BH 15
#define MTX_MPOOL_FH 16
#define MTX_MPOOL_FILE_BUCKET 17
#define MTX_MPOOL_HANDLE 18
#define MTX_MPOOL_HASH_BUCKET 19
#define MTX_MPOOL_REGION 20
#define MTX_MUTEX_REGION 21
#define MTX_MUTEX_TEST 22
#define MTX_REP_CHKPT 23
#define MTX_REP_DATABASE 24
#define MTX_REP_DIAG 25
#define MTX_REP_EVENT 26
#define MTX_REP_REGION 27
#define MTX_REP_START 28
#define MTX_REP_WAITER 29
#define MTX_REPMGR 30
#define MTX_SEQUENCE 31
#define MTX_TWISTER 32
#define MTX_TCL_EVENTS 33
#define MTX_TXN_ACTIVE 34
#define MTX_TXN_CHKPT 35
#define MTX_TXN_COMMIT 36
#define MTX_TXN_MVCC 37
#define MTX_TXN_REGION 38
/*
 * Appended, not inserted in alphabetical order: these IDs are the index
 * space of the mutex-region allocation statistics, so renumbering the
 * existing entries would silently relabel every historical stat dump.
 */
#define MTX_MPOOL_AIO 39

#define MTX_MAX_ENTRY 39

/* The following macros are defined on some platforms, e.g. QNX. */
#undef __mutex_init
#undef __mutex_lock
#undef __mutex_timedlock
#undef __mutex_unlock
#undef __mutex_destroy
#undef __mutex_trylock

/* Redirect mutex calls to the correct functions. */
#if !defined(HAVE_MUTEX_HYBRID) &&                                                                 \
    (defined(HAVE_MUTEX_PTHREADS) || defined(HAVE_MUTEX_SOLARIS_LWP) ||                            \
     defined(HAVE_MUTEX_UI_THREADS))
#define __mutex_init(a, b, c) __db_pthread_mutex_init(a, b, c)
#define __mutex_lock(a, b) __db_pthread_mutex_lock(a, b, 0)
#define __mutex_timedlock(a, b, c) __db_pthread_mutex_lock(a, b, c)
#define __mutex_unlock(a, b) __db_pthread_mutex_unlock(a, b)
#define __mutex_destroy(a, b) __db_pthread_mutex_destroy(a, b)
#define __mutex_trylock(a, b) __db_pthread_mutex_trylock(a, b)
/*
 * These trylock versions do not support DB_ENV_FAILCHK. Callers which loop
 * checking mutexes which are held by dead processes or threads might spin.
 * These have ANSI-style definitions because this file can be included by
 * C++ files, and extern "C" affects linkage only, not argument typing.
 */
static inline int __db_pthread_mutex_trylock(struct __env *env, db_mutex_t mutex)
{
    int ret;
    DB_MUTEX *mutexp;
    if (!env_mutex_on(env) || f_isset((env->dbenv)->flags, DB_ENV_NOLOCKING))
        return 0;
    mutexp = mutex_get(env, mutex);
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        ret = pthread_rwlock_trywrlock(&mutexp->u.rwlock);
    else
        ret = pthread_mutex_trylock(&mutexp->u.m.mutex);
    if (ret == EBUSY)
        ret = DB_LOCK_NOTGRANTED;
    else if (ret == 0) {
        mutex_set_flags(mutexp, DB_MUTEX_LOCKED);
        env->dbenv->thread_id(env->dbenv, &mutexp->pid, &mutexp->tid);
        STAT_INC(env, mutex, set_nowait, mutexp->mutex_set_nowait, mutex);
    }
    return ret;
}
#define __mutex_rdlock(a, b) __db_pthread_mutex_readlock(a, b)
#define __mutex_tryrdlock(a, b) __db_pthread_mutex_tryreadlock(a, b)
static inline int __db_pthread_mutex_tryreadlock(struct __env *env, db_mutex_t mutex)
{
    int ret;
    DB_MUTEX *mutexp;
    if (!env_mutex_on(env) || f_isset((env->dbenv)->flags, DB_ENV_NOLOCKING))
        return 0;
    mutexp = mutex_get(env, mutex);
    if (mutex_isset_flags(mutexp, DB_MUTEX_SHARED))
        ret = pthread_rwlock_tryrdlock(&mutexp->u.rwlock);
    else
        return EINVAL;
    if (ret == EBUSY || ret == EDEADLK)
        ret = DB_LOCK_NOTGRANTED;
#ifdef HAVE_STATISTICS
    if (ret == 0)
        STAT_INC(env, mutex, set_rd_nowait, mutexp->mutex_set_nowait, mutex);
#endif
    return ret;
}
#elif defined(HAVE_MUTEX_FCNTL)
#define __mutex_init(a, b, c) __db_fcntl_mutex_init(a, b, c)
#define __mutex_lock(a, b) __db_fcntl_mutex_lock(a, b, 0)
#define __mutex_timedlock(a, b, c) __db_fcntl_lock(a, b, c)
#define __mutex_trylock(a, b) __db_fcntl_mutex_trylock(a, b)
#define __mutex_unlock(a, b) __db_fcntl_mutex_unlock(a, b)
#define __mutex_destroy(a, b) __db_fcntl_mutex_destroy(a, b)
#else
#define __mutex_init(a, b, c) __db_tas_mutex_init(a, b, c)
#define __mutex_lock(a, b) __db_tas_mutex_lock(a, b, 0)
#define __mutex_timedlock(a, b, c) __db_tas_mutex_lock(a, b, c)
#define __mutex_trylock(a, b) __db_tas_mutex_trylock(a, b)
#define __mutex_unlock(a, b) __db_tas_mutex_unlock(a, b)
#define __mutex_destroy(a, b) __db_tas_mutex_destroy(a, b)
#define __mutex_rdlock(a, b) __db_tas_mutex_readlock(a, b)
#define __mutex_tryrdlock(a, b) __db_tas_mutex_tryreadlock(a, b)
#endif

/*
 * When there is no method to get a shared latch, fall back to
 * implementing __mutex_rdlock() as getting an exclusive one.
 * This occurs either when !HAVE_SHARED_LATCHES or HAVE_MUTEX_FCNTL.
 */
#ifndef __mutex_rdlock
#define __mutex_rdlock(a, b) __mutex_lock(a, b)
#endif
#ifndef __mutex_tryrdlock
#define __mutex_tryrdlock(a, b) __mutex_trylock(a, b)
#endif

/*
 * Berkeley struct db ports may require single-threading at places in the code.
 */

/*
 * Single-threading defaults to a no-op.
 */
#ifndef DB_BEGIN_SINGLE_THREAD
#define DB_BEGIN_SINGLE_THREAD
#endif
#ifndef DB_END_SINGLE_THREAD
#define DB_END_SINGLE_THREAD
#endif

#if defined(__cplusplus)
}
#endif

#include "dbinc_auto/mutex_ext.h"

/* A mutex that was never allocated does not need to be acquired. */
static inline int mutex_lock(struct __env *env, db_mutex_t mutex, const char *file, int line)
{
    if (mutex == MUTEX_INVALID)
        return 0;
    (void)file;
    (void)line;
    return __mutex_lock(env, mutex);
}

static inline int mutex_readlock(struct __env *env, db_mutex_t mutex, const char *file, int line)
{
    if (mutex == MUTEX_INVALID)
        return 0;
    (void)file;
    (void)line;
    return __mutex_rdlock(env, mutex);
}

static inline int mutex_unlock(struct __env *env, db_mutex_t mutex)
{
    if (mutex == MUTEX_INVALID)
        return 0;
    return __mutex_unlock(env, mutex);
}

static inline int mutex_region_lock(struct __env *env)
{
    const DB_MUTEXREGION *region = env->env_mutex_handle->reginfo.primary;

    return mutex_lock(env, region->mtx_region, __FILE__, __LINE__);
}

static inline int mutex_region_unlock(struct __env *env)
{
    const DB_MUTEXREGION *region = env->env_mutex_handle->reginfo.primary;

    return mutex_unlock(env, region->mtx_region);
}

static inline int mutex_wait(struct __env *env, db_mutex_t mutex, db_timeout_t duration)
{
    if (mutex == MUTEX_INVALID)
        return 0;
    int ret = __mutex_timedlock(env, mutex, duration);
    return ret == DB_TIMEOUT ? 0 : ret;
}

/* Check the return value; DB_LOCK_NOTGRANTED means the mutex is busy. */
static inline int mutex_trylock(struct __env *env, db_mutex_t mutex, const char *file, int line)
{
    if (mutex == MUTEX_INVALID)
        return 0;
    (void)file;
    (void)line;
    return __mutex_trylock(env, mutex);
}

static inline int mutex_try_readlock(struct __env *env, db_mutex_t mutex, const char *file, int line)
{
    if (mutex == MUTEX_INVALID)
        return 0;
    (void)file;
    (void)line;
    return __mutex_tryrdlock(env, mutex);
}
#endif /* !_DB_MUTEX_H_ */
