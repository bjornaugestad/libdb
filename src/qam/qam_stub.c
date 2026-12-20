#include "dbinc/db_dbt.h"
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef HAVE_QUEUE
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/qam.h"

/*
 * If the library wasn't compiled with the Queue access method, various
 * routines aren't available.  Stub them here, returning an appropriate
 * error.
 */

/*
 *	Error when a Berkeley struct db build doesn't include the access method.
 */
int __db_no_queue_am(env)
ENV *env;
{
    __db_errx(env,
              DB_STR("1145", "library build did not include support for the Queue access method"));
    return DB_OPNOTSUP;
}

int __db_prqueue(dbp, flags)
struct db *dbp;
uint32_t flags;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_31_qammeta(dbp, real_name, buf)
struct db *dbp;
char *real_name;
uint8_t *buf;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_32_qammeta(dbp, real_name, buf)
struct db *dbp;
char *real_name;
uint8_t *buf;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_append(dbc, key, data)
DBC *dbc;
struct db_dbt *key, *data;
{
    return (__db_no_queue_am(dbc->env));
}

int __qamc_dup(orig_dbc, new_dbc)
DBC *orig_dbc, *new_dbc;
{
    return (__db_no_queue_am(orig_dbc->env));
}

int __qamc_init(dbc)
DBC *dbc;
{
    return (__db_no_queue_am(dbc->env));
}

int __qam_db_close(dbp, flags)
struct db *dbp;
uint32_t flags;
{
    return 0;
}

int __qam_db_create(dbp)
struct db *dbp;
{
    return 0;
}

int __qam_extent_names(env, name, namelistp)
ENV *env;
char *name;
char ***namelistp;
{
    return (__db_no_queue_am(env));
}

int __qam_gen_filelist(dbp, ip, filelistp)
struct db *dbp;
DB_THREAD_INFO *ip;
QUEUE_FILELIST **filelistp;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_init_print(env, dtabp)
ENV *env;
DB_DISTAB *dtabp;
{
    return 0;
}

int __qam_init_recover(env, dtabp)
ENV *env;
DB_DISTAB *dtabp;
{
    return 0;
}

int __qam_metachk(dbp, name, qmeta)
struct db *dbp;
const char *name;
QMETA *qmeta;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_mswap(env, pg)
ENV *env;
PAGE *pg;
{
    return (__db_no_queue_am(env));
}

int __qam_new_file(dbp, ip, txn, fhp, name)
struct db *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
DB_FH *fhp;
const char *name;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_open(dbp, ip, txn, name, base_pgno, mode, flags)
struct db *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
const char *name;
db_pgno_t base_pgno;
int mode;
uint32_t flags;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_pgin_out(env, pg, pp, cookie)
ENV *env;
db_pgno_t pg;
void *pp;
struct db_dbt *cookie;
{
    return (__db_no_queue_am(env));
}

int __qam_salvage(dbp, vdp, pgno, h, handle, callback, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
db_pgno_t pgno;
PAGE *h;
void *handle;
int (*callback)(void *, const void *);
uint32_t flags;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_set_ext_data(dbp, name)
struct db *dbp;
const char *name;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_stat(dbc, spp, flags)
DBC *dbc;
void *spp;
uint32_t flags;
{
    return (__db_no_queue_am(dbc->env));
}

int __qam_stat_print(dbc, flags)
DBC *dbc;
uint32_t flags;
{
    return (__db_no_queue_am(dbc->env));
}

int __qam_sync(dbp)
struct db *dbp;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_truncate(dbc, countp)
DBC *dbc;
uint32_t *countp;
{
    return (__db_no_queue_am(dbc->env));
}

int __qam_vrfy_data(dbp, vdp, h, pgno, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
QPAGE *h;
db_pgno_t pgno;
uint32_t flags;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_vrfy_meta(dbp, vdp, meta, pgno, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
QMETA *meta;
db_pgno_t pgno;
uint32_t flags;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_vrfy_structure(dbp, vdp, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
uint32_t flags;
{
    return (__db_no_queue_am(dbp->env));
}

int __qam_vrfy_walkqueue(dbp, vdp, handle, callback, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
void *handle;
int (*callback)(void *, const void *);
uint32_t flags;
{
    return (__db_no_queue_am(dbp->env));
}
#endif /* !HAVE_QUEUE */
