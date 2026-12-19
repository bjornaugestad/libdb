#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */
/*
 * Copyright (c) 1982, 1986, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 4. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	@(#)time.h	8.5 (Berkeley) 5/4/95
 * FreeBSD: src/sys/sys/time.h,v 1.65 2004/04/07 04:19:49 imp Exp
 */

#ifndef _DB_CLOCK_H_
#define _DB_CLOCK_H_

#include <stdbool.h>
#include <time.h>

#if defined(__cplusplus)
extern "C" {
#endif

static inline void timespecclear(struct timespec *ts)
{
    ts->tv_sec = 0;
    ts->tv_nsec = 0;
}

static inline int timespecisset(const struct timespec *ts)
{
    return ts->tv_sec != 0 || ts->tv_nsec != 0;
}

static inline int timespec_cmp(const struct timespec *a,
    const struct timespec *b)
{
    if (a->tv_sec != b->tv_sec)
        return a->tv_sec > b->tv_sec ? 1 : -1;

    return (a->tv_nsec > b->tv_nsec)
         - (a->tv_nsec < b->tv_nsec);
}

static inline void timespecadd(struct timespec *a,
    const struct timespec *b)
{
    a->tv_sec += b->tv_sec;
    a->tv_nsec += b->tv_nsec;

    if (a->tv_nsec >= 1000000000L) {
        a->tv_sec++;
        a->tv_nsec -= 1000000000L;
    }
}

static inline void timespecsub(struct timespec *a,
    const struct timespec *b)
{
    a->tv_sec -= b->tv_sec;
    a->tv_nsec -= b->tv_nsec;

    if (a->tv_nsec < 0) {
        a->tv_sec--;
        a->tv_nsec += 1000000000L;
    }
}

static inline void timespecset(struct timespec *ts,
    time_t sec, long nsec)
{
    ts->tv_sec = sec;
    ts->tv_nsec = nsec;
}


static inline struct timespec timeout_to_timespec(db_timeout_t us)
{
    struct timespec ts = {
        us / 1000000,
        (us % 1000000) * 1000L
    };

    return ts;
}

static inline db_timeout_t timespec_to_timeout(
    const struct timespec *ts, bool extra_usec)
{
    uint64_t us = (uint64_t)ts->tv_sec * 1000000
        + (uint64_t)(ts->tv_nsec / 1000);

    return (db_timeout_t)(us + extra_usec);
}

static inline void timespec_add_timeout(struct timespec *ts,
    db_timeout_t us)
{
    struct timespec delta = timeout_to_timespec(us);
    timespecadd(ts, &delta);
}

#if defined(__cplusplus)
}
#endif
#endif /* !_DB_CLOCK_H_ */
