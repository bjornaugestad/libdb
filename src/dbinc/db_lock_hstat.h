/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOCK_HSTAT_H
#define DB_LOCK_HSTAT_H

#include <stdint.h>

struct db_lock_hstat { /* SHARED */
    uintmax_t st_nrequests;		/* Number of lock gets. */
    uintmax_t st_nreleases;		/* Number of lock puts. */
    uintmax_t st_nupgrade;		/* Number of lock upgrades. */
    uintmax_t st_ndowngrade;	/* Number of lock downgrades. */
    uint32_t st_nlocks;		/* Current number of locks. */
    uint32_t st_maxnlocks;		/* Maximum number of locks so far. */
    uint32_t st_nobjects;		/* Current number of objects. */
    uint32_t st_maxnobjects;	/* Maximum number of objects so far. */
    uintmax_t st_lock_wait;		/* Lock conflicts w/ subsequent wait */
    uintmax_t st_lock_nowait;	/* Lock conflicts w/o subsequent wait */
    uintmax_t st_nlocktimeouts;	/* Number of lock timeouts. */
    uintmax_t st_ntxntimeouts;	/* Number of transaction timeouts. */
    uint32_t st_hash_len;		/* Max length of bucket. */
};

#endif
