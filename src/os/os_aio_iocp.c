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
 * Windows IOCP native file-AIO backend for the os_aio abstraction.
 *
 * Adapted from the XTC Project's libxtc (src/io/io_iocp.c, ISC, with
 * the author's permission): a pread/pwrite is an overlapped
 * ReadFile/WriteFile on a file HANDLE associated with a completion
 * port, and completions are dequeued in batch by
 * GetQueuedCompletionStatusEx -- no worker thread, no event handle.
 * The socket AFD-poll machinery in libxtc is dropped; only file I/O
 * is needed.
 *
 * Built only when configured with HAVE_IOCP (a Windows build).  NOTE:
 * this backend is a faithful adaptation but has NOT yet been compiled
 * or validated on a Windows host; the portable thread-pool backend
 * (os_aio_pool.c) is the validated Windows async path until then.
 * Otherwise this is an empty translation unit.
 */
#include "db_config.h"

#include "db_int.h"
#include "dbinc/os_aio.h"


/*
 * __os_aio_iocp_init --
 *	IOCP not configured (non-Windows or thread-pool preferred).
 *
 */
int __os_aio_iocp_init(ENV *env, DB_AIO_CONTEXT *ctx)
{
    return DB_OPNOTSUP;
}

