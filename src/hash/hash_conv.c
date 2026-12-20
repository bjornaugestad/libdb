#include "dbinc/db_dbt.h"
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_swap.h"
#include "dbinc/hash.h"

/*
 *	Convert host-specific page layout from the host-independent format
 *	stored on disk.
 */
int __ham_pgin(struct db *dbp, db_pgno_t pg, void *pp, struct db_dbt *cookie)
{

    PAGE *h = pp;
    DB_PGINFO *pginfo = (DB_PGINFO *)cookie->data;

    /*
     * The hash access method does blind reads of pages, causing them
     * to be created.  If the type field isn't set it's one of them,
     * initialize the rest of the page and return.
     */
    if (h->type != P_HASHMETA && h->pgno == PGNO_INVALID) {
        page_init(pp, (db_indx_t)pginfo->db_pagesize, pg, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
        return 0;
    }

    if (!f_isset(pginfo->flags, DB_AM_SWAP))
        return 0;

    return (h->type == P_HASHMETA ? __ham_mswap(dbp->env, pp)
                                  : __db_byteswap(dbp, pg, pp, pginfo->db_pagesize, 1));
}

/*
 *	Convert host-specific page layout to the host-independent format
 *	stored on disk.
 */
int __ham_pgout(struct db *dbp, db_pgno_t pg, void *pp, struct db_dbt *cookie)
{

    DB_PGINFO *pginfo = (DB_PGINFO *)cookie->data;
    if (!f_isset(pginfo->flags, DB_AM_SWAP))
        return 0;

    PAGE *h = pp;
    return (h->type == P_HASHMETA ? __ham_mswap(dbp->env, pp)
                                  : __db_byteswap(dbp, pg, pp, pginfo->db_pagesize, 0));
}

/*
 *	Swap the bytes on the hash metadata page.
 */
int __ham_mswap( struct __env *env __attribute__((unused)), void *pg)
{
    int i;

    __db_metaswap(pg);
    uint8_t *p = (uint8_t *)pg + sizeof(DBMETA);

    SWAP32(p); /* max_bucket */
    SWAP32(p); /* high_mask */
    SWAP32(p); /* low_mask */
    SWAP32(p); /* ffactor */
    SWAP32(p); /* nelem */
    SWAP32(p); /* h_charkey */
    for (i = 0; i < NCACHED; ++i)
        SWAP32(p);              /* spares */
    p += 59 * sizeof(uint32_t); /* unused */
    SWAP32(p);                  /* crypto_magic */
    return 0;
}
