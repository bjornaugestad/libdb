#include <stdbool.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#include "dbinc/db_lsn.h"

void lsn_set_zero(struct db_lsn *lsn)
{
    lsn->file = 0;
    lsn->offset = 0;
}

void lsn_set_init(struct db_lsn *lsn)
{
    lsn->file = 1;
    lsn->offset = 0;
}

void lsn_set_max(struct db_lsn *lsn)
{
    lsn->file = UINT32_MAX;
    lsn->offset = UINT32_MAX;
}

/* If logging is turned off, mark the LSN as not logged. */
void lsn_set_not_logged(struct db_lsn *lsn)
{
    lsn->file = 0;
    lsn->offset = 1;
}

bool lsn_is_zero(struct db_lsn lsn)
{
    return lsn.file == 0 && lsn.offset == 0;
}

bool lsn_is_init(struct db_lsn lsn)
{
    return lsn.file == 1 && lsn.offset == 0;
}

bool lsn_is_max(struct db_lsn lsn)
{
    return lsn.file == UINT32_MAX && lsn.offset == UINT32_MAX;
}

bool lsn_is_not_logged(struct db_lsn lsn)
{
    return lsn.file == 0 && lsn.offset == 1;
}

/*
 *	Compare two LSN's; return 1, 0, -1 if first is >, == or < second.
 *
 * EXTERN: int log_compare (const struct db_lsn *, const struct db_lsn *);
 */
int log_compare(const struct db_lsn *lsn0, const struct db_lsn *lsn1)
{
    if (lsn0->file != lsn1->file)
        return lsn0->file < lsn1->file ? -1 : 1;
    if (lsn0->offset != lsn1->offset)
        return lsn0->offset < lsn1->offset ? -1 : 1;
    return 0;
}
