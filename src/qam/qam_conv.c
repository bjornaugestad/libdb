#include "dbinc/db_dbt.h"
#include <stdint.h>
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
#include "dbinc/db_swap.h"
#include "dbinc/db_am.h"
#include "dbinc/qam.h"

/*
 *	Swap the bytes on the queue metadata page.
 */
int __qam_mswap(struct __env *env __attribute__((unused)), PAGE *pg)
{


    __db_metaswap(pg);
    uint8_t *p = (uint8_t *)pg + sizeof(DBMETA);

    SWAP32(p);                  /* first_recno */
    SWAP32(p);                  /* cur_recno */
    SWAP32(p);                  /* re_len */
    SWAP32(p);                  /* re_pad */
    SWAP32(p);                  /* rec_page */
    SWAP32(p);                  /* page_ext */
    p += 91 * sizeof(uint32_t); /* unused */
    SWAP32(p);                  /* crypto_magic */

    return 0;
}

/*
 *	Convert host-specific page layout to/from the host-independent format
 *	stored on disk.
 *  We only need to fix up a few fields in the header
 */
int __qam_pgin_out(struct __env *env, db_pgno_t pg __attribute__((unused)), void *pp, struct db_dbt *cookie)
{

    DB_PGINFO *pginfo = (DB_PGINFO *)cookie->data;
    if (!f_isset(pginfo->flags, DB_AM_SWAP))
        return 0;

    QPAGE *h = pp;
    if (h->type == P_QAMMETA)
        return (__qam_mswap(env, pp));

    M_32_SWAP(h->lsn.file);
    M_32_SWAP(h->lsn.offset);
    M_32_SWAP(h->pgno);

    return 0;
}
