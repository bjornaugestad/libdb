/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2001, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include <time.h>

#ifdef HAVE_DST
#include "sim_os.h" /* DST clock-skew hook (--enable-dst only). */
#endif

/*
 *	Return the current time-of-day clock in seconds and nanoseconds.
 */
void __os_gettime(ENV *env, struct timespec *tp,
    clockid_t clock_id __attribute__((unused)))
{
    int ret;

    RETRY_CHK(clock_gettime(CLOCK_REALTIME, tp), ret);
    if (ret != 0) {
        __db_syserr(env, ret, "%s", "clock_gettime");
        (void)__env_panic(env, __os_posix_err(ret));
        return;
    }

#ifdef HAVE_DST
    /*
     * DST clock-skew / time-jump fault: when a sim armed the knob, apply
     * the seeded skew (fixed offset + jitter + occasional forward/BACKWARD
     * jump) to the reading BDB is about to return.  This is the single
     * seam every time-dependent decision (lock/txn timeout deadlines, the
     * deadlock detector's expiry scan, checkpoint scheduling, replication
     * lease/election timers) reads "now" through.  A no-op when no sim is
     * running; compiled out entirely without --enable-dst (zero overhead).
     */
    __db_sim_clock_hook(tp, clock_id == CLOCK_MONOTONIC);
#endif
}
