#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/heap.h"

/*
 *	Heap specific initialization of the struct __db structure.
 */
int __heap_db_create(struct __db *dbp)
{
    HEAP *h;
    int ret;

    h = calloc(1, sizeof(HEAP));
    ret = 0;
    if (h == NULL) {
        ret = errno;
        __db_err(dbp->env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(HEAP)));
        return ret;
    }
    dbp->heap_internal = h;
    h->region_size = 0;

    dbp->get_heapsize = __heap_get_heapsize;
    dbp->get_heap_regionsize = __heap_get_heap_regionsize;
    dbp->set_heapsize = __heap_set_heapsize;
    dbp->set_heap_regionsize = __heap_set_heap_regionsize;

    return 0;
}

/*
 *      Heap specific discard of the struct __db structure.
 */
int __heap_db_close(struct __db *dbp)
{
    HEAP *h;

    if ((h = dbp->heap_internal) == NULL)
        return 0;

    free(h);
    dbp->heap_internal = NULL;

    return 0;
}

/*
 *	Get the initial size of the heap.
 */
int __heap_get_heapsize(struct __db *dbp, uint32_t *gbytes, uint32_t *bytes)
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_HEAP);

    HEAP *h = dbp->heap_internal;
    *gbytes = h->gbytes;
    *bytes = h->bytes;

    return 0;
}

/*
 *	Get the region size of the heap.
 */
int __heap_get_heap_regionsize(struct __db *dbp, uint32_t *npages)
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_HEAP);

    HEAP *h = dbp->heap_internal;
    *npages = h->region_size;

    return 0;
}

/*
 *	Set the initial size of the heap.
 */
int __heap_set_heapsize(struct __db *dbp, uint32_t gbytes, uint32_t bytes, uint32_t flags __attribute__((unused)))
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct __db->set_heapsize");
    DB_ILLEGAL_METHOD(dbp, DB_OK_HEAP);

    HEAP *h = dbp->heap_internal;
    h->gbytes = gbytes;
    h->bytes = bytes;

    return 0;
}

/*
 *	Set the region size of the heap.
 */
int __heap_set_heap_regionsize(struct __db *dbp, uint32_t npages)
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct __db->set_heap_regionsize");
    DB_ILLEGAL_METHOD(dbp, DB_OK_HEAP);

    if (npages == 0) {
        __db_errx(dbp->env, DB_STR("1168", "region size may not be 0"));
        return EINVAL;
    }

    HEAP *h = dbp->heap_internal;
    h->region_size = npages;

    return 0;
}

/*
 *	Test to see if heap exists or not, used in Perl interface
 */
int __heap_exist(void)
{
    return 1;
}
