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

#ifndef HAVE_HASH
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/hash.h"

/*
 * If the library wasn't compiled with the Hash access method, various
 * routines aren't available.  Stub them here, returning an appropriate
 * error.
 */

/*
 *	Error when a Berkeley struct db build doesn't include the access method.
 */
int __db_no_hash_am(env)
ENV *env;
{
    __db_errx(env,
              DB_STR("1133", "library build did not include support for the Hash access method"));
    return DB_OPNOTSUP;
}

int __ham_30_hashmeta(dbp, real_name, obuf)
struct db *dbp;
char *real_name;
uint8_t *obuf;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_30_sizefix(dbp, fhp, realname, metabuf)
struct db *dbp;
DB_FH *fhp;
char *realname;
uint8_t *metabuf;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_31_hash(dbp, real_name, flags, fhp, h, dirtyp)
struct db *dbp;
char *real_name;
uint32_t flags;
DB_FH *fhp;
PAGE *h;
int *dirtyp;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_31_hashmeta(dbp, real_name, flags, fhp, h, dirtyp)
struct db *dbp;
char *real_name;
uint32_t flags;
DB_FH *fhp;
PAGE *h;
int *dirtyp;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_46_hash(dbp, real_name, flags, fhp, h, dirtyp)
struct db *dbp;
char *real_name;
uint32_t flags;
DB_FH *fhp;
PAGE *h;
int *dirtyp;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_46_hashmeta(dbp, real_name, flags, fhp, h, dirtyp)
struct db *dbp;
char *real_name;
uint32_t flags;
DB_FH *fhp;
PAGE *h;
int *dirtyp;
{
    return (__db_no_hash_am(dbp->env));
}

int __hamc_cmp(dbc, other_dbc, result)
DBC *dbc, *other_dbc;
int *result;
{
    return (__db_no_hash_am(dbc->env));
}

int __hamc_count(dbc, recnop)
DBC *dbc;
db_recno_t *recnop;
{
    return (__db_no_hash_am(dbc->env));
}

int __hamc_dup(orig_dbc, new_dbc)
DBC *orig_dbc, *new_dbc;
{
    return (__db_no_hash_am(orig_dbc->env));
}

int __hamc_init(dbc)
DBC *dbc;
{
    return (__db_no_hash_am(dbc->env));
}

int __ham_db_close(dbp)
struct db *dbp;
{
    return 0;
}

int __ham_db_create(dbp)
struct db *dbp;
{
    return 0;
}

int __ham_init_print(env, dtabp)
ENV *env;
DB_DISTAB *dtabp;
{
    return 0;
}

int __ham_init_recover(env, dtabp)
ENV *env;
DB_DISTAB *dtabp;
{
    return 0;
}

int __ham_meta2pgset(dbp, vdp, hmeta, pgset)
struct db *dbp;
VRFY_DBINFO *vdp;
HMETA *hmeta;
struct db *pgset;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_metachk(dbp, name, hashm)
struct db *dbp;
const char *name;
HMETA *hashm;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_metagroup_42_recover(env, dbtp, lsnp, op, info)
ENV *env;
struct db_dbt *dbtp;
struct db_lsn *lsnp;
db_recops op;
void *info;
{
    return (__db_no_hash_am(env));
}

int __ham_mswap(env, pg)
ENV *env;
void *pg;
{
    return (__db_no_hash_am(env));
}

int __ham_groupalloc_42_recover(env, dbtp, lsnp, op, info)
ENV *env;
struct db_dbt *dbtp;
struct db_lsn *lsnp;
db_recops op;
void *info;
{
    return (__db_no_hash_am(env));
}

int __ham_new_file(dbp, ip, txn, fhp, name)
struct db *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
DB_FH *fhp;
const char *name;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_new_subdb(mdbp, dbp, ip, txn)
struct db *mdbp, *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
{
    return (__db_no_hash_am(mdbp->env));
}

int __ham_open(dbp, ip, txn, name, base_pgno, flags)
struct db *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
const char *name;
db_pgno_t base_pgno;
uint32_t flags;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_pgin(dbp, pg, pp, cookie)
struct db *dbp;
db_pgno_t pg;
void *pp;
struct db_dbt *cookie;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_pgout(dbp, pg, pp, cookie)
struct db *dbp;
db_pgno_t pg;
void *pp;
struct db_dbt *cookie;
{
    return (__db_no_hash_am(dbp->env));
}

void __ham_print_cursor(dbc) DBC *dbc;
{
    (void)__db_no_hash_am(dbc->env);
}

int __ham_quick_delete(dbc)
DBC *dbc;
{
    return (__db_no_hash_am(dbc->env));
}

int __ham_reclaim(dbp, ip, txn, flags)
struct db *dbp;
DB_THREAD_INFO *ip;
DB_TXN *txn;
uint32_t flags;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_salvage(dbp, vdp, pgno, h, handle, callback, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
db_pgno_t pgno;
PAGE *h;
void *handle;
int (*callback)(void *, const void *);
uint32_t flags;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_stat(dbc, spp, flags)
DBC *dbc;
void *spp;
uint32_t flags;
{
    return (__db_no_hash_am(dbc->env));
}

int __ham_stat_print(dbc, flags)
DBC *dbc;
uint32_t flags;
{
    return (__db_no_hash_am(dbc->env));
}

int __ham_truncate(dbc, countp)
DBC *dbc;
uint32_t *countp;
{
    return (__db_no_hash_am(dbc->env));
}

int __ham_vrfy(dbp, vdp, h, pgno, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
PAGE *h;
db_pgno_t pgno;
uint32_t flags;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_vrfy_hashing(dbc, nentries, m, thisbucket, pgno, flags, hfunc)
DBC *dbc;
uint32_t nentries;
HMETA *m;
uint32_t thisbucket;
db_pgno_t pgno;
uint32_t flags;
uint32_t (*hfunc)(struct db *, const void *, uint32_t);
{
    return (__db_no_hash_am(dbc->dbp->env));
}

int __ham_vrfy_meta(dbp, vdp, m, pgno, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
HMETA *m;
db_pgno_t pgno;
uint32_t flags;
{
    return (__db_no_hash_am(dbp->env));
}

int __ham_vrfy_structure(dbp, vdp, meta_pgno, flags)
struct db *dbp;
VRFY_DBINFO *vdp;
db_pgno_t meta_pgno;
uint32_t flags;
{
    return (__db_no_hash_am(dbp->env));
}
#endif /* !HAVE_HASH */
