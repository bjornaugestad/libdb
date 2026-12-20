/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_HEAP_RID_H
#define DB_HEAP_RID_H

#include "dbinc/db_types.h"

struct db_heap_rid {
    db_pgno_t pgno;			/* Page number. */
    db_indx_t indx;			/* Index in the offset table. */
};

/* Size of the encoded record ID, excluding any struct padding. */
#define DB_HEAP_RID_SZ	(sizeof(db_pgno_t) + sizeof(db_indx_t))

#endif
