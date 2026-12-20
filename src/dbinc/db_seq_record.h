/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates. All rights reserved.
 */

#ifndef DB_SEQ_RECORD_H
#define DB_SEQ_RECORD_H

#include <stdint.h>

#include "dbinc/db_types.h"

/*
 * The storage record for a sequence.
 */
struct db_seq_record {
    uint32_t	seq_version;	/* Version size/number. */
    uint32_t	flags;		/* DB_SEQ_XXX Flags. */
    db_seq_t	seq_value;	/* Current value. */
    db_seq_t	seq_max;	/* Max permitted. */
    db_seq_t	seq_min;	/* Min permitted. */
};

#if defined(__cplusplus)
extern "C" {
#endif

/* Reverse the byte order of every field, leaving padding untouched. */
void db_seq_record_swap(struct db_seq_record *record);

#if defined(__cplusplus)
}
#endif

#endif
