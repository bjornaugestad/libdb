#include "dbinc/db_dbt.h"
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1998, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_JOIN_H_
#define _DB_JOIN_H_

#if defined(__cplusplus)
extern "C" {
#endif

/*
 * Joins use a join cursor that is similar to a regular struct db cursor except
 * that it only supports c_get and c_close functionality.  Also, it does
 * not support the full range of flags for get.
 */
typedef struct __join_cursor {
    uint8_t *j_exhausted; /* Array of flags; is cursor i exhausted? */
    DBC **j_curslist;      /* Array of cursors in the join: constant. */
    DBC **j_fdupcurs;      /* Cursors w/ first instances of current dup. */
    DBC **j_workcurs;      /* Scratch cursor copies to muck with. */
    struct db *j_primary;         /* Primary dbp. */
    struct db_dbt j_key;             /* Used to do lookups. */
    struct db_dbt j_rdata;           /* Memory used for data return. */
    uint32_t j_ncurs;      /* How many cursors do we have? */
#define JOIN_RETRY 0x01    /* Error on primary get; re-return same key. */
    uint32_t flags;
} JOIN_CURSOR;

#if defined(__cplusplus)
}
#endif
#endif /* !_DB_JOIN_H_ */
