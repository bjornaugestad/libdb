#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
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

/*
 *	Lock specific creation of the DB_ENV structure.
 */
int __lock_env_create(DB_ENV *dbenv)
{
    uint32_t cpu;
    /*
     * !!!
     * Our caller has not yet had the opportunity to reset the panic
     * state or turn off mutex locking, and so we can neither check
     * the panic state or acquire a mutex in the DB_ENV create path.
     */
    dbenv->lk_init = 0;
    dbenv->lk_init_lockers = 0;
    dbenv->lk_init_objects = 0;

    /*
     * Default to 10 partitions per cpu.  This seems to be near
     * the point of diminishing returns on Xeon type processors.
     * Cpu count often returns the number of hyper threads and if
     * there is only one CPU you probably do not want to run partitions.
     */
    cpu = __os_cpu_count();
    dbenv->lk_partitions = cpu > 1 ? 10 * cpu : 1;

    return 0;
}

/*
 *	Lock specific destruction of the DB_ENV structure.
 */
void __lock_env_destroy(DB_ENV *dbenv)
{
    if (dbenv->lk_conflicts != NULL) {
        free(dbenv->lk_conflicts);
        dbenv->lk_conflicts = NULL;
    }
}

/*
 *	Get the conflicts matrix.
 */
int __lock_get_lk_conflicts(DB_ENV *dbenv, const uint8_t **lk_conflictsp, int *lk_modesp)
{

    struct __env *env = dbenv->env;
    DB_LOCKTAB *lt = env->env_lk_handle;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_lk_conflicts", DB_INIT_LOCK);

    if (env_locking_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        if (lk_conflictsp != NULL)
            *lk_conflictsp = lt->conflicts;
        if (lk_modesp != NULL)
            *lk_modesp = ((DB_LOCKREGION *)(lt->reginfo.primary))->nmodes;
    } else {
        if (lk_conflictsp != NULL)
            *lk_conflictsp = dbenv->lk_conflicts;
        if (lk_modesp != NULL)
            *lk_modesp = dbenv->lk_modes;
    }
    return 0;
}

/*
 *	Set the conflicts matrix.
 */
int __lock_set_lk_conflicts(DB_ENV *dbenv, uint8_t *lk_conflicts, int lk_modes)
{
    int ret;

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lk_conflicts", 1);

    if (dbenv->lk_conflicts != NULL) {
        free(dbenv->lk_conflicts);
        dbenv->lk_conflicts = NULL;
    }
    ret = __os_malloc(env, (size_t)(lk_modes * lk_modes), &dbenv->lk_conflicts);
    if (ret != 0)
        return ret;
    memcpy(dbenv->lk_conflicts, lk_conflicts, (size_t)(lk_modes * lk_modes));
    dbenv->lk_modes = lk_modes;

    return 0;
}

int __lock_get_lk_detect(DB_ENV *dbenv, uint32_t *lk_detectp)
{
    DB_LOCKTAB *lt;
    DB_THREAD_INFO *ip;

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_lk_detect", DB_INIT_LOCK);

    if (env_locking_on(env)) {
        lt = env->env_lk_handle;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        LOCK_REGION_LOCK(env);
        *lk_detectp = ((DB_LOCKREGION *)lt->reginfo.primary)->detect;
        LOCK_REGION_UNLOCK(env);
        env_leave(env, ip);
    } else
        *lk_detectp = dbenv->lk_detect;
    return 0;
}

/*
 *	DB_ENV->set_lk_detect.
 */
