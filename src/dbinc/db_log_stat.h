/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOG_STAT_H
#define DB_LOG_STAT_H

#include <stdint.h>

#include "dbinc/db_types.h"

/* Log statistics structure. */
struct db_log_stat { /* SHARED */
    uint32_t st_magic;		/* Log file magic number. */
    uint32_t st_version;		/* Log file version number. */
    int32_t   st_mode;		/* Log file permissions mode. */
    uint32_t st_lg_bsize;		/* Log buffer size. */
    uint32_t st_lg_size;		/* Log file size. */
    uint32_t st_wc_bytes;		/* Bytes to log since checkpoint. */
    uint32_t st_wc_mbytes;		/* Megabytes to log since checkpoint. */
    uint32_t st_fileid_init;	/* Initial allocation for fileids. */
#ifndef __TEST_DB_NO_STATISTICS
    uint32_t st_nfileid;		/* Current number of fileids. */
    uint32_t st_maxnfileid;	/* Maximum number of fileids used. */
    uintmax_t st_record;		/* Records entered into the log. */
    uint32_t st_w_bytes;		/* Bytes to log. */
    uint32_t st_w_mbytes;		/* Megabytes to log. */
    uintmax_t st_wcount;		/* Total I/O writes to the log. */
    uintmax_t st_wcount_fill;	/* Overflow writes to the log. */
    uintmax_t st_rcount;		/* Total I/O reads from the log. */
    uintmax_t st_scount;		/* Total syncs to the log. */
    uintmax_t st_region_wait;	/* Region lock granted after wait. */
    uintmax_t st_region_nowait;	/* Region lock granted without wait. */
    uint32_t st_cur_file;		/* Current log file number. */
    uint32_t st_cur_offset;	/* Current log file offset. */
    uint32_t st_disk_file;		/* Known on disk log file number. */
    uint32_t st_disk_offset;	/* Known on disk log file offset. */
    uint32_t st_maxcommitperflush;	/* Max number of commits in a flush. */
    uint32_t st_mincommitperflush;	/* Min number of commits in a flush. */
    roff_t	  st_regsize;		/* Region size. */
#endif
};

#endif
