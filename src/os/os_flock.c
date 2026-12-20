#include <errno.h>
#include <stdio.h>
#include <stddef.h>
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
 *	Acquire/release a lock on a byte in a file.
 */
int __os_fdlock(struct __env *env, DB_FH *fhp, off_t offset, int acquire, int nowait)
{
    struct flock fl;
    int ret;

    DB_ENV *dbenv = env == NULL ? NULL : env->env_dbenv;

    DB_ASSERT(env, fh_isset_flags(fhp, DB_FH_OPENED) && fhp->fd != -1);

    if (dbenv != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS_ALL))
        __db_msg(env, DB_STR_A("0138", "fileops: flock %s %s offset %lu", "%s %s %lu"), fhp->name,
                 acquire ? DB_STR_P("acquire") : DB_STR_P("release"), (unsigned long)offset);

    fl.l_start = offset;
    fl.l_len = 1;
    fl.l_type = acquire ? F_WRLCK : F_UNLCK;
    fl.l_whence = SEEK_SET;

    RETRY_CHK_EINTR_ONLY((fcntl(fhp->fd, nowait ? F_SETLK : F_SETLKW, &fl)), ret);

    if (ret == 0)
        return 0;

    if (ret != EACCES && ret != EAGAIN)
        __db_syserr(env, ret, DB_STR("0139", "fcntl"));
    return ret;
}
