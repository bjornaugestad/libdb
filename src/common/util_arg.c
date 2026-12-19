#include <stddef.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2001, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

#if DB_VERSION_MAJOR < 4 || DB_VERSION_MAJOR == 4 && DB_VERSION_MINOR < 5
/*
 * !!!
 * We build this file in old versions of Berkeley struct __db when we're doing test
 * runs using the test_micro tool.   Without a prototype in place, we get
 * warnings, and there's no simple workaround.
 */
char *strsep();
#endif

/*
 *	Convert a string into an argc/argv pair.
 */
int __db_util_arg(arg0, str, argcp, argvp)
char *arg0, *str, ***argvp;
int *argcp;
{
    int n, ret;
    char **ap, **argv;

#define MAXARGS 25
    if ((ret = __os_malloc(NULL, (MAXARGS + 1) * sizeof(char **), &argv)) != 0)
        return ret;

    ap = argv;
    *ap++ = arg0;
    for (n = 1; (*ap = strsep(&str, " \t")) != NULL;)
        if (**ap != '\0') {
            ++ap;
            if (++n == MAXARGS)
                break;
        }
    *ap = NULL;

    *argcp = (int)(ap - argv);
    *argvp = argv;

    return 0;
}
