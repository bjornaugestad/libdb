/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOG_CURSOR_H
#define DB_LOG_CURSOR_H

#include <stdint.h>

#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"

struct __db_env;
struct __env;
struct __fh_t;

/*
 * struct db_log_cursor --
 *	Log cursor.
 */
struct db_log_cursor {
    struct __env	 *env;			/* Environment */

    struct __fh_t	 *fhp;			/* File handle. */
    struct db_lsn	  lsn;			/* Cursor: LSN */
    uint32_t len;			/* Cursor: record length */
    uint32_t prev;			/* Cursor: previous record's offset */

    struct db_dbt	  dbt;			/* Return struct db_dbt. */
    struct db_lsn    p_lsn;		/* Persist LSN. */
    uint32_t p_version;		/* Persist version. */

    uint8_t *bp;			/* Allocated read buffer. */
    uint32_t bp_size;		/* Read buffer length in bytes. */
    uint32_t bp_rlen;		/* Read buffer valid data length. */
    struct db_lsn	  bp_lsn;		/* Read buffer first byte LSN. */

    uint32_t bp_maxrec;		/* Max record length in the log file. */

    /* struct db_log_cursor PUBLIC HANDLE LIST BEGIN */
    int (*close) (struct db_log_cursor *, uint32_t);
    int (*get) (struct db_log_cursor *, struct db_lsn *, struct db_dbt *, uint32_t);
    int (*version) (struct db_log_cursor *, uint32_t *, uint32_t);
    /* struct db_log_cursor PUBLIC HANDLE LIST END */

    uint32_t flags;
};

#if defined(__cplusplus)
extern "C" {
#endif

int __log_cursor_pp (struct __db_env *, struct db_log_cursor **, uint32_t);
int __log_cursor (struct __env *, struct db_log_cursor **);
int __logc_close (struct db_log_cursor *);
int __logc_version (struct db_log_cursor *, uint32_t *);
int __logc_get (struct db_log_cursor *, struct db_lsn *, struct db_dbt *, uint32_t);

#if defined(__cplusplus)
}
#endif

#endif
