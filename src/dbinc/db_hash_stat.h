/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_HASH_STAT_H
#define DB_HASH_STAT_H

#include <stdint.h>

/* Hash statistics structure. */
struct db_hash_stat { /* SHARED */
    uint32_t hash_magic;		/* Magic number. */
    uint32_t hash_version;		/* Version number. */
    uint32_t hash_metaflags;	/* Metadata flags. */
    uint32_t hash_nkeys;		/* Number of unique keys. */
    uint32_t hash_ndata;		/* Number of data items. */
    uint32_t hash_pagecnt;		/* Page count. */
    uint32_t hash_pagesize;	/* Page size. */
    uint32_t hash_ffactor;		/* Fill factor specified at create. */
    uint32_t hash_buckets;		/* Number of hash buckets. */
    uint32_t hash_free;		/* Pages on the free list. */
    uintmax_t hash_bfree;		/* Bytes free on bucket pages. */
    uint32_t hash_bigpages;	/* Number of big key/data pages. */
    uintmax_t hash_big_bfree;	/* Bytes free on big item pages. */
    uint32_t hash_overflows;	/* Number of overflow pages. */
    uintmax_t hash_ovfl_free;	/* Bytes free on ovfl pages. */
    uint32_t hash_dup;		/* Number of dup pages. */
    uintmax_t hash_dup_free;	/* Bytes free on duplicate pages. */
};

#endif
