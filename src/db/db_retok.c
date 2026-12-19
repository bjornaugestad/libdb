#include <stdbool.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#include "db.h"
#include "dbinc/db_retok.h"

/*
 * A nonzero return code can be a valid result rather than an error,
 * depending on the operation.
 */
bool db_retok_key_op(int ret)
{
    return ret == 0 || ret == DB_KEYEMPTY || ret == DB_NOTFOUND;
}

bool db_retok_dbcput(int ret)
{
    return ret == 0 || ret == DB_KEYEXIST || ret == DB_NOTFOUND;
}

bool db_retok_dbput(int ret)
{
    return ret == 0 || ret == DB_KEYEXIST;
}

bool db_retok_notfound(int ret)
{
    return ret == 0 || ret == DB_NOTFOUND;
}

bool db_retok_mpget(int ret)
{
    return ret == 0 || ret == DB_PAGE_NOTFOUND;
}

bool db_retok_reppmsg(int ret)
{
    return ret == 0 ||
        ret == DB_REP_IGNORE ||
        ret == DB_REP_ISPERM ||
        ret == DB_REP_NEWMASTER ||
        ret == DB_REP_NEWSITE ||
        ret == DB_REP_NOTPERM ||
        ret == DB_REP_WOULDROLLBACK;
}

bool db_retok_repmgr_start(int ret)
{
    return ret == 0 || ret == DB_REP_IGNORE;
}

bool db_retok_txnapplied(int ret)
{
    return ret == 0 ||
        ret == DB_NOTFOUND ||
        ret == DB_TIMEOUT ||
        ret == DB_KEYEMPTY;
}
