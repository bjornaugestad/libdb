/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef HAVE_VERIFY

#include "db_config.h"
#include "db_int.h"

static int __db_log_novrfy(ENV *);
int __log_verify_pp(DB_ENV *, const DB_LOG_VERIFY_CONFIG *);
int __log_verify(DB_ENV *, const DB_LOG_VERIFY_CONFIG *);
int __log_verify_wrap __P((ENV * env, const char *, uint32_t, const char *, const char *, time_t,
                           time_t, uint32_t, uint32_t, uint32_t, uint32_t, int, int));

/*
 * __db_log_novrfy --
 *	Error when a Berkeley DB build doesn't include the access method.
 */
static int __db_log_novrfy(env)
ENV *env;
{
    __db_errx(env, DB_STR("2523", "library build did not include support for log verification"));
    return (DB_OPNOTSUP);
}

int __log_verify_pp(dbenv, lvconfig)
DB_ENV *dbenv;
const DB_LOG_VERIFY_CONFIG *lvconfig;
{

    /* The dbenv is intact, callers should properly take care of it. */
    return (__db_log_novrfy(dbenv->env));
}

int __log_verify(dbenv, lvconfig)
DB_ENV *dbenv;
const DB_LOG_VERIFY_CONFIG *lvconfig;
{

    return (__db_log_novrfy(dbenv->env));
}

int __log_verify_wrap(env, envhome, cachesize, dbfile, dbname, stime, etime, stfile, stoffset,
                      efile, eoffset, caf, verbose)
ENV *env;
const char *envhome, *dbfile, *dbname;
time_t stime, etime;
uint32_t cachesize, stfile, stoffset, efile, eoffset;
int caf, verbose;
{
    return (__db_log_novrfy(env));
}

#endif /* !HAVE_VERIFY */
