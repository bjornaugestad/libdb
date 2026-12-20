#include <errno.h>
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

#include <sched.h>

/*
 *	Pause the thread of control.
 */
static void __os_sleep(
    struct __env *env,
    unsigned long secs,
    unsigned long usecs) /* Seconds and microseconds. */
{
    struct timeval t;
    int ret;

    /*
     * Sheer raving paranoia -- don't select for 0 time, in case some
     * implementation doesn't yield the processor in that case.
     */
    t.tv_sec = (long)secs;
    t.tv_usec = (long)usecs + 1;

    /*
     * We don't catch interrupts and restart the system call here, unlike
     * other Berkeley struct db system calls.  This may be a user attempting to
     * interrupt a sleeping struct db utility (for example, db_checkpoint), and
     * we want the utility to see the signal and quit.  This assumes it's
     * always OK for struct db to sleep for less time than originally scheduled.
     */
    if (select(0, NULL, NULL, NULL, &t) == -1) {
        ret = errno;
        if (ret != EINTR)
            __db_syserr(env, ret, DB_STR("0167", "select"));
    }
}

/*
 *	Yield the processor, optionally pausing until running again.
 */
void __os_yield(
    struct __env *env,
    unsigned long secs,
    unsigned long usecs) /* Seconds and microseconds. */
{
    /*
     * Don't require the values be normalized (some operating systems
     * return an error if the usecs argument to select is too large).
     */
    for (; usecs >= US_PER_SEC; usecs -= US_PER_SEC)
        ++secs;

    if (DB_GLOBAL(gl_j_yield) != NULL) {
        (void)DB_GLOBAL(gl_j_yield)(secs, usecs);
        return;
    }

    /*
     * Yield the processor so other processes or threads can run.  Use
     * the local yield call if not pausing, otherwise call the select
     * function.
     */
    if (secs != 0 || usecs != 0)
        __os_sleep(env, secs, usecs);
    else {
#if   defined(HAVE_PTHREAD_YIELD)
        pthread_yield();
#else
        (void)sched_yield();
#endif
    }
}
