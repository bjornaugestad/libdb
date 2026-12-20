/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_COMPACT_H
#define DB_COMPACT_H

#include <stdint.h>

#include "dbinc/db_types.h"

struct db_compact {
    /* Input Parameters. */
    uint32_t	compact_fillpercent;	/* Desired fillfactor: 1-100 */
    db_timeout_t	compact_timeout;	/* Lock timeout. */
    uint32_t	compact_pages;		/* Max pages to process. */
    /* Output Stats. */
    uint32_t	compact_empty_buckets;	/* Empty hash buckets found. */
    uint32_t	compact_pages_free;	/* Number of pages freed. */
    uint32_t	compact_pages_examine;	/* Number of pages examine. */
    uint32_t	compact_levels;		/* Number of levels removed. */
    uint32_t	compact_deadlock;	/* Number of deadlocks. */
    db_pgno_t	compact_pages_truncated; /* Pages truncated to OS. */
    /* Internal. */
    db_pgno_t	compact_truncate;	/* Exchange pages above here. */
};

#if defined(__cplusplus)
extern "C" {
#endif

void compact_truncate(struct db_compact *c_data);

#if defined(__cplusplus)
}
#endif

#endif
