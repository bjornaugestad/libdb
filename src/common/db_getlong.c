#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Return a long value inside of basic parameters.
 */
int __db_getlong(DB_ENV *dbenv, const char *progname, char *p, long min, long max, long *storep)
{
    char *end;

    const int saved_errno = errno;
    errno = 0;
    long val = strtol(p, &end, 10);
    if (errno == ERANGE) {
        if (dbenv == NULL)
            fprintf(stderr, "%s: %s: %s\n", progname, p, strerror(ERANGE));
        else
            dbenv->err(dbenv, ERANGE, "%s", p);
        return ERANGE;
    }
    errno = saved_errno;
    if (p[0] == '\0' || (end[0] != '\0' && end[0] != '\n')) {
        if (dbenv == NULL)
            fprintf(stderr, DB_STR_A("0042", "%s: %s: Invalid numeric argument\n", "%s %s\n"),
                    progname, p);
        else
            dbenv->errx(dbenv, DB_STR_A("0043", "%s: Invalid numeric argument", "%s"), p);
        return EINVAL;
    }
    if (val < min) {
        if (dbenv == NULL)
            fprintf(stderr,
                    DB_STR_A("0044", "%s: %s: Less than minimum value (%ld)\n", "%s %s %ld\n"),
                    progname, p, min);
        else
            dbenv->errx(dbenv, DB_STR_A("0045", "%s: Less than minimum value (%ld)", "%s %ld"), p,
                        min);
        return ERANGE;
    }
    if (val > max) {
        if (dbenv == NULL)
            fprintf(stderr,
                    DB_STR_A("0046", "%s: %s: Greater than maximum value (%ld)\n", "%s %s %ld\n"),
                    progname, p, max);
        else
            dbenv->errx(dbenv, DB_STR_A("0047", "%s: Greater than maximum value (%ld)", "%s %ld"),
                        p, max);
        return ERANGE;
    }
    *storep = val;
    return 0;
}

/*
 *	Return an unsigned long value inside of basic parameters.
 */
int __db_getulong(DB_ENV *dbenv, const char *progname, char *p, unsigned long min, unsigned long max,
    unsigned long *storep)
{
    char *end;

    const int saved_errno = errno;
    errno = 0;
    unsigned long val = strtoul(p, &end, 10);
    if (errno == ERANGE) {
        if (dbenv == NULL)
            fprintf(stderr, "%s: %s: %s\n", progname, p, strerror(ERANGE));
        else
            dbenv->err(dbenv, ERANGE, "%s", p);
        return ERANGE;
    }
    errno = saved_errno;
    if (p[0] == '\0' || (end[0] != '\0' && end[0] != '\n')) {
        if (dbenv == NULL)
            fprintf(stderr, DB_STR_A("0048", "%s: %s: Invalid numeric argument\n", "%s %s\n"),
                    progname, p);
        else
            dbenv->errx(dbenv, DB_STR_A("0049", "%s: Invalid numeric argument", "%s"), p);
        return EINVAL;
    }
    if (val < min) {
        if (dbenv == NULL)
            fprintf(stderr,
                    DB_STR_A("0050", "%s: %s: Less than minimum value (%lu)\n", "%s %s %lu\n"),
                    progname, p, min);
        else
            dbenv->errx(dbenv, DB_STR_A("0051", "%s: Less than minimum value (%lu)", "%s %lu"), p,
                        min);
        return ERANGE;
    }

    /*
     * We allow a 0 to substitute as a max value for ULONG_MAX because
     * 1) accepting only a 0 value is unlikely to be necessary, and 2)
     * we don't want callers to have to use ULONG_MAX explicitly, as it
     * may not exist on all platforms.
     */
    if (max != 0 && val > max) {
        if (dbenv == NULL)
            fprintf(stderr,
                    DB_STR_A("0052", "%s: %s: Greater than maximum value (%lu)\n", "%s %s %lu\n"),
                    progname, p, max);
        else
            dbenv->errx(dbenv, DB_STR_A("0053", "%s: Greater than maximum value (%lu)", "%s %lu"),
                        p, max);
        return ERANGE;
    }
    *storep = val;
    return 0;
}
