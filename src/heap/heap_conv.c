#include "dbinc/db_dbt.h"
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_swap.h"
#include "dbinc/heap.h"

/*
 *	Convert host-specific page layout from the host-independent format
 *	stored on disk.
 */
int __heap_pgin(struct db *dbp, db_pgno_t pg, void *pp, struct db_dbt * cookie)
{

    DB_PGINFO *pginfo = (DB_PGINFO *)cookie->data;
    if (!f_isset(pginfo->flags, DB_AM_SWAP))
        return 0;

    PAGE *h = pp;
    return (page_get_type(h) == P_HEAPMETA ? __heap_mswap(pp)
                                  : __db_byteswap(dbp, pg, pp, pginfo->db_pagesize, 1));
}

/*
 *	Convert host-specific page layout from the host-independent format
 *	stored on disk.
 */
int __heap_pgout(struct db *dbp, db_pgno_t pg, void *pp, struct db_dbt * cookie)
{

    DB_PGINFO *pginfo = (DB_PGINFO *)cookie->data;
    if (!f_isset(pginfo->flags, DB_AM_SWAP))
        return 0;

    PAGE *h = pp;
    return (page_get_type(h) == P_HEAPMETA ? __heap_mswap(pp)
                                  : __db_byteswap(dbp, pg, pp, pginfo->db_pagesize, 0));
}

/*
 *	Swap the bytes on the heap metadata page.
 */
int __heap_mswap(PAGE * pg)
{

    __db_metaswap(pg);
    uint8_t *p = (uint8_t *)pg + sizeof(DBMETA);

    SWAP32(p);                  /* curregion */
    SWAP32(p);                  /* nregions */
    SWAP32(p);                  /* gbytes */
    SWAP32(p);                  /* bytes */
    SWAP32(p);                  /* region_size */
    p += 92 * sizeof(uint32_t); /* unused */
    SWAP32(p);                  /* crypto_magic */

    return 0;
}
