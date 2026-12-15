/*-
 * Copyright (c) 2026 libdb contributors.  All rights reserved.
 *
 * SPDX-License-Identifier: Sleepycat
 *
 * See the file LICENSE for redistribution information.
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc_auto/repmgr_auto.h"

/*
 *	Recovery function for member.
 */
int __repmgr_member_recover(ENV *env, DBT *dbtp, DB_LSN *lsnp, db_recops op __attribute__((unused)), void *info __attribute__((unused)))
{
    __repmgr_member_args *argp;
    int ret;


    REC_PRINT(__repmgr_member_print);
    argp = NULL;
    if ((ret = __repmgr_member_read(env, dbtp->data, &argp)) != 0)
        return ret;

    /*
     * The annotation log record describes the update in enough detail for
     * us to be able to optimize our tracking of it at clients sites.
     * However, for now we just simply reread the whole (small) database
     * each time, since changes happen so seldom (and we need to have the
     * code for reading the whole thing anyway, for other cases).
     */
    env->rep_handle->gmdb_dirty = TRUE;

    *lsnp = argp->prev_lsn;
    ret = 0;

    if (argp != NULL)
        __os_free(env, argp);
    return ret;
}
