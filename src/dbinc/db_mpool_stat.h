/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_MPOOL_STAT_H
#define DB_MPOOL_STAT_H

#include <stddef.h>
#include <stdint.h>

#include "dbinc/db_types.h"

/* Mpool statistics structure. */
struct db_mpool_stat { /* SHARED */
    uint32_t st_gbytes;		/* Total cache size: GB. */
    uint32_t st_bytes;		/* Total cache size: B. */
    uint32_t st_ncache;		/* Number of cache regions. */
    uint32_t st_max_ncache;	/* Maximum number of regions. */
    size_t st_mmapsize;		/* Maximum file size for mmap. */
    int32_t st_maxopenfd;		/* Maximum number of open fd's. */
    int32_t st_maxwrite;		/* Maximum buffers to write. */
    db_timeout_t st_maxwrite_sleep;	/* Sleep after writing max buffers. */
    uint32_t st_pages;		/* Total number of pages. */
#ifndef __TEST_DB_NO_STATISTICS
    uint32_t st_map;		/* Pages from mapped files. */
    uintmax_t st_cache_hit;	/* Pages found in the cache. */
    uintmax_t st_cache_miss;	/* Pages not found in the cache. */
    uintmax_t st_page_create;	/* Pages created in the cache. */
    uintmax_t st_page_in;		/* Pages read in. */
    uintmax_t st_page_out;		/* Pages written out. */
    uintmax_t st_ro_evict;		/* Clean pages forced from the cache. */
    uintmax_t st_rw_evict;		/* Dirty pages forced from the cache. */
    uintmax_t st_page_trickle;	/* Pages written by memp_trickle. */
    uint32_t st_page_clean;	/* Clean pages. */
    uint32_t st_page_dirty;	/* Dirty pages. */
    uint32_t st_hash_buckets;	/* Number of hash buckets. */
    uint32_t st_hash_mutexes;	/* Number of hash bucket mutexes. */
    uint32_t st_pagesize;		/* Assumed page size. */
    uint32_t st_hash_searches;	/* Total hash chain searches. */
    uint32_t st_hash_longest;	/* Longest hash chain searched. */
    uintmax_t st_hash_examined;	/* Total hash entries searched. */
    uintmax_t st_hash_nowait;	/* Hash lock granted with nowait. */
    uintmax_t st_hash_wait;		/* Hash lock granted after wait. */
    uintmax_t st_hash_max_nowait;	/* Max hash lock granted with nowait. */
    uintmax_t st_hash_max_wait;	/* Max hash lock granted after wait. */
    uintmax_t st_region_nowait;	/* Region lock granted with nowait. */
    uintmax_t st_region_wait;	/* Region lock granted after wait. */
    uintmax_t st_mvcc_frozen;	/* Buffers frozen. */
    uintmax_t st_mvcc_thawed;	/* Buffers thawed. */
    uintmax_t st_mvcc_freed;	/* Frozen buffers freed. */
    uintmax_t st_alloc;		/* Number of page allocations. */
    uintmax_t st_alloc_buckets;	/* Buckets checked during allocation. */
    uintmax_t st_alloc_max_buckets;/* Max checked during allocation. */
    uintmax_t st_alloc_pages;	/* Pages checked during allocation. */
    uintmax_t st_alloc_max_pages;	/* Max checked during allocation. */
    uintmax_t st_io_wait;		/* Thread waited on buffer I/O. */
    uintmax_t st_sync_interrupted;	/* Number of times sync interrupted. */
    roff_t	  st_regsize;		/* Region size. */
    roff_t	  st_regmax;		/* Region max. */
#endif
};

#endif
