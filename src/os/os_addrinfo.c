/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2006, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 * __os_getaddrinfo and __os_freeaddrinfo wrap the getaddrinfo and freeaddrinfo
 * calls, as well as the associated platform dependent error handling, mapping
 * the error return to a ANSI C/POSIX error return.
 */

int __os_getaddrinfo(ENV *env, const char *nodename, u_int port, const char *servname,
    const ADDRINFO *hints, ADDRINFO **res)
{
    int ret;

    if ((ret = getaddrinfo(nodename, servname, hints, res)) == 0)
        return 0;

    __db_errx(env, DB_STR_A("0153", "%s(%u): host lookup failed: %s", "%s %u %s"),
              nodename == NULL ? "" : nodename, port,
              gai_strerror(ret));
    return (__os_posix_err(ret));
}

void __os_freeaddrinfo(ENV *env __attribute__((unused)), ADDRINFO *ai)
{

    freeaddrinfo(ai);
}
