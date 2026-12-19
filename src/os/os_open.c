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
 *	Open a file descriptor (including page size and log size information).
 */
int __os_open(ENV *env, const char *name, uint32_t page_size __attribute__((unused)), uint32_t flags, int mode,
    DB_FH **fhpp)
{
    DB_FH *fhp;
    int oflags, ret;


    DB_ENV *dbenv = env == NULL ? NULL : env->env_dbenv;
    *fhpp = NULL;
    oflags = 0;

    if (dbenv != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS | DB_VERB_FILEOPS_ALL))
        __db_msg(env, DB_STR_A("0152", "fileops: open %s", "%s"), name);

#undef OKFLAGS
#define OKFLAGS                                                                                    \
    (DB_OSO_ABSMODE | DB_OSO_CREATE | DB_OSO_DIRECT | DB_OSO_DSYNC | DB_OSO_EXCL | DB_OSO_RDONLY | \
     DB_OSO_REGION | DB_OSO_SEQ | DB_OSO_TEMP | DB_OSO_TRUNC)
    if ((ret = __db_fchk(env, "__os_open", flags, OKFLAGS)) != 0)
        return ret;

#if defined(O_BINARY)
    /*
     * If there's a binary-mode open flag, set it, we never want any
     * kind of translation.  Some systems do translations by default,
     * e.g., with Cygwin, the default mode for an open() is set by the
     * mode of the mount that underlies the file.
     */
    oflags |= O_BINARY;
#endif

    /*
     * struct __db requires the POSIX 1003.1 semantic that two files opened at the
     * same time with DB_OSO_CREATE/O_CREAT and DB_OSO_EXCL/O_EXCL flags
     * set return an EEXIST failure in at least one.
     */
    if (flags_isset(flags, DB_OSO_CREATE))
        oflags |= O_CREAT;

    if (flags_isset(flags, DB_OSO_EXCL))
        oflags |= O_EXCL;

#ifdef HAVE_O_DIRECT
    if (flags_isset(flags, DB_OSO_DIRECT))
        oflags |= O_DIRECT;
#endif
#ifdef O_DSYNC
    if (flags_isset(flags, DB_OSO_DSYNC))
        oflags |= O_DSYNC;
#endif

    if (flags_isset(flags, DB_OSO_RDONLY))
        oflags |= O_RDONLY;
    else
        oflags |= O_RDWR;

    if (flags_isset(flags, DB_OSO_TRUNC))
        oflags |= O_TRUNC;

    /*
     * Undocumented feature: allow applications to create intermediate
     * directories whenever a file is opened.
     */
    if (dbenv != NULL && env->env_dir_mode != 0 && flags_isset(flags, DB_OSO_CREATE) &&
        (ret = __db_mkpath(env, name)) != 0)
        return ret;

    /* Open the file. */
        ret = __os_openhandle(env, name, oflags, mode, &fhp);
    if (ret != 0)
        return ret;

    if (flags_isset(flags, DB_OSO_REGION))
        fh_set_flags(fhp, DB_FH_REGION);
    /*
     * If the code using Berkeley struct __db is a library, that code may not be able
     * to control the application's umask value.  Allow applications to set
     * absolute file modes.  We can't fix the race between file creation and
     * the fchmod call -- we can't modify the process' umask here since the
     * process may be multi-threaded and the umask value is per-process, not
     * per-thread.
     */
    if (flags_isset(flags, DB_OSO_CREATE) && flags_isset(flags, DB_OSO_ABSMODE))
        (void)fchmod(fhp->fd, mode);

#ifdef O_DSYNC
    /*
     * If we can configure the file descriptor to flush on write, the
     * file descriptor does not need to be explicitly sync'd.
     */
    if (flags_isset(flags, DB_OSO_DSYNC))
        fh_set_flags(fhp, DB_FH_NOSYNC);
#endif

#if defined(HAVE_DIRECTIO) && defined(DIRECTIO_ON)
    /*
     * The Solaris C library includes directio, but you have to set special
     * compile flags to #define DIRECTIO_ON.  Require both in order to call
     * directio.
     */
    if (flags_isset(flags, DB_OSO_DIRECT))
        (void)directio(fhp->fd, DIRECTIO_ON);
#endif

    /*
     * Delete any temporary file.
     *
     * !!!
     * There's a race here, where we've created a file and we crash before
     * we can unlink it.  Temporary files aren't common in struct __db, regardless,
     * it's not a security problem because the file is empty.  There's no
     * reasonable way to avoid the race (playing signal games isn't worth
     * the portability nightmare), so we just live with it.
     */
    if (flags_isset(flags, DB_OSO_TEMP)) {
#if defined(HAVE_UNLINK_WITH_OPEN_FAILURE) || defined(CONFIG_TEST)
        fh_set_flags(fhp, DB_FH_UNLINK);
#else
        (void)__os_unlink(env, name, 0);
#endif
    }

    *fhpp = fhp;
    return 0;
}
