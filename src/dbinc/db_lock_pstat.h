/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOCK_PSTAT_H
#define DB_LOCK_PSTAT_H

#include <stdint.h>

struct db_lock_pstat { /* SHARED */
    uint32_t st_nlocks;		/* Current number of locks. */
    uint32_t st_maxnlocks;		/* Maximum number of locks so far. */
    uint32_t st_nobjects;		/* Current number of objects. */
    uint32_t st_maxnobjects;	/* Maximum number of objects so far. */
    uintmax_t st_locksteals;	/* Number of lock steals so far. */
    uintmax_t st_objectsteals;	/* Number of objects steals so far. */
};

#endif
