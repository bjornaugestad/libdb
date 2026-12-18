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
 *	Return a string associated with the system error.
 */
char *__os_strerror(int error, char *buf, size_t len)
{
    /* No translation is needed in the POSIX layer. */
    (void)strncpy(buf, strerror(error), len - 1);
    buf[len - 1] = '\0';

    return buf;
}

