/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_SEQUENCE_STAT_H
#define DB_SEQUENCE_STAT_H

#include <stdint.h>

#include "dbinc/db_types.h"

struct db_sequence_stat { /* SHARED */
    uintmax_t st_wait;		/* Sequence lock granted w/o wait. */
    uintmax_t st_nowait;		/* Sequence lock granted after wait. */
    db_seq_t  st_current;		/* Current value in db. */
    db_seq_t  st_value;		/* Current cached value. */
    db_seq_t  st_last_value;	/* Last cached value. */
    db_seq_t  st_min;		/* Minimum value. */
    db_seq_t  st_max;		/* Maximum value. */
    int32_t   st_cache_size;	/* Cache size. */
    uint32_t st_flags;		/* Flag value. */
};

#endif
