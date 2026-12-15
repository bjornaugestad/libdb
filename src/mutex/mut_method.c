/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 * __mutex_alloc_pp --
 *	Allocate a mutex, application method.
 *
 * PUBLIC: int __mutex_alloc_pp (DB_ENV *, uint32_t, db_mutex_t *);
 */
int __mutex_alloc_pp(DB_ENV *dbenv, uint32_t flags, db_mutex_t *indxp)
{
    DB_THREAD_INFO *ip;
    ENV *env;
    int ret;

    env = dbenv->env;

    if ((ret = __db_fchk(env, "DB_ENV->mutex_alloc", flags,
                         DB_MUTEX_PROCESS_ONLY | DB_MUTEX_SELF_BLOCK)) != 0)
        return ret;

    ENV_ENTER(env, ip);
    ret = __mutex_alloc(env, MTX_APPLICATION, flags, indxp);
    ENV_LEAVE(env, ip);

    return ret;
}

/*
 * __mutex_free_pp --
 *	Destroy a mutex, application method.
 *
 * PUBLIC: int __mutex_free_pp (DB_ENV *, db_mutex_t);
 */
int __mutex_free_pp(DB_ENV *dbenv, db_mutex_t indx)
{
    DB_THREAD_INFO *ip;
    ENV *env;
    int ret;

    env = dbenv->env;

    if (indx == MUTEX_INVALID)
        return EINVAL;

    /*
     * Internally Berkeley DB passes around the db_mutex_t address on
     * free, because we want to make absolutely sure the slot gets
     * overwritten with MUTEX_INVALID.  We don't export MUTEX_INVALID,
     * so we don't export that part of the API, either.
     */
    ENV_ENTER(env, ip);
    ret = __mutex_free(env, &indx);
    ENV_LEAVE(env, ip);

    return ret;
}

/*
 * __mutex_lock --
 *	Lock a mutex, application method.
 *
 * PUBLIC: int __mutex_lock_pp (DB_ENV *, db_mutex_t);
 */
int __mutex_lock_pp(DB_ENV *dbenv, db_mutex_t indx)
{
    DB_THREAD_INFO *ip;
    ENV *env;
    int ret;

    env = dbenv->env;

    if (indx == MUTEX_INVALID)
        return EINVAL;

    ENV_ENTER(env, ip);
    ret = __mutex_lock(env, indx);
    ENV_LEAVE(env, ip);
    return ret;
}

/*
 * __mutex_unlock --
 *	Unlock a mutex, application method.
 *
 * PUBLIC: int __mutex_unlock_pp (DB_ENV *, db_mutex_t);
 */
int __mutex_unlock_pp(DB_ENV *dbenv, db_mutex_t indx)
{
    DB_THREAD_INFO *ip;
    ENV *env;
    int ret;

    env = dbenv->env;

    if (indx == MUTEX_INVALID)
        return EINVAL;

    ENV_ENTER(env, ip);
    ret = __mutex_unlock(env, indx);
    ENV_LEAVE(env, ip);
    return ret;
}

/*
 * __mutex_get_align --
 *	DB_ENV->mutex_get_align.
 *
 * PUBLIC: int __mutex_get_align (DB_ENV *, uint32_t *);
 */
int __mutex_get_align(DB_ENV *dbenv, uint32_t *alignp)
{
    ENV *env;

    env = dbenv->env;

    if (MUTEX_ON(env)) {
        /* Cannot be set after open, no lock required to read. */
        *alignp = ((DB_MUTEXREGION *)env->mutex_handle->reginfo.primary)->stat.st_mutex_align;
    } else
        *alignp = dbenv->mutex_align;
    return 0;
}

/*
 * __mutex_set_align --
 *	DB_ENV->mutex_set_align.
 *
 * PUBLIC: int __mutex_set_align (DB_ENV *, uint32_t);
 */
int __mutex_set_align(DB_ENV *dbenv, uint32_t align)
{
    ENV *env;

    env = dbenv->env;

    ENV_ILLEGAL_AFTER_OPEN(env, "DB_ENV->set_mutex_align");

    if (align < _Alignof(DB_MUTEX) || !POWER_OF_TWO(align)) {
        __db_errx(
            env,
            DB_STR("2018",
                   "DB_ENV->mutex_set_align: alignment must be a power of two and satisfy DB_MUTEX alignment"));
        return EINVAL;
    }

    dbenv->mutex_align = align;
    return 0;
}

/*
 * __mutex_get_increment --
 *	DB_ENV->mutex_get_increment.
 *
 * PUBLIC: int __mutex_get_increment (DB_ENV *, uint32_t *);
 */
int __mutex_get_increment(DB_ENV *dbenv, uint32_t *incrementp)
{
    /*
     * We don't maintain the increment in the region (it just makes
     * no sense).  Return whatever we have configured on this handle,
     * nobody is ever going to notice.
     */
    *incrementp = dbenv->mutex_inc;
    return 0;
}

