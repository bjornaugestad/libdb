/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOCK_H
#define DB_LOCK_H

#include <stdint.h>

#include "dbinc/db_types.h"
#include "dbinc/db_limits.h"

/*
 * struct db_lock --
 *	The structure is allocated by the caller and filled in during a
 *	lock_get request (or a lock_vec/DB_LOCK_GET).
 */
struct db_lock { /* SHARED */
    roff_t		off;		/* Offset of the lock in the region */
    uint32_t	ndx;		/* Index of the object referenced by
                     * this lock; used for locking. */
    uint32_t	gen;		/* Generation number of this lock. */
    db_lockmode_t	mode;		/* mode of this lock. */
};

static inline int lock_isset(const struct db_lock *lock)
{
    return lock->off != LOCK_INVALID;
}

static inline roff_t lock_init(struct db_lock *lock)
{
    return lock->off = LOCK_INVALID;
}

/*
 * Identify a write lock for the purpose of counting locks
 * for the NUMWRITES option to deadlock detection.
 */
static inline int lock_is_write(db_lockmode_t mode)
{
    return mode == DB_LOCK_WRITE || mode == DB_LOCK_WWRITE ||
        mode == DB_LOCK_IWRITE || mode == DB_LOCK_IWR;
}

#endif
