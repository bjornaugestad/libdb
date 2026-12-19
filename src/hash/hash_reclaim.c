#include <stddef.h>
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
#include "dbinc/hash.h"

/*
 *	Reclaim the pages from a subdatabase and return them to the
 * parent free list.  For now, we link each freed page on the list
 * separately.  If people really store hash databases in subdatabases
 * and do a lot of creates and deletes, this is going to be a problem,
 * because hash needs chunks of contiguous storage.  We may eventually
 * need to go to a model where we maintain the free list with chunks of
 * contiguous pages as well.
 */
int __ham_reclaim(struct __db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, uint32_t flags)
{
    DBC *dbc;
    int ret;

    /* Open up a cursor that we'll use for traversing. */
    ret = __db_cursor(dbp, ip, txn, &dbc, 0);
    if (ret != 0)
        return ret;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    ret = __ham_get_meta(dbc);
    if (ret != 0)
        goto err;

    /* Write lock the metapage for deallocations. */
    ret = __ham_dirty_meta(dbc, 0);
    if (ret != 0)
        goto err;

    /* Avoid locking every page, we have the handle locked exclusive. */
    f_set(&dbc->flags, DBC_DONTLOCK);

    ret = __ham_traverse(dbc, DB_LOCK_WRITE, __db_reclaim_callback, &flags, 1);
    if (ret != 0)
        goto err;
    ret = __dbc_close(dbc);
    if (ret != 0)
        goto err;
    ret = __ham_release_meta(dbc);
    if (ret != 0)
        goto err;
    return 0;

err:
    if (hcp->hdr != NULL)
        (void)__ham_release_meta(dbc);
    (void)__dbc_close(dbc);
    return ret;
}

/*
 *	Reclaim the pages from a subdatabase and return them to the
 * parent free list.
 */
int __ham_truncate(DBC *dbc, uint32_t *countp)
{
    int ret, t_ret;

    ret = __ham_get_meta(dbc);
    if (ret != 0)
        return ret;

    uint32_t count = 0;

    ret = __ham_traverse(dbc, DB_LOCK_WRITE, __db_truncate_callback, &count, 1);

    if ((t_ret = __ham_release_meta(dbc)) != 0 && ret == 0)
        ret = t_ret;

    if (countp != NULL)
        *countp = count;
    return ret;
}
