/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_QUEUE_STAT_H
#define DB_QUEUE_STAT_H

#include <stdint.h>

/* Queue statistics structure. */
struct db_queue_stat { /* SHARED */
    uint32_t qs_magic;		/* Magic number. */
    uint32_t qs_version;		/* Version number. */
    uint32_t qs_metaflags;		/* Metadata flags. */
    uint32_t qs_nkeys;		/* Number of unique keys. */
    uint32_t qs_ndata;		/* Number of data items. */
    uint32_t qs_pagesize;		/* Page size. */
    uint32_t qs_extentsize;	/* Pages per extent. */
    uint32_t qs_pages;		/* Data pages. */
    uint32_t qs_re_len;		/* Fixed-length record length. */
    uint32_t qs_re_pad;		/* Fixed-length record pad. */
    uint32_t qs_pgfree;		/* Bytes free in data pages. */
    uint32_t qs_first_recno;	/* First not deleted record. */
    uint32_t qs_cur_recno;		/* Next available record number. */
};

#endif
