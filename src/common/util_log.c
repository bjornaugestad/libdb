#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2000, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Log that we're running.
 */
int __db_util_logset(const char *progname, char *fname)
{
    pid_t pid;
    FILE *fp;
    time_t now;
    char time_buf[CTIME_BUFLEN];

    fp = fopen(fname, "w");
    if (fp == NULL)
        goto err;

    (void)time(&now);

    __os_id(NULL, &pid, NULL);
    fprintf(fp, "%s: %lu %s", progname, (unsigned long)pid, __os_ctime(&now, time_buf));

    if (fclose(fp) == EOF)
        goto err;

    return 0;

err:
    fprintf(stderr, "%s: %s: %s\n", progname, fname, strerror(errno));
    return 1;
}
