/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_LOCKREQ_H
#define DB_LOCKREQ_H

#include "dbinc/db_types.h"
#include "dbinc/db_lock.h"

/* Lock request structure. */
struct db_lockreq {
    db_lockop_t	 op;		/* Operation. */
    db_lockmode_t	 mode;		/* Requested mode. */
    db_timeout_t	 timeout;	/* Time to expire lock. */
    struct db_dbt		*obj;		/* Object being locked. */
    struct db_lock		 lock;		/* Lock returned. */
};

#endif
