#include <string.h>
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
 *	Return the last path separator in the path or NULL if none found.
 */
char *__db_rpath(const char *path)
{
    return strrchr(path, '/');
}
