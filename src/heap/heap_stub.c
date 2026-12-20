#include "dbinc/db_dbt.h"
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id:
 */

#ifndef HAVE_HEAP
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/heap.h"

/*
 * If the library wasn't compiled with the Heap access method, various
 * routines aren't available.  Stub them here, returning an appropriate
 * error.
 */

/*
 *	Error when a Berkeley struct db build doesn't include the access method.
 */
int __db_no_heap_am(env)
ENV *env;
{
    __db_errx(env, "library build did not include support for the Heap access method");
    return DB_OPNOTSUP;
}

int __heap_db_create(dbp)
struct db *dbp;
{
    return 0;
}

int __heap_db_close(dbp)
struct db *dbp;
{
    return 0;
}

int __heap_get_heapsize(dbp, gbytes, bytes)
struct db *dbp;
uint32_t *gbytes, *bytes;
{
    return (__db_no_heap_am(dbp->env));
}

int __heapc_dup(orig_dbc, new_dbc)
DBC *orig_dbc, *new_dbc;
{
    return (__db_no_heap_am(orig_dbc->env));
}

int __heapc_gsplit(dbc, dbt, bpp, bpsz)
DBC *dbc;
struct db_dbt *dbt;
void **bpp;
uint32_t *bpsz;
{
    return (__db_no_heap_am(dbc->env));
}

int __heap_append(dbc, key, data)
DBC *dbc;
struct db_dbt *key, *data;
{
    return (__db_no_heap_am(dbc->env));
}

int __heap_backup(dbenv, dbp, ip, fp, handle, flags)
DB_ENV *dbenv;
struct db *dbp;
DB_THREAD_INFO *ip;
DB_FH *fp;
void *handle;
uint32_t flags;
{
    return (__db_no_heap_am(dbenv->env));
}

int __heapc_init(dbc)
DBC *dbc;
{
    return (__db_no_heap_am(dbc->env));
}

int __heap_init_print(env, dtabp)
ENV *env;
DB_DISTAB *dtabp;
{
    return 0;
}

int __heap_init_recover(env, dtabp)
ENV *env;
DB_DISTAB *dtabp;
{
    return 0;
}

int __heap_meta2pgset(vdp, heapmeta, pgset)
VRFY_DBINFO *vdp;
HEAPMETA *heapmeta;
struct db *pgset;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_metachk(dbp, name, hm)
struct db *dbp;
const char *name;
HEAPMETA *hm;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_new_file(dbp, ip, txn, fhp, name)
struct db *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
DB_FH *fhp;
const char *name;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_open(dbp, ip, txn, name, base_pgno, flags)
struct db *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
const char *name;
db_pgno_t base_pgno;
uint32_t flags;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_pgin(dbp, pg, pp, cookie)
struct db *dbp;
db_pgno_t pg;
void *pp;
struct db_dbt *cookie;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_pgout(dbp, pg, pp, cookie)
struct db *dbp;
db_pgno_t pg;
void *pp;
struct db_dbt *cookie;
{
    return (__db_no_heap_am(dbp->env));
}

void __heap_print_cursor(dbc) DBC *dbc;
{
    (void)__db_no_heap_am(dbc->env);
}

int __heapc_refresh(dbc)
DBC *dbc;
{
    return (__db_no_heap_am(dbc->env));
}

int __heap_salvage(dbp, vdp, pgno, h, handle, callback, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
db_pgno_t pgno;
PAGE *h;
void *handle;
int (*callback)(void *, const void *);
uint32_t flags;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_stat(dbc, spp, flags)
DBC *dbc;
void *spp;
uint32_t flags;
{
    return (__db_no_heap_am(dbc->env));
}

int __heap_stat_print(dbc, flags)
DBC *dbc;
uint32_t flags;
{
    return (__db_no_heap_am(dbc->env));
}

int __heap_truncate(dbc, countp)
DBC *dbc;
uint32_t *countp;
{
    return (__db_no_heap_am(dbc->env));
}

int __heap_vrfy(dbp, vdbp, h, pgno, flags)
struct db *dbp;
VRFY_DBINFO *vdbp;
PAGE *h;
db_pgno_t pgno;
uint32_t flags;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_vrfy_meta(dbp, vdp, meta, pgno, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
HEAPMETA *meta;
db_pgno_t pgno;
uint32_t flags;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_vrfy_structure(dbp, vdp, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
uint32_t flags;
{
    return (__db_no_heap_am(dbp->env));
}

int __heap_exist()
{
    return 0;
}
#endif /* !HAVE_HEAP */
