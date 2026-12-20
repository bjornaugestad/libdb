#include <errno.h>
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

#ifdef HAVE_DST
#include "sim_os.h" /* DST I/O hooks (--enable-dst only). */
#endif

#ifdef __hp3000s900
#define fsync(fd) __mpe_fsync(fd)

int __mpe_fsync(fd)
int fd;
{
    extern FCONTROL(short, short, void *);

    FCONTROL(_MPE_FILENO(fd), 2, NULL); /* Flush the buffers */
    FCONTROL(_MPE_FILENO(fd), 6, NULL); /* Write the EOF */
    return 0;
}
#endif

/*
 *	Flush a file descriptor.
 */
int __os_fsync(struct __env *env, DB_FH *fhp)
{
    int ret;

    DB_ENV *dbenv = env == NULL ? NULL : env->env_dbenv;

    DB_ASSERT(env, fh_isset_flags(fhp, DB_FH_OPENED) && fhp->fd != -1);

    /*
     * Do nothing if the file descriptor has been marked as not requiring
     * any sync to disk.
     */
    if (fh_isset_flags(fhp, DB_FH_NOSYNC))
        return 0;

    if (dbenv != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS_ALL))
        __db_msg(env, DB_STR_A("0150", "fileops: flush %s", "%s"), fhp->name);

    if (DB_GLOBAL(gl_j_fsync) != NULL)
        ret = DB_GLOBAL(gl_j_fsync)(fhp->fd);
    else {
#if defined(F_FULLFSYNC)
        RETRY_CHK((fcntl(fhp->fd, F_FULLFSYNC, 0)), ret);
        /*
         * On OS X, F_FULLSYNC only works on HFS+, so we need to fall
         * back to regular fsync on other filesystems.
         */
        if (ret == ENOTSUP)
            RETRY_CHK((fsync(fhp->fd)), ret);
#else
        RETRY_CHK((fdatasync(fhp->fd)), ret);
#endif
    }

    if (ret != 0) {
        __db_syserr(env, ret, DB_STR("0151", "fsync"));
    }
#ifdef HAVE_DST
    /*
     * DST write-back cache crash model: a successful fsync promotes this
     * file's written extent to durable.  A no-op unless a sim run armed
     * the model.  (A single relaxed load in the common case.)
     */
    if (ret == 0)
        __db_sim_io_sync_hook(fhp);
#endif
    return ret;
}
