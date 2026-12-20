#include <errno.h>
#include <stddef.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lsn.h"
#include "dbinc/log.h"

/*
 *	Panic if the page's lsn in past the end of the current log.
 */
int __log_check_page_lsn(struct __env *env, struct db *dbp, struct db_lsn *lsnp)
{

    LOG *lp = env->env_lg_handle->reginfo.primary;
    LOG_SYSTEM_LOCK(env);

    int ret = log_compare(lsnp, &lp->lsn);

    LOG_SYSTEM_UNLOCK(env);

    if (ret < 0)
        return 0;

    __db_errx(env,
              DB_STR_A("2506", "file %s has LSN %lu/%lu, past end of log at %lu/%lu",
                       "%s %lu %lu %lu %lu"),
              dbp == NULL || dbp->fname == NULL ? DB_STR_P("unknown") : dbp->fname,
              (unsigned long)lsnp->file, (unsigned long)lsnp->offset, (unsigned long)lp->lsn.file,
              (unsigned long)lp->lsn.offset);
    __db_errx(env,
              DB_STR("2507", "Commonly caused by moving a database from one database environment"));
    __db_errx(env, DB_STR("2508",
                          "to another without clearing the database LSNs, or by removing all of"));
    __db_errx(env, DB_STR("2509", "the log files from a database environment"));
    return EINVAL;
}
