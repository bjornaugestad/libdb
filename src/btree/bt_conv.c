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
#include "dbinc/btree.h"

/*
 *	Convert host-specific page layout from the host-independent format
 *	stored on disk.
 */
int __bam_pgin(struct db *dbp, db_pgno_t pg, void *pp, struct db_dbt *cookie)
{

    DB_PGINFO *pginfo = (DB_PGINFO *)cookie->data;
    if (!f_isset(pginfo->flags, DB_AM_SWAP))
        return 0;

    PAGE *h = pp;
    return (page_get_type(h) == P_BTREEMETA ? __bam_mswap(dbp->env, pp)
                                   : __db_byteswap(dbp, pg, pp, pginfo->db_pagesize, 1));
}

/*
 *	Convert host-specific page layout to the host-independent format
 *	stored on disk.
 */
int __bam_pgout(struct db *dbp, db_pgno_t pg, void *pp, struct db_dbt *cookie)
{

    DB_PGINFO *pginfo = (DB_PGINFO *)cookie->data;
    if (!f_isset(pginfo->flags, DB_AM_SWAP))
        return 0;

    PAGE *h = pp;
    return (page_get_type(h) == P_BTREEMETA ? __bam_mswap(dbp->env, pp)
                                   : __db_byteswap(dbp, pg, pp, pginfo->db_pagesize, 0));
}

/*
 *	Swap the bytes on the btree metadata page.
 */
int __bam_mswap(struct __env *env __attribute__((unused)), PAGE *pg)
{

    __db_metaswap(pg);
    uint8_t *p = (uint8_t *)pg + sizeof(DBMETA);

    p += sizeof(uint32_t);      /* unused */
    SWAP32(p);                  /* minkey */
    SWAP32(p);                  /* re_len */
    SWAP32(p);                  /* re_pad */
    SWAP32(p);                  /* root */
    p += 92 * sizeof(uint32_t); /* unused */
    SWAP32(p);                  /* crypto_magic */

    return 0;
}
