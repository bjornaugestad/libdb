/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1998, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Return 1 if allocated filesystem blocks are not zeroed.
 */
int __os_fs_notzero(void)
{
    /* Most filesystems zero out implicitly created pages. */
    return 0;
}

/*
 *	Return 1 if we support direct I/O.
 */
int __os_support_direct_io(void)
{
    int ret;

    ret = 0;

#ifdef HAVE_O_DIRECT
    ret = 1;
#endif
#if defined(HAVE_DIRECTIO) && defined(DIRECTIO_ON)
    ret = 1;
#endif
    return ret;
}

/*
 *	Return 1 if the system supports DB_REGISTER.
 */
int __os_support_db_register(void)
{
    return 1;
}

/*
 *	Return 1 if the system supports replication.
 */
int __os_support_replication(void)
{
    return 1;
}
