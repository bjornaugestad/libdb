#include "dbinc/db_dbt.h"
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef HAVE_REPLICATION_THREADS
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_repmgr_site.h"

/*
 * If the library wasn't compiled with replication support, various routines
 * aren't available.  Stub them here, returning an appropriate error.
 */

/*
 *	Error when a Berkeley struct db build doesn't include replication mgr support.
 */
static int __db_norepmgr(dbenv)
DB_ENV *dbenv;
{
    __db_errx(dbenv->env,
              DB_STR("3628", "library build did not include support for the Replication Manager"));
    return DB_OPNOTSUP;
}

int __repmgr_close(env)
ENV *env;
{
    return 0;
}

int __repmgr_get_ack_policy(dbenv, policy)
DB_ENV *dbenv;
int *policy;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_set_ack_policy(dbenv, policy)
DB_ENV *dbenv;
int policy;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_site(dbenv, host, port, dbsitep, flags)
DB_ENV *dbenv;
const char *host;
unsigned int port;
DB_SITE **dbsitep;
uint32_t flags;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_site_by_eid(dbenv, eid, dbsitep)
DB_ENV *dbenv;
int eid;
DB_SITE **dbsitep;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_local_site(dbenv, dbsitep)
DB_ENV *dbenv;
DB_SITE **dbsitep;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_site_list(dbenv, countp, listp)
DB_ENV *dbenv;
unsigned int *countp;
struct db_repmgr_site **listp;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_start(dbenv, nthreads, flags)
DB_ENV *dbenv;
int nthreads;
uint32_t flags;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_stat_pp(dbenv, statp, flags)
DB_ENV *dbenv;
struct db_repmgr_stat **statp;
uint32_t flags;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_stat_print_pp(dbenv, flags)
DB_ENV *dbenv;
uint32_t flags;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_handle_event(env, event, info)
ENV *env;
uint32_t event;
void *info;
{

    /*
     * It's not an error for this function to be called.  Replication calls
     * this to let repmgr handle events.  If repmgr isn't part of the build,
     * all replication events should be forwarded to the application.
     */
    return DB_EVENT_NOT_HANDLED;
}

int __repmgr_channel(dbenv, eid, dbchannelp, flags)
DB_ENV *dbenv;
int eid;
DB_CHANNEL **dbchannelp;
uint32_t flags;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_set_msg_dispatch(dbenv, dispatch, flags)
DB_ENV *dbenv;
void(*dispatch) __P((DB_ENV *, DB_CHANNEL *, struct db_dbt *, uint32_t, uint32_t));
uint32_t flags;
{
    return (__db_norepmgr(dbenv));
}

int __repmgr_init_recover(env, dtabp)
ENV *env;
DB_DISTAB *dtabp;
{
    return 0;
}
#endif /* !HAVE_REPLICATION_THREADS */
