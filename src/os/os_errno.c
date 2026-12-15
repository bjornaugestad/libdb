/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Return the last system error, including an error of zero.
 */
int __os_get_errno_ret_zero(void)
{
    /* This routine must be able to return the same value repeatedly. */
    return errno;
}

/*
 * We've seen cases where system calls failed but errno was never set.  For
 * that reason, __os_get_errno() and __os_get_syserr set errno to EAGAIN if
 * it's not already set, to work around the problem.  For obvious reasons,
 * we can only call this function if we know an error has occurred, that
 * is, we can't test the return for a non-zero value after the get call.
 *
 * __os_get_errno --
 *	Return the last ANSI C "errno" value or EAGAIN if the last error
 *	is zero.
 */
int __os_get_errno(void)
{
    /* This routine must be able to return the same value repeatedly. */
    return (__os_get_syserr());
}

#if 0
/*
 *      Return the last network-related error or EAGAIN if the last
 *	error is zero.
 */
int
__os_get_neterr()
{
    /* This routine must be able to return the same value repeatedly. */
    return (__os_get_syserr());
}
#endif

/*
 *	Return the last system error or EAGAIN if the last error is zero.
 */
int __os_get_syserr(void)
{
    /* This routine must be able to return the same value repeatedly. */
    if (errno == 0)
        __os_set_errno(EAGAIN);
    return errno;
}

/*
 *	Set the value of errno.
 */
void __os_set_errno(int evalue)
{
    /*
     * This routine is called by the compatibility interfaces (DB 1.85,
     * dbm and hsearch).  Force values > 0, that is, not one of DB 2.X
     * and later's public error returns.  If something bad has happened,
     * default to EFAULT -- a nasty return.  Otherwise, default to EINVAL.
     * As the compatibility APIs aren't included on Windows, the Windows
     * version of this routine doesn't need this behavior.
     */
    errno = evalue >= 0 ? evalue : (evalue == DB_RUNRECOVERY ? EFAULT : EINVAL);
}

/*
 *	Return a string associated with the system error.
 */
char *__os_strerror(int error, char *buf, size_t len)
{
    /* No translation is needed in the POSIX layer. */
    (void)strncpy(buf, strerror(error), len - 1);
    buf[len - 1] = '\0';

    return buf;
}

/*
 *	Convert a system error to a POSIX error.
 */
int __os_posix_err(int error)
{
    return error;
}
