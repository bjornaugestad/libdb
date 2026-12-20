/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates. All rights reserved.
 */

#ifndef DB_PREPLIST_H
#define DB_PREPLIST_H

#include <stdint.h>

#include "dbinc/db_limits.h"

struct __db_txn;

/* Structure used for the two-phase commit interface. */
struct db_preplist {
    struct __db_txn *txn;
    uint8_t gid[DB_GID_SIZE];
};

#endif
