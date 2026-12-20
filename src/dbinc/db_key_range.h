/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_KEY_RANGE_H
#define DB_KEY_RANGE_H

/* Key range statistics structure */
struct db_key_range {
    double less;
    double equal;
    double greater;
};

#endif
