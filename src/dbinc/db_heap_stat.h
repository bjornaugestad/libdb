/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_HEAP_STAT_H
#define DB_HEAP_STAT_H

#include <stdint.h>

/* Heap statistics structure. */
struct db_heap_stat { /* SHARED */
    uint32_t heap_magic;		/* Magic number. */
    uint32_t heap_version;		/* Version number. */
    uint32_t heap_metaflags;	/* Metadata flags. */
    uint32_t heap_nrecs;		/* Number of records. */
    uint32_t heap_pagecnt;		/* Page count. */
    uint32_t heap_pagesize;	/* Page size. */
    uint32_t heap_nregions;	/* Number of regions. */
    uint32_t heap_regionsize;	/* Number of pages in a region. */
};

#endif
