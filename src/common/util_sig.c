/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2000, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include <signal.h>

#include "db_config.h"

#include "db_int.h"

static int interrupt;
static void set_signal(int, int);
static void signal_handler(int);

/*
 *	Interrupt signal handler.
 */
static void signal_handler(int signo)
{
#ifndef HAVE_SIGACTION
    /* Assume signal() is unreliable and reset it, first thing. */
    set_signal(signo, 0);
#endif
    /* Some systems don't pass in the correct signal value -- check. */
    if ((interrupt = signo) == 0)
        interrupt = SIGINT;
}

static void set_signal(int s, int is_dflt)
{
    /*
     * Use sigaction if it's available, otherwise use signal().
     */
#ifdef HAVE_SIGACTION
    struct sigaction sa, osa;

    sa.sa_handler = is_dflt ? SIG_DFL : signal_handler;
    (void)sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    (void)sigaction(s, &sa, &osa);
#else
    (void)signal(s, is_dflt ? SIG_DFL : signal_handler);
#endif
}

void __db_util_siginit(void)
{
    /*
     * Initialize the set of signals for which we want to clean up.
     * Generally, we try not to leave the shared regions locked if
     * we can.
     */
#ifdef SIGHUP
    set_signal(SIGHUP, 0);
#endif
#ifdef SIGINT
    set_signal(SIGINT, 0);
#endif
#ifdef SIGPIPE
    set_signal(SIGPIPE, 0);
#endif
#ifdef SIGTERM
    set_signal(SIGTERM, 0);
#endif
}

/*
 *	Return if interrupted.
 */
int __db_util_interrupted(void)
{
    return interrupt != 0;
}

void __db_util_sigresend(void)
{
    /* Resend any caught signal. */
    if (interrupt != 0) {
        set_signal(interrupt, 1);

        (void)raise(interrupt);
        /* NOTREACHED */
    }
}
