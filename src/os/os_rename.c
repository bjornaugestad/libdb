#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Rename a file.
 */
int __os_rename(struct __env *env, const char *oldname, const char *newname, uint32_t silent)
{
    int ret;

    DB_ENV *dbenv = env == NULL ? NULL : env->env_dbenv;
    if (dbenv != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS | DB_VERB_FILEOPS_ALL))
        __db_msg(env, DB_STR_A("0168", "fileops: rename %s to %s", "%s %s"), oldname, newname);

    LAST_PANIC_CHECK_BEFORE_IO(env);

    if (DB_GLOBAL(gl_j_rename) != NULL)
        ret = DB_GLOBAL(gl_j_rename)(oldname, newname);
    else
        RETRY_CHK((rename(oldname, newname)), ret);

    /*
     * If "silent" is not set, then errors are OK and we should not output
     * an error message.
     */
    if (ret != 0) {
        if (!silent)
            __db_syserr(env, ret, DB_STR_A("0169", "rename %s %s", "%s %s"), oldname, newname);
    }
    return ret;
}
