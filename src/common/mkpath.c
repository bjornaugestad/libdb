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
 * --
 *	Create intermediate directories.
 */
int __db_mkpath(struct __env *env, const char *name)
{
    int ret;
    char *p, *t;

    /*
     * Get a copy so we can modify the string.  It's a path and potentially
     * quite long, so don't allocate the space on the stack.
     */
    size_t len = strlen(name) + 1;
    ret = __os_malloc(env, len, &t);
    if (ret != 0)
        return ret;
    memcpy(t, name, len);

    /*
     * Cycle through the path, creating intermediate directories.
     *
     * Skip the first byte if it's a path separator, it's the start of an
     * absolute pathname.
     */
    for (p = t + 1; p < t + len - 1; ++p) {
        if (*p != '/')
            continue;
        *p = '\0';
        if (__os_exists(env, t, NULL) && (ret = __os_mkdir(env, t, env->env_dir_mode)) != 0)
            break;
        *p = '/';
    }

    free(t);
    return ret;
}
