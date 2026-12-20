#include <time.h>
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
 *	Set the expire time given the time to live.
 */
void __clock_set_expires(struct __env *env, struct timespec *timespecp, db_timeout_t timeout)
{

    /*
     * If timespecp is set then it contains "now".  This avoids repeated
     * system calls to get the time.
     */
    if (!timespecisset(timespecp))
        __os_gettime(env, timespecp, CLOCK_MONOTONIC);

    /* Convert the microsecond timeout argument to a timespec. */
    struct timespec v = timeout_to_timespec(timeout);

    /* Add the timeout to "now". */
    timespecadd(timespecp, &v);
}

/*
 * determine if a timeout has expired.
 */
int __clock_expired(struct __env *env, struct timespec *now, struct timespec *timespecp)
{
    if (!timespecisset(timespecp))
        return 0;

    if (!timespecisset(now))
        __os_gettime(env, now, CLOCK_MONOTONIC);

    return timespec_cmp(now, timespecp) >= 0;
}
