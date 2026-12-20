#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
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
 *	Retrieve an environment variable.
 */
int __os_getenv(struct __env *env, const char *name, char **bpp, size_t buflen)
{
    /*
     * If we have getenv, there's a value and the buffer is large enough:
     *	copy value into the pointer, return 0
     * If we have getenv, there's a value  and the buffer is too short:
     *	set pointer to NULL, return EINVAL
     * If we have getenv and there's no value:
     *	set pointer to NULL, return 0
     * If we don't have getenv:
     *	set pointer to NULL, return 0
     */
    char *p;

    p = getenv(name);
    if (p != NULL) {
        if (strlen(p) < buflen) {
            (void)strcpy(*bpp, p);
            return 0;
        }

        *bpp = NULL;
        __db_errx(env,
                  DB_STR_A("0157", "%s: buffer too small to hold environment variable %s", "%s %s"),
                  name, p);
        return EINVAL;
    }
    *bpp = NULL;
    return 0;
}
