/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_REPMGR_STAT_H
#define DB_REPMGR_STAT_H

#include <stdint.h>

/* Replication Manager statistics. */
struct db_repmgr_stat { /* SHARED */
    uintmax_t st_perm_failed;	/* # of insufficiently ack'ed msgs. */
    uintmax_t st_msgs_queued;	/* # msgs queued for network delay. */
    uintmax_t st_msgs_dropped;	/* # msgs discarded due to excessive
                       queue length. */
    uintmax_t st_connection_drop;	/* Existing connections dropped. */
    uintmax_t st_connect_fail;	/* Failed new connection attempts. */
    uintmax_t st_elect_threads;	/* # of active election threads. */
    uintmax_t st_max_elect_threads;	/* Max concurrent e-threads ever. */
};

#endif
