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
 *	Concatenate two elements of a path.
 */
int __os_concat_path(char *dest, size_t destsize, const char *path, const char *file)
{
    if ((size_t)snprintf(dest, destsize, "%s/%s", path, file) >= destsize)
        return EINVAL;
    return 0;
}
