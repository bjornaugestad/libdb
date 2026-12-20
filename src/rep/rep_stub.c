#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef HAVE_REPLICATION
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"

/*
 * If the library wasn't compiled with replication support, various routines
 * aren't available.  Stub them here, returning an appropriate error.
 */

/*
 *	Error when a Berkeley struct db build doesn't include replication support.
 */
static int __db_norep(env)
ENV *env;
{
    __db_errx(env, DB_STR("3581", "library build did not include support for replication"));
    return DB_OPNOTSUP;
}

int __db_rep_enter(dbp, checkgen, checklock, return_now)
struct db *dbp;
int checkgen, checklock, return_now;
{
    return (__db_norep(dbp->env));
}

int __env_rep_enter(env, checklock)
ENV *env;
int checklock;
{
    return (__db_norep(env));
}

int __env_db_rep_exit(env)
ENV *env;
{
    return (__db_norep(env));
}

int __op_rep_enter(env, local_nowait, obey_user)
ENV *env;
int local_nowait, obey_user;
{
    return (__db_norep(env));
}

int __op_rep_exit(env)
ENV *env;
{
    return (__db_norep(env));
}

int __archive_rep_enter(env)
ENV *env;
{
    return 0;
}

int __archive_rep_exit(env)
ENV *env;
{
    return 0;
}

int __rep_bulk_message(env, bulkp, repth, lsnp, dbt, flags)
ENV *env;
REP_BULK *bulkp;
REP_THROTTLE *repth;
struct db_lsn *lsnp;
const struct db_dbt *dbt;
uint32_t flags;
{
    return (__db_norep(env));
}

int __rep_env_refresh(env)
ENV *env;
{
    return 0;
}

int __rep_elect_pp(dbenv, nsites, nvotes, flags)
DB_ENV *dbenv;
uint32_t nsites, nvotes;
uint32_t flags;
{
    return (__db_norep(dbenv->env));
}

int __rep_flush(dbenv)
DB_ENV *dbenv;
{
    return (__db_norep(dbenv->env));
}

int __rep_lease_check(env, refresh)
ENV *env;
int refresh;
{
    return (__db_norep(env));
}

int __rep_lease_expire(env)
ENV *env;
{
    return (__db_norep(env));
}

void __rep_msg(env, msg) const ENV *env;
const char *msg;
{
    return;
}

int __rep_get_clockskew(dbenv, fast_clockp, slow_clockp)
DB_ENV *dbenv;
uint32_t *fast_clockp, *slow_clockp;
{
    return (__db_norep(dbenv->env));
}

int __rep_set_clockskew(dbenv, fast_clock, slow_clock)
DB_ENV *dbenv;
uint32_t fast_clock, slow_clock;
{
    return (__db_norep(dbenv->env));
}

int __rep_set_nsites_pp(dbenv, n)
DB_ENV *dbenv;
uint32_t n;
{
    return (__db_norep(dbenv->env));
}

int __rep_get_nsites(dbenv, n)
DB_ENV *dbenv;
uint32_t *n;
{
    return (__db_norep(dbenv->env));
}

int __rep_set_priority(dbenv, priority)
DB_ENV *dbenv;
uint32_t priority;
{
    return (__db_norep(dbenv->env));
}

int __rep_get_priority(dbenv, priority)
DB_ENV *dbenv;
uint32_t *priority;
{
    return (__db_norep(dbenv->env));
}

int __rep_set_timeout(dbenv, which, timeout)
DB_ENV *dbenv;
int which;
db_timeout_t timeout;
{
    return (__db_norep(dbenv->env));
}

int __rep_get_timeout(dbenv, which, timeout)
DB_ENV *dbenv;
int which;
db_timeout_t *timeout;
{
    return (__db_norep(dbenv->env));
}

int __rep_get_config(dbenv, which, onp)
DB_ENV *dbenv;
uint32_t which;
int *onp;
{
    return (__db_norep(dbenv->env));
}

int __rep_set_config(dbenv, which, on)
DB_ENV *dbenv;
uint32_t which;
int on;
{
    return (__db_norep(dbenv->env));
}

int __rep_get_limit(dbenv, gbytesp, bytesp)
DB_ENV *dbenv;
uint32_t *gbytesp, *bytesp;
{
    return (__db_norep(dbenv->env));
}

int __rep_open(env)
ENV *env;
{
    return 0;
}

int __rep_preclose(env)
ENV *env;
{
    return (__db_norep(env));
}

int __rep_process_message_pp(dbenv, control, rec, eid, ret_lsnp)
DB_ENV *dbenv;
struct db_dbt *control, *rec;
int eid;
struct db_lsn *ret_lsnp;
{
    return (__db_norep(dbenv->env));
}

int __rep_send_message(env, eid, rtype, lsnp, dbtp, logflags, repflags)
ENV *env;
int eid;
uint32_t rtype;
struct db_lsn *lsnp;
const struct db_dbt *dbtp;
uint32_t logflags, repflags;
{
    return (__db_norep(env));
}

int __rep_set_limit(dbenv, gbytes, bytes)
DB_ENV *dbenv;
uint32_t gbytes, bytes;
{
    return (__db_norep(dbenv->env));
}

int __rep_set_transport_pp(dbenv, eid, f_send)
DB_ENV *dbenv;
int eid;
int(*f_send) __P((DB_ENV *, const struct db_dbt *, const struct db_dbt *, const struct db_lsn *, int, uint32_t));
{
    return (__db_norep(dbenv->env));
}

int __rep_set_request(dbenv, min, max)
DB_ENV *dbenv;
uint32_t min, max;
{
    return (__db_norep(dbenv->env));
}

int __rep_get_request(dbenv, minp, maxp)
DB_ENV *dbenv;
uint32_t *minp, *maxp;
{
    return (__db_norep(dbenv->env));
}

int __rep_start_pp(dbenv, dbt, flags)
DB_ENV *dbenv;
struct db_dbt *dbt;
uint32_t flags;
{
    return (__db_norep(dbenv->env));
}

int __rep_stat_pp(dbenv, statp, flags)
DB_ENV *dbenv;
struct db_rep_stat **statp;
uint32_t flags;
{
    return (__db_norep(dbenv->env));
}

int __rep_stat_print_pp(dbenv, flags)
DB_ENV *dbenv;
uint32_t flags;
{
    return (__db_norep(dbenv->env));
}

int __rep_stat_print(env, flags)
ENV *env;
uint32_t flags;
{
    return (__db_norep(env));
}

int __rep_sync(dbenv, flags)
DB_ENV *dbenv;
uint32_t flags;
{
    return (__db_norep(dbenv->env));
}

int __rep_txn_applied(env, ip, commit_info, timeout)
ENV *env;
DB_THREAD_INFO *ip;
DB_COMMIT_INFO *commit_info;
db_timeout_t timeout;
{
    return (__db_norep(env));
}
#endif /* !HAVE_REPLICATION */
