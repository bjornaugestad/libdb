/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOCK_STAT_H
#define DB_LOCK_STAT_H

#include <stdint.h>

#include "dbinc/db_types.h"

/* Lock statistics structure. */
struct db_lock_stat { /* SHARED */
    uint32_t st_id;		/* Last allocated locker ID. */
    uint32_t st_cur_maxid;		/* Current maximum unused ID. */
    uint32_t st_initlocks;		/* Initial number of locks in table. */
    uint32_t st_initlockers;	/* Initial num of lockers in table. */
    uint32_t st_initobjects;	/* Initial num of objects in table. */
    uint32_t st_locks;		/* Current number of locks in table. */
    uint32_t st_lockers;		/* Current num of lockers in table. */
    uint32_t st_objects;		/* Current num of objects in table. */
    uint32_t st_maxlocks;		/* Maximum number of locks in table. */
    uint32_t st_maxlockers;	/* Maximum num of lockers in table. */
    uint32_t st_maxobjects;	/* Maximum num of objects in table. */
    uint32_t st_partitions;	/* number of partitions. */
    uint32_t st_tablesize;		/* Size of object hash table. */
    int32_t   st_nmodes;		/* Number of lock modes. */
    uint32_t st_nlockers;		/* Current number of lockers. */
#ifndef __TEST_DB_NO_STATISTICS
    uint32_t st_nlocks;		/* Current number of locks. */
    uint32_t st_maxnlocks;		/* Maximum number of locks so far. */
    uint32_t st_maxhlocks;		/* Maximum number of locks in any bucket. */
    uintmax_t st_locksteals;	/* Number of lock steals so far. */
    uintmax_t st_maxlsteals;	/* Maximum number steals in any partition. */
    uint32_t st_maxnlockers;	/* Maximum number of lockers so far. */
    uint32_t st_nobjects;		/* Current number of objects. */
    uint32_t st_maxnobjects;	/* Maximum number of objects so far. */
    uint32_t st_maxhobjects;	/* Maximum number of objectsin any bucket. */
    uintmax_t st_objectsteals;	/* Number of objects steals so far. */
    uintmax_t st_maxosteals;	/* Maximum number of steals in any partition. */
    uintmax_t st_nrequests;		/* Number of lock gets. */
    uintmax_t st_nreleases;		/* Number of lock puts. */
    uintmax_t st_nupgrade;		/* Number of lock upgrades. */
    uintmax_t st_ndowngrade;	/* Number of lock downgrades. */
    uintmax_t st_lock_wait;		/* Lock conflicts w/ subsequent wait */
    uintmax_t st_lock_nowait;	/* Lock conflicts w/o subsequent wait */
    uintmax_t st_ndeadlocks;	/* Number of lock deadlocks. */
    db_timeout_t st_locktimeout;	/* Lock timeout. */
    uintmax_t st_nlocktimeouts;	/* Number of lock timeouts. */
    db_timeout_t st_txntimeout;	/* Transaction timeout. */
    uintmax_t st_ntxntimeouts;	/* Number of transaction timeouts. */
    uintmax_t st_part_wait;		/* Partition lock granted after wait. */
    uintmax_t st_part_nowait;	/* Partition lock granted without wait. */
    uintmax_t st_part_max_wait;	/* Max partition lock granted after wait. */
    uintmax_t st_part_max_nowait;	/* Max partition lock granted without wait. */
    uintmax_t st_objs_wait;	/* 	Object lock granted after wait. */
    uintmax_t st_objs_nowait;	/* Object lock granted without wait. */
    uintmax_t st_lockers_wait;	/* Locker lock granted after wait. */
    uintmax_t st_lockers_nowait;	/* Locker lock granted without wait. */
    uintmax_t st_region_wait;	/* Region lock granted after wait. */
    uintmax_t st_region_nowait;	/* Region lock granted without wait. */
    uint32_t st_hash_len;		/* Max length of bucket. */
    roff_t	  st_regsize;		/* Region size. */
#endif
};

#endif
