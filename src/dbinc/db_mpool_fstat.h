/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_MPOOL_FSTAT_H
#define DB_MPOOL_FSTAT_H

#include <stdint.h>

/*
 * Mpool file statistics structure.
 * The first fields in this structure must mirror the __db_mpool_fstat_int
 * structure, since content is mem copied between the two.
 */
struct db_mpool_fstat {
    uint32_t st_pagesize;		/* Page size. */
#ifndef __TEST_DB_NO_STATISTICS
    uint32_t st_map;		/* Pages from mapped files. */
    uintmax_t st_cache_hit;	/* Pages found in the cache. */
    uintmax_t st_cache_miss;	/* Pages not found in the cache. */
    uintmax_t st_page_create;	/* Pages created in the cache. */
    uintmax_t st_page_in;		/* Pages read in. */
    uintmax_t st_page_out;		/* Pages written out. */
    uintmax_t st_backup_spins;	/* Number of spins during a copy. */
#endif
    char *file_name;	/* File name. */
};

#endif
