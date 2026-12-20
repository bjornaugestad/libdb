#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1998, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/lock.h"

/*
 *	Free a database.
 */
int __bam_reclaim(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, uint32_t flags)
{
    DBC *dbc;
    struct db_lock meta_lock;
    int ret, t_ret;

    /* Acquire a cursor. */
    ret = __db_cursor(dbp, ip, txn, &dbc, 0);
    if (ret != 0)
        return ret;

    /* Write lock the metapage for deallocations. */
    if ((ret = __db_lget(dbc, 0, PGNO_BASE_MD, DB_LOCK_WRITE, 0, &meta_lock)) != 0)
        goto err;

    /* Avoid locking every page, we have the handle locked exclusive. */
    f_set(&dbc->flags, DBC_DONTLOCK);

    /* Walk the tree, freeing pages. */
    ret = __bam_traverse(dbc, DB_LOCK_WRITE, PGNO_INVALID, __db_reclaim_callback, &flags);

    if ((t_ret = __TLPUT(dbc, meta_lock)) != 0 && ret == 0)
        ret = t_ret;

    /* Discard the cursor. */
err:
    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Truncate a database.
 */
int __bam_truncate(DBC *dbc, uint32_t *countp)
{
    uint32_t count;
    int ret;

#ifdef HAVE_COMPRESSION

    uint32_t comp_count = 0;
    if (DB_IS_COMPRESSED(dbc->dbp) && (ret = __bam_compress_count(dbc, NULL, &comp_count)) != 0)
        return ret;
#endif

    count = 0;

    /* Walk the tree, freeing pages. */
    ret = __bam_traverse(dbc, DB_LOCK_WRITE, PGNO_INVALID, __db_truncate_callback, &count);

#ifdef HAVE_COMPRESSION
    if (DB_IS_COMPRESSED(dbc->dbp)) {
        if (countp != NULL)
            *countp = comp_count;
    } else
#endif
        if (countp != NULL)
        *countp = count;

    return ret;
}
