/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOCK_ILOCK_H
#define DB_LOCK_ILOCK_H

#include <stdint.h>

#include "dbinc/db_types.h"
#include "dbinc/db_limits.h"

/*
 * struct db_lock_ilock --
 *	Internal struct db access method lock.
 */
struct db_lock_ilock { /* SHARED */
    db_pgno_t pgno;			/* Page being locked. */
    uint8_t fileid[DB_FILE_ID_LEN];/* File id. */
    uint32_t type;			/* Type of lock. */
};

#endif