int __lock_set_lk_detect(DB_ENV *dbenv, uint32_t lk_detect)
{
    DB_LOCKREGION *region;
    DB_LOCKTAB *lt;
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->set_lk_detect", DB_INIT_LOCK);

    switch (lk_detect) {
    case DB_LOCK_DEFAULT:
    case DB_LOCK_EXPIRE:
    case DB_LOCK_MAXLOCKS:
    case DB_LOCK_MAXWRITE:
    case DB_LOCK_MINLOCKS:
    case DB_LOCK_MINWRITE:
    case DB_LOCK_OLDEST:
    case DB_LOCK_RANDOM:
    case DB_LOCK_YOUNGEST:
        break;
    default:
        __db_errx(env, DB_STR("2043",
                              "DB_ENV->set_lk_detect: unknown deadlock detection mode specified"));
        return EINVAL;
    }

    ret = 0;
    if (env_locking_on(env)) {
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;

        lt = env->env_lk_handle;
        region = lt->reginfo.primary;
        LOCK_REGION_LOCK(env);
        /*
         * Check for incompatible automatic deadlock detection requests.
         * There are scenarios where changing the detector configuration
         * is reasonable, but we disallow them guessing it is likely to
         * be an application error.
         *
         * We allow applications to turn on the lock detector, and we
         * ignore attempts to set it to the default or current value.
         */
        if (region->detect != DB_LOCK_NORUN && lk_detect != DB_LOCK_DEFAULT &&
            region->detect != lk_detect) {
            __db_errx(env,
                      DB_STR("2044", "DB_ENV->set_lk_detect: incompatible deadlock detector mode"));
            ret = EINVAL;
        } else if (region->detect == DB_LOCK_NORUN)
            region->detect = lk_detect;
        LOCK_REGION_UNLOCK(env);
        env_leave(env, ip);
    } else
        dbenv->lk_detect = lk_detect;

    return ret;
}

int __lock_get_lk_max_locks(DB_ENV *dbenv, uint32_t *lk_maxp)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_lk_maxlocks", DB_INIT_LOCK);

    if (env_locking_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *lk_maxp = ((DB_LOCKREGION *)env->env_lk_handle->reginfo.primary)->stat.st_maxlocks;
    } else
        *lk_maxp = dbenv->lk_max;
    return 0;
}

/*
 *	DB_ENV->set_lk_max_locks.
 */
int __lock_set_lk_max_locks(DB_ENV *dbenv, uint32_t lk_max)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lk_max_locks", 1);

    dbenv->lk_max = lk_max;
    return 0;
}

int __lock_get_lk_max_lockers(DB_ENV *dbenv, uint32_t *lk_maxp)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_lk_max_lockers", DB_INIT_LOCK);

    if (env_locking_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *lk_maxp = ((DB_LOCKREGION *)env->env_lk_handle->reginfo.primary)->stat.st_maxlockers;
    } else
        *lk_maxp = dbenv->lk_max_lockers;
    return 0;
}

/*
 *	DB_ENV->set_lk_max_lockers.
 */
int __lock_set_lk_max_lockers(DB_ENV *dbenv, uint32_t lk_max)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lk_max_lockers", 1);

    dbenv->lk_max_lockers = lk_max;
    return 0;
}

int __lock_get_lk_max_objects(DB_ENV *dbenv, uint32_t *lk_maxp)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_lk_max_objects", DB_INIT_LOCK);

    if (env_locking_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *lk_maxp = ((DB_LOCKREGION *)env->env_lk_handle->reginfo.primary)->stat.st_maxobjects;
    } else
        *lk_maxp = dbenv->lk_max_objects;
    return 0;
}

/*
 *	DB_ENV->set_lk_max_objects.
 */
int __lock_set_lk_max_objects(DB_ENV *dbenv, uint32_t lk_max)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lk_max_objects", 1);

    dbenv->lk_max_objects = lk_max;
    return 0;
}
int __lock_get_lk_partitions(DB_ENV *dbenv, uint32_t *lk_partitionp)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_lk_partitions", DB_INIT_LOCK);

    if (env_locking_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *lk_partitionp = ((DB_LOCKREGION *)env->env_lk_handle->reginfo.primary)->stat.st_partitions;
    } else
        *lk_partitionp = dbenv->lk_partitions;
    return 0;
}

/*
 *	DB_ENV->set_lk_partitions.
 */
int __lock_set_lk_partitions(DB_ENV *dbenv, uint32_t lk_partitions)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lk_partitions", 1);

    dbenv->lk_partitions = lk_partitions;
    return 0;
}
int __lock_get_lk_tablesize(DB_ENV *dbenv, uint32_t *lk_tablesizep)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_lk_tablesize", DB_INIT_LOCK);

    if (env_locking_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *lk_tablesizep = ((DB_LOCKREGION *)env->env_lk_handle->reginfo.primary)->stat.st_tablesize;
    } else
        *lk_tablesizep = dbenv->object_t_size;
    return 0;
}

