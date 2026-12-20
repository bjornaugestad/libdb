#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Truncate the file.
 */
int __os_truncate(struct __env *env, DB_FH *fhp, db_pgno_t pgno, uint32_t pgsize)
{
    int ret;

    DB_ENV *dbenv = env == NULL ? NULL : env->env_dbenv;

    /*
     * Truncate a file so that "pgno" is discarded from the end of the
     * file.
     */
    off_t offset = (off_t)pgsize * pgno;

    if (dbenv != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS | DB_VERB_FILEOPS_ALL))
        __db_msg(env, DB_STR_A("0141", "fileops: truncate %s to %lu", "%s %lu"), fhp->name,
                 (unsigned long)offset);

    LAST_PANIC_CHECK_BEFORE_IO(env);

    if (DB_GLOBAL(gl_j_ftruncate) != NULL)
        ret = DB_GLOBAL(gl_j_ftruncate)(fhp->fd, offset);
    else {
        RETRY_CHK((ftruncate(fhp->fd, offset)), ret);
    }

    if (ret != 0) {
        __db_syserr(env, ret, DB_STR_A("0142", "ftruncate: %lu", "%lu"), (unsigned long)offset);
    }

    return ret;
}
