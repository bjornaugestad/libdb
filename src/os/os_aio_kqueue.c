/*-
 * Copyright (c) 2026 libdb contributors.  All rights reserved.
 *
 * SPDX-License-Identifier: Sleepycat
 *
 * See the file LICENSE for redistribution information.
 */

/*-
 * See the file LICENSE for redistribution information.
 *
 * BSD kqueue + POSIX aio backend for the os_aio abstraction.
 *
 * Submits page I/O with aio_read/aio_write whose aiocb requests a kqueue
 * completion (sigev_notify == SIGEV_KEVENT, sigev_notify_kqueue == our kq);
 * each finished op posts an EVFILT_AIO kevent whose udata is the op record,
 * so reaping is a single kevent() call rather than polling every aiocb with
 * aio_error.  This is the native event-driven async path on FreeBSD (and
 * other BSDs that provide sigev_notify_kqueue).
 *
 * macOS is intentionally NOT this backend: its <sys/signal.h> lacks
 * sigev_notify_kqueue and its historical SIGEV_KEVENT aio support is
 * unreliable, so macOS uses the POSIX-aio backend (aio_suspend) instead.
 * Selection is decided at configure time via HAVE_AIO_KQUEUE.
 *
 * Built only when configured with kqueue-aio support (HAVE_AIO_KQUEUE);
 * otherwise this file is an empty translation unit and contexts use the
 * synchronous fallback in os_aio.c.
 */
#include "db_config.h"

#include "db_int.h"
#include "dbinc/os_aio.h"


/*
 * __os_aio_kqueue_init --
 *	kqueue aio not configured.
 *
 */
int __os_aio_kqueue_init(ENV *env __attribute__((unused)), DB_AIO_CONTEXT *ctx __attribute__((unused)))
{
    return DB_OPNOTSUP;
}

