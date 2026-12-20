/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates. All rights reserved.
 */

#ifndef DB_SEQUENCE_H
#define DB_SEQUENCE_H

#include <stdbool.h>
#include <stdint.h>

#include "dbinc/db_dbt.h"
#include "dbinc/db_limits.h"
#include "dbinc/db_seq_record.h"
#include "dbinc/db_types.h"

struct db;
struct __db_txn;
struct db_sequence_stat;

/*
 * Handle for a sequence object.
 */
struct db_sequence {
    struct db		*seq_dbp;	/* struct db handle for this sequence. */
    db_mutex_t	mtx_seq;	/* Mutex if sequence is threaded. */
    struct db_seq_record	*seq_rp;	/* Pointer to current data. */
    struct db_seq_record	seq_record;	/* Data from struct db_sequence. */
    int32_t		seq_cache_size; /* Number of values cached. */
    db_seq_t	seq_last_value;	/* Last value cached. */
    db_seq_t	seq_prev_value;	/* Last value returned. */
    struct db_dbt		seq_key;	/* struct db_dbt pointing to sequence key. */
    struct db_dbt		seq_data;	/* struct db_dbt pointing to seq_record. */

    /* API-private structure: used by C++ and Java. */
    void		*api_internal;

    /* struct db_sequence PUBLIC HANDLE LIST BEGIN */
    int		(*close) (struct db_sequence *, uint32_t);
    int		(*get) (struct db_sequence *, struct __db_txn *, int32_t, db_seq_t *, uint32_t);
    int		(*get_cachesize) (struct db_sequence *, int32_t *);
    int		(*get_db) (struct db_sequence *, struct db **);
    int		(*get_flags) (struct db_sequence *, uint32_t *);
    int		(*get_key) (struct db_sequence *, struct db_dbt *);
    int		(*get_range) (struct db_sequence *, db_seq_t *, db_seq_t *);
    int		(*initial_value) (struct db_sequence *, db_seq_t);
    int		(*open) (struct db_sequence *, struct __db_txn *, struct db_dbt *, uint32_t);
    int		(*remove) (struct db_sequence *, struct __db_txn *, uint32_t);
    int		(*set_cachesize) (struct db_sequence *, int32_t);
    int		(*set_flags) (struct db_sequence *, uint32_t);
    int		(*set_range) (struct db_sequence *, db_seq_t, db_seq_t);
    int		(*stat) (struct db_sequence *, struct db_sequence_stat **, uint32_t);
    int		(*stat_print) (struct db_sequence *, uint32_t);
    /* struct db_sequence PUBLIC HANDLE LIST END */
};

#if defined(__cplusplus)
extern "C" {
#endif

int db_sequence_create(struct db_sequence **seqp, struct db *dbp, uint32_t flags);
bool db_sequence_is_open(const struct db_sequence *seq);

#if defined(__cplusplus)
}
#endif

#endif
