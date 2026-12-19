#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2000, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Compute if we have enough cache.
 */
int __db_util_cache(struct __db *dbp, uint32_t *cachep, int *resizep)
{
    uint32_t pgsize;
    int ret;

    /* Get the current page size. */
    ret = dbp->get_pagesize(dbp, &pgsize);
    if (ret != 0)
        return ret;

    /*
     * The current cache size is in cachep.  If it's insufficient, set the
     * the memory referenced by resizep to 1 and set cachep to the minimum
     * size needed.
     *
     * Make sure our current cache is big enough.  We want at least
     * DB_MINPAGECACHE pages in the cache.
     */
    if ((*cachep / pgsize) < DB_MINPAGECACHE) {
        *resizep = 1;
        *cachep = pgsize * DB_MINPAGECACHE;
    } else
        *resizep = 0;

    return 0;
}
