#include <stdbool.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#include "db.h"
#include "dbinc/db_lsn.h"

void lsn_set_zero(DB_LSN *lsn)
{
    lsn->file = 0;
    lsn->offset = 0;
}

void lsn_set_init(DB_LSN *lsn)
{
    lsn->file = 1;
    lsn->offset = 0;
}

void lsn_set_max(DB_LSN *lsn)
{
    lsn->file = UINT32_MAX;
    lsn->offset = UINT32_MAX;
}

/* If logging is turned off, mark the LSN as not logged. */
void lsn_set_not_logged(DB_LSN *lsn)
{
    lsn->file = 0;
    lsn->offset = 1;
}

bool lsn_is_zero(DB_LSN lsn)
{
    return lsn.file == 0 && lsn.offset == 0;
}

bool lsn_is_init(DB_LSN lsn)
{
    return lsn.file == 1 && lsn.offset == 0;
}

bool lsn_is_max(DB_LSN lsn)
{
    return lsn.file == UINT32_MAX && lsn.offset == UINT32_MAX;
}

bool lsn_is_not_logged(DB_LSN lsn)
{
    return lsn.file == 0 && lsn.offset == 1;
}