/*
 * __mutex_set_increment --
 *	DB_ENV->mutex_set_increment.
 *
 * PUBLIC: int __mutex_set_increment (DB_ENV *, uint32_t);
 */
int __mutex_set_increment(DB_ENV *dbenv, uint32_t increment)
{
    ENV *env;

    env = dbenv->env;

    ENV_ILLEGAL_AFTER_OPEN(env, "DB_ENV->set_mutex_increment");

    dbenv->mutex_cnt = 0;
    dbenv->mutex_inc = increment;
    return 0;
}

/*
 * __mutex_get_init --
 *	DB_ENV->mutex_get_init.
 *
 * PUBLIC: int __mutex_get_init (DB_ENV *, uint32_t *);
 */
int __mutex_get_init(DB_ENV *dbenv, uint32_t *initp)
{
    ENV *env;

    env = dbenv->env;

    if (MUTEX_ON(env)) {
        /* Cannot be set after open, no lock required to read. */
        *initp = ((DB_MUTEXREGION *)env->mutex_handle->reginfo.primary)->stat.st_mutex_init;
    } else
        *initp = dbenv->mutex_cnt;
    return 0;
}

/*
 * __mutex_set_init --
 *	DB_ENV->mutex_set_init.
 *
 * PUBLIC: int __mutex_set_init (DB_ENV *, uint32_t);
 */
int __mutex_set_init(DB_ENV *dbenv, uint32_t init)
{
    ENV *env;

    env = dbenv->env;

    ENV_ILLEGAL_AFTER_OPEN(env, "DB_ENV->set_mutex_init");

    dbenv->mutex_cnt = init;
    dbenv->mutex_inc = 0;
    return 0;
}

/*
 * __mutex_get_max --
 *	DB_ENV->mutex_get_max.
 *
 * PUBLIC: int __mutex_get_max (DB_ENV *, uint32_t *);
 */
int __mutex_get_max(DB_ENV *dbenv, uint32_t *maxp)
{
    ENV *env;

    env = dbenv->env;

    if (MUTEX_ON(env)) {
        /* Cannot be set after open, no lock required to read. */
        *maxp = ((DB_MUTEXREGION *)env->mutex_handle->reginfo.primary)->stat.st_mutex_max;
    } else
        *maxp = dbenv->mutex_max;
    return 0;
}

/*
 * __mutex_set_max --
 *	DB_ENV->mutex_set_max.
 *
 * PUBLIC: int __mutex_set_max (DB_ENV *, uint32_t);
 */
int __mutex_set_max(DB_ENV *dbenv, uint32_t max)
{
    ENV *env;

    env = dbenv->env;

    ENV_ILLEGAL_AFTER_OPEN(env, "DB_ENV->set_mutex_max");

    dbenv->mutex_max = max;
    dbenv->mutex_inc = 0;
    return 0;
}

/*
 * __mutex_get_tas_spins --
 *	DB_ENV->mutex_get_tas_spins.
 *
 * PUBLIC: int __mutex_get_tas_spins (DB_ENV *, uint32_t *);
 */
int __mutex_get_tas_spins(DB_ENV *dbenv, uint32_t *tas_spinsp)
{
    ENV *env;

    env = dbenv->env;

    if (MUTEX_ON(env)) {
        /* Cannot be set after open, no lock required to read. */
        *tas_spinsp =
            ((DB_MUTEXREGION *)env->mutex_handle->reginfo.primary)->stat.st_mutex_tas_spins;
    } else
        *tas_spinsp = dbenv->mutex_tas_spins;
    return 0;
}

/*
 * __mutex_set_tas_spins --
 *	DB_ENV->mutex_set_tas_spins.
 *
 * PUBLIC: int __mutex_set_tas_spins (DB_ENV *, uint32_t);
 */
int __mutex_set_tas_spins(DB_ENV *dbenv, uint32_t tas_spins)
{
    ENV *env;

    env = dbenv->env;

    /*
     * Bound the value -- less than 1 makes no sense, greater than 1M
     * makes no sense.
     */
    if (tas_spins == 0)
        tas_spins = 1;
    else if (tas_spins > 1000000)
        tas_spins = 1000000;

    /*
     * There's a theoretical race here, but I'm not interested in locking
     * the test-and-set spin count.  The worst possibility is a thread
     * reads out a bad spin count and spins until it gets the lock, but
     * that's awfully unlikely.
     */
    if (MUTEX_ON(env))
        ((DB_MUTEXREGION *)env->mutex_handle->reginfo.primary)->stat.st_mutex_tas_spins = tas_spins;
    else
        dbenv->mutex_tas_spins = tas_spins;
    return 0;
}

