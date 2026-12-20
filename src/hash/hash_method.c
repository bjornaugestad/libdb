#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/hash.h"

static int __ham_set_h_ffactor(struct db *, uint32_t);
static int __ham_get_h_hash(struct db *, uint32_t (**)(struct db *, const void *, uint32_t));
static int __ham_set_h_hash(struct db *, uint32_t (*)(struct db *, const void *, uint32_t));
static int __ham_set_h_nelem(struct db *, uint32_t);

static int __ham_get_h_compare(struct db *, int (**)(struct db *, const struct db_dbt *, const struct db_dbt *));

/*
 *	Hash specific initialization of the struct db structure.
 */
int __ham_db_create(struct db *dbp)
{
    int ret;

    ret = __os_malloc(dbp->env, sizeof(HASH), &dbp->h_internal);
    if (ret != 0)
        return ret;

    HASH *hashp = dbp->h_internal;

    hashp->h_nelem = 0; /* Defaults. */
    hashp->h_ffactor = 0;
    hashp->h_hash = NULL;
    hashp->h_compare = NULL;

    dbp->get_h_ffactor = __ham_get_h_ffactor;
    dbp->set_h_ffactor = __ham_set_h_ffactor;
    dbp->get_h_hash = __ham_get_h_hash;
    dbp->set_h_hash = __ham_set_h_hash;
    dbp->get_h_compare = __ham_get_h_compare;
    dbp->set_h_compare = __ham_set_h_compare;
    dbp->get_h_nelem = __ham_get_h_nelem;
    dbp->set_h_nelem = __ham_set_h_nelem;

    return 0;
}

int __ham_db_close(struct db *dbp)
{
    if (dbp->h_internal == NULL)
        return 0;
    free(dbp->h_internal);
    dbp->h_internal = NULL;
    return 0;
}

int __ham_get_h_ffactor(struct db *dbp, uint32_t *h_ffactorp)
{

    HASH *hashp = dbp->h_internal;
    *h_ffactorp = hashp->h_ffactor;
    return 0;
}

/*
 *	Set the fill factor.
 */
static int __ham_set_h_ffactor(struct db *dbp, uint32_t h_ffactor)
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_h_ffactor");
    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    HASH *hashp = dbp->h_internal;
    hashp->h_ffactor = h_ffactor;
    return 0;
}

/*
 *	Get the hash function.
 */
static int __ham_get_h_hash(struct db *dbp, uint32_t (**funcp)(struct db *, const void *, uint32_t))
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    HASH *hashp = dbp->h_internal;
    if (funcp != NULL)
        *funcp = hashp->h_hash;
    return 0;
}

/*
 *	Set the hash function.
 */
static int __ham_set_h_hash(struct db *dbp, uint32_t (*func)(struct db *, const void *, uint32_t))
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_h_hash");
    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    HASH *hashp = dbp->h_internal;
    hashp->h_hash = func;
    return 0;
}

/*
 *	Get the comparison function.
 */
static int __ham_get_h_compare(struct db *dbp, int (**funcp)(struct db *, const struct db_dbt *, const struct db_dbt *))
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    HASH *t = dbp->h_internal;
    if (funcp != NULL)
        *funcp = t->h_compare;

    return 0;
}

/*
 *	Set the comparison function.
 */
int __ham_set_h_compare(struct db *dbp, int (*func)(struct db *, const struct db_dbt *, const struct db_dbt *))
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_h_compare");
    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    HASH *t = dbp->h_internal;

    t->h_compare = func;

    return 0;
}

int __ham_get_h_nelem(struct db *dbp, uint32_t *h_nelemp)
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    HASH *hashp = dbp->h_internal;
    *h_nelemp = hashp->h_nelem;
    return 0;
}

/*
 *	Set the table size.
 */
static int __ham_set_h_nelem(struct db *dbp, uint32_t h_nelem)
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_h_nelem");
    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    HASH *hashp = dbp->h_internal;
    hashp->h_nelem = h_nelem;
    return 0;
}

/*
 *	Copy the configuration of one struct db handle to another.
 */
void __ham_copy_config(struct db *src, struct db *dst, uint32_t nparts)
{

    HASH *s = src->h_internal;
    HASH *d = dst->h_internal;

    d->h_ffactor = s->h_ffactor;
    d->h_nelem = s->h_nelem / nparts;
    d->h_hash = s->h_hash;
    d->h_compare = s->h_compare;
}