/*
 *	DB_ENV->set_lk_tablesize.
 */
int __lock_set_lk_tablesize(DB_ENV *dbenv, uint32_t lk_tablesize)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lk_tablesize", 1);

    dbenv->object_t_size = lk_tablesize;
    return 0;
}

/*
 *	Set a locker's priority.
 */
int __lock_set_lk_priority(DB_ENV *dbenv, uint32_t lockid, uint32_t priority)
{
    DB_LOCKER *locker;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_locking_on(env))
        return EINVAL;

    ret = __lock_getlocker(env->env_lk_handle, lockid, 0, &locker);
    if (ret == 0) {
        /*
         * __lock_getlocker() with create == 0 reports a missing locker
         * by returning 0 with a NULL locker, not by returning an error,
         * so ret == 0 alone does not mean we have one.  Callers such as
         * __lock_vec_pp() rely on that contract (a locker legitimately
         * holds no locks), so check here rather than changing it.
         */
        if (locker == NULL)
            return EINVAL;
        locker->priority = priority;
    }
    return ret;
}

/*
 *	Get a locker's priority.
 */
int __lock_get_lk_priority(DB_ENV *dbenv, uint32_t lockid, uint32_t *priorityp)
{
    DB_LOCKER *locker;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_locking_on(env))
        return EINVAL;

    ret = __lock_getlocker(env->env_lk_handle, lockid, 0, &locker);
    if (ret == 0) {
        /* See the comment in __lock_set_lk_priority(). */
        if (locker == NULL)
            return EINVAL;
        *priorityp = locker->priority;
    }
    return ret;
}

int __lock_get_env_timeout(DB_ENV *dbenv, db_timeout_t *timeoutp, uint32_t flag)
{
    DB_LOCKREGION *region;
    DB_LOCKTAB *lt;
    DB_THREAD_INFO *ip;

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->get_env_timeout", DB_INIT_LOCK);

    int ret = 0;
    if (env_locking_on(env)) {
        lt = env->env_lk_handle;
        region = lt->reginfo.primary;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        LOCK_REGION_LOCK(env);
        switch (flag) {
        case DB_SET_LOCK_TIMEOUT:
            *timeoutp = region->lk_timeout;
            break;
        case DB_SET_TXN_TIMEOUT:
            *timeoutp = region->tx_timeout;
            break;
        default:
            ret = 1;
            break;
        }
        LOCK_REGION_UNLOCK(env);
        env_leave(env, ip);
    } else
        switch (flag) {
        case DB_SET_LOCK_TIMEOUT:
            *timeoutp = dbenv->lk_timeout;
            break;
        case DB_SET_TXN_TIMEOUT:
            *timeoutp = dbenv->tx_timeout;
            break;
        default:
            ret = 1;
            break;
        }

    if (ret)
        ret = __db_ferr(env, "DB_ENV->get_timeout", 0);

    return ret;
}

/*
 *	DB_ENV->set_lock_timeout.
 */
int __lock_set_env_timeout(DB_ENV *dbenv, db_timeout_t timeout, uint32_t flags)
{
    DB_LOCKREGION *region;
    DB_LOCKTAB *lt;
    DB_THREAD_INFO *ip;

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_locking_on(env))
        return __env_not_config(env, "DB_ENV->set_env_timeout", DB_INIT_LOCK);

    int ret = 0;
    if (env_locking_on(env)) {
        lt = env->env_lk_handle;
        region = lt->reginfo.primary;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        LOCK_REGION_LOCK(env);
        switch (flags) {
        case DB_SET_LOCK_TIMEOUT:
            region->lk_timeout = timeout;
            break;
        case DB_SET_TXN_TIMEOUT:
            region->tx_timeout = timeout;
            break;
        default:
            ret = 1;
            break;
        }
        LOCK_REGION_UNLOCK(env);
        env_leave(env, ip);
    } else
        switch (flags) {
        case DB_SET_LOCK_TIMEOUT:
            dbenv->lk_timeout = timeout;
            break;
        case DB_SET_TXN_TIMEOUT:
            dbenv->tx_timeout = timeout;
            break;
        default:
            ret = 1;
            break;
        }

    if (ret)
        ret = __db_ferr(env, "DB_ENV->set_timeout", 0);

    return ret;
}
