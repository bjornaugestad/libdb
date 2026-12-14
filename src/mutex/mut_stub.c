/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef HAVE_MUTEX_SUPPORT
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"

/*
 * If the library wasn't compiled with mutex support, various routines
 * aren't available.  Stub them here, returning an appropriate error.
 */
static int __db_nomutex(ENV *);

/*
 * __db_nomutex --
 *	Error when a Berkeley DB build doesn't include mutexes.
 */
static int __db_nomutex(env)
ENV *env;
{
    __db_errx(env, DB_STR("2001", "library build did not include support for mutexes"));
    return (DB_OPNOTSUP);
}

int __mutex_alloc_pp(dbenv, flags, indxp)
DB_ENV *dbenv;
uint32_t flags;
db_mutex_t *indxp;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_alloc(env, alloc_id, flags, indxp)
ENV *env;
int alloc_id;
uint32_t flags;
db_mutex_t *indxp;
{
    *indxp = MUTEX_INVALID;
    return (0);
}

void __mutex_clear(env, mutex) ENV *env;
db_mutex_t mutex;
{
}

int __mutex_free_pp(dbenv, indx)
DB_ENV *dbenv;
db_mutex_t indx;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_free(env, indxp)
ENV *env;
db_mutex_t *indxp;
{
    *indxp = MUTEX_INVALID;
    return (0);
}

int __mutex_get_align(dbenv, alignp)
DB_ENV *dbenv;
uint32_t *alignp;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_get_increment(dbenv, incrementp)
DB_ENV *dbenv;
uint32_t *incrementp;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_get_max(dbenv, maxp)
DB_ENV *dbenv;
uint32_t *maxp;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_get_tas_spins(dbenv, tas_spinsp)
DB_ENV *dbenv;
uint32_t *tas_spinsp;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_lock_pp(dbenv, indx)
DB_ENV *dbenv;
db_mutex_t indx;
{
    return (__db_nomutex(dbenv->env));
}

void __mutex_print_debug_single(env, tag, mutex, flags) ENV *env;
const char *tag;
db_mutex_t mutex;
uint32_t flags;
{
}

void __mutex_print_debug_stats(env, mbp, mutex, flags) ENV *env;
DB_MSGBUF *mbp;
db_mutex_t mutex;
uint32_t flags;
{
}

int __mutex_set_align(dbenv, align)
DB_ENV *dbenv;
uint32_t align;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_set_increment(dbenv, increment)
DB_ENV *dbenv;
uint32_t increment;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_get_init(dbenv, initp)
DB_ENV *dbenv;
uint32_t *initp;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_set_init(dbenv, init)
DB_ENV *dbenv;
uint32_t init;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_set_max(dbenv, max)
DB_ENV *dbenv;
uint32_t max;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_set_tas_spins(dbenv, tas_spins)
DB_ENV *dbenv;
uint32_t tas_spins;
{
    return (__db_nomutex(dbenv->env));
}

void __mutex_set_wait_info(env, mutex, waitp, nowaitp) ENV *env;
db_mutex_t mutex;
uintmax_t *waitp, *nowaitp;
{
    *waitp = *nowaitp = 0;
}

int __mutex_stat_pp(dbenv, statp, flags)
DB_ENV *dbenv;
DB_MUTEX_STAT **statp;
uint32_t flags;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_stat_print_pp(dbenv, flags)
DB_ENV *dbenv;
uint32_t flags;
{
    return (__db_nomutex(dbenv->env));
}

int __mutex_unlock_pp(dbenv, indx)
DB_ENV *dbenv;
db_mutex_t indx;
{
    return (__db_nomutex(dbenv->env));
}
#endif /* !HAVE_MUTEX_SUPPORT */
