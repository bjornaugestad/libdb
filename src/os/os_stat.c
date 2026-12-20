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
 *	Return if the file exists.
 */
int __os_exists(struct __env *env, const char *path, int *isdirp)
{
    DB_ENV *dbenv = env == NULL ? NULL : env->env_dbenv;

    if (dbenv != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS | DB_VERB_FILEOPS_ALL))
        __db_msg(env, DB_STR_A("0165", "fileops: stat %s", "%s"), path);

    if (DB_GLOBAL(gl_j_exists) != NULL)
        return (DB_GLOBAL(gl_j_exists)(path, isdirp));

    int ret;
    struct stat sb;
    RETRY_CHK((stat(CHAR_STAR_CAST path, &sb)), ret);
    if (ret != 0)
        return (ret);

    if (isdirp != NULL)
        *isdirp = S_ISDIR(sb.st_mode);

    return 0;
}

/*
 *	Return file size and I/O size; abstracted to make it easier
 *	to replace.
 */
int __os_ioinfo(struct __env *env, const char *path, DB_FH *fhp, uint32_t *mbytesp, uint32_t *bytesp,
    uint32_t *iosizep)
{
    struct stat sb;
    int ret;

    if (DB_GLOBAL(gl_j_ioinfo) != NULL)
        return (DB_GLOBAL(gl_j_ioinfo)(path, fhp->fd, mbytesp, bytesp, iosizep));

    DB_ASSERT(env, f8_isset((fhp)->flags, DB_FH_OPENED) && fhp->fd != -1);

    RETRY_CHK((fstat(fhp->fd, &sb)), ret);
    if (ret != 0) {
        __db_syserr(env, ret, DB_STR("0166", "fstat"));
        return (ret);
    }

    /* Return the size of the file. */
    if (mbytesp != NULL)
        *mbytesp = (uint32_t)(sb.st_size / MEGABYTE);
    if (bytesp != NULL)
        *bytesp = (uint32_t)(sb.st_size % MEGABYTE);

    /*
     * Return the underlying filesystem I/O size, if available.
     *
     * XXX
     * Check for a 0 size -- the HP MPE/iX architecture has st_blksize,
     * but it's always 0.
     */
    if (iosizep != NULL && (*iosizep = sb.st_blksize) == 0)
        *iosizep = DB_DEF_IOSIZE;
    return 0;
}
