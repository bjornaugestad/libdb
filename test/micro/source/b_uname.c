#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "bench.h"

#define UNAMEFILE "NODENAME"

static int write_info(FILE *);

int b_uname()
{
    FILE *fp;
    int ret;

    if ((fp = fopen(UNAMEFILE, "w")) == NULL)
        goto file_err;

    ret = write_info(fp);

    if (fclose(fp) != 0) {
file_err:
        fprintf(stderr, "%s: %s: %s\n", progname, UNAMEFILE, strerror(errno));
        return 1;
    }

    return ret;
}

#include <sys/utsname.h>

static int write_info(fp)
FILE *fp;
{
    struct utsname name;

    if (uname(&name) == 0)
        fprintf(fp, "<p>%s, %s<br>\n%s, %s, %s</p>\n", name.nodename, name.machine, name.sysname,
                name.release, name.version);
    else {
        /*
         * We've seen random failures on some systems, complain and
         * skip the call if it fails.
         */
        fprintf(stderr, "%s: uname: %s\n", progname, strerror(errno));

        fprintf(fp, "<p>POSIX");
    }
    return 0;
}
