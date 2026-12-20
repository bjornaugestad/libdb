/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_BTREE_STAT_H
#define DB_BTREE_STAT_H

#include <stdint.h>

/* Btree/Recno statistics structure. */
struct db_btree_stat { /* SHARED */
    uint32_t bt_magic;		/* Magic number. */
    uint32_t bt_version;		/* Version number. */
    uint32_t bt_metaflags;		/* Metadata flags. */
    uint32_t bt_nkeys;		/* Number of unique keys. */
    uint32_t bt_ndata;		/* Number of data items. */
    uint32_t bt_pagecnt;		/* Page count. */
    uint32_t bt_pagesize;		/* Page size. */
    uint32_t bt_minkey;		/* Minkey value. */
    uint32_t bt_re_len;		/* Fixed-length record length. */
    uint32_t bt_re_pad;		/* Fixed-length record pad. */
    uint32_t bt_levels;		/* Tree levels. */
    uint32_t bt_int_pg;		/* Internal pages. */
    uint32_t bt_leaf_pg;		/* Leaf pages. */
    uint32_t bt_dup_pg;		/* Duplicate pages. */
    uint32_t bt_over_pg;		/* Overflow pages. */
    uint32_t bt_empty_pg;		/* Empty pages. */
    uint32_t bt_free;		/* Pages on the free list. */
    uintmax_t bt_int_pgfree;	/* Bytes free in internal pages. */
    uintmax_t bt_leaf_pgfree;	/* Bytes free in leaf pages. */
    uintmax_t bt_dup_pgfree;	/* Bytes free in duplicate pages. */
    uintmax_t bt_over_pgfree;	/* Bytes free in overflow pages. */
};

#endif
