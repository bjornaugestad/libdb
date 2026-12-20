/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_TXN_TOKEN_H
#define DB_TXN_TOKEN_H

#include <stdint.h>

#include "dbinc/db_limits.h"

struct db_txn_token {
    uint8_t buf[DB_TXN_TOKEN_SIZE];
};

#endif
