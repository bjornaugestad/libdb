#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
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
 * Asynchronous I/O abstraction -- generic layer + synchronous backend.
 *
 * The synchronous backend performs each submitted op inline and invokes its
 * completion immediately; it is the behaviour-preserving default and the
 * fallback when no platform async backend (io_uring/kqueue/POSIX aio) is
 * available or enabled.  Platform backends plug in via DB_AIO_BACKEND.
 */
#include "db_config.h"

#include "db_int.h"
#include "dbinc/os_aio.h"

/*
 *	Create an AIO context.  Selects a platform backend if one is available
 *	and enabled, else uses the synchronous fallback.
 */
int __os_aio_create(struct __env *env, uint32_t depth, DB_AIO_CONTEXT **ctxp)
{
    DB_AIO_CONTEXT *ctx;
    int ret;

    *ctxp = NULL;
    ctx = calloc(1, sizeof(DB_AIO_CONTEXT));
    ret = 0;
    if (ctx == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(DB_AIO_CONTEXT)));
        return ret;
    }
    ctx->depth = depth == 0 ? DB_AIO_DEFAULT_DEPTH : depth;
    ctx->backend = NULL; /* synchronous fallback */
    ctx->priv = NULL;
    ctx->inflight = 0;

    /*
     * The exclusive-use latch (see dbinc/os_aio.h).  If it cannot be
     * allocated we do NOT return a context: an unserialized context
     * cross-reaps between concurrent __memp_sync_int callers, which is a
     * false durable frontier, so no async writeback is the safe answer.
     */
    if ((ret = __mutex_alloc(env, MTX_MPOOL_AIO, DB_MUTEX_PROCESS_ONLY, &ctx->mtx_aio)) != 0) {
        free(ctx);
        return ret;
    }

    /*
     * Probe and install a platform backend in preference order; on
     * failure the context stays on the synchronous fallback
     * (backend == NULL).  Native file-completion engines first
     * (io_uring on Linux, kqueue+aio on BSD), then
     * POSIX aio (Solaris/illumos, macOS), then the portable thread-pool
     * offload as the last-resort async path.
     */
#ifdef HAVE_IO_URING
    if (ctx->backend == NULL)
        (void)__os_aio_uring_init(env, ctx);
#endif
#ifdef HAVE_AIO_POSIX
    if (ctx->backend == NULL)
        (void)__os_aio_posix_init(env, ctx);
#endif
#ifdef HAVE_AIO_THREADPOOL
    if (ctx->backend == NULL)
        (void)__os_aio_pool_init(env, ctx);
#endif
    *ctxp = ctx;
    return 0;
}

/*
 *	Submit one op.  The synchronous backend performs it now and runs the
 *	completion inline; a real backend queues it for later reaping.
 */
int __os_aio_submit(struct __env *env, DB_AIO_CONTEXT *ctx, DB_AIO_OP *aio)
{

    if (ctx->backend != NULL)
        return (ctx->backend->submit(env, ctx, aio));

    /* Synchronous fallback: do the I/O now, complete inline. */
    size_t nio = 0;
    int ret = __os_io(env, aio->op, aio->fhp, aio->pgno, aio->pagesize, 0, aio->pagesize,
                  (uint8_t *)aio->buf, &nio);
    if (aio->done != NULL)
        aio->done(env, aio->cookie, ret);
    return ret;
}

/*
 *	Reap up to "max" completions (max < 0 means all ready).  For the
 *	synchronous backend there is never anything outstanding.
 */
int __os_aio_reap(struct __env *env, DB_AIO_CONTEXT *ctx, int max, int wait)
{
    if (ctx->backend != NULL)
        return (ctx->backend->reap(env, ctx, max, wait));

    /* Synchronous fallback: nothing is ever outstanding. */
    return 0;
}

/*
 *	Tear down an AIO context.
 */
int __os_aio_destroy(struct __env *env, DB_AIO_CONTEXT *ctx)
{

    int ret = 0;
    if (ctx == NULL)
        return 0;
    if (ctx->backend != NULL && ctx->backend->destroy != NULL)
        ret = ctx->backend->destroy(env, ctx);
    (void)__mutex_free(env, &ctx->mtx_aio);
    free(ctx);
    return ret;
}

/*
 *	Return 1 if a real (non-synchronous) async backend is active.
 */
int __os_aio_available(struct __env *env __attribute__((unused)))
{
    return 0; /* overridden per-context; see __os_aio_ctx_available */
}

/*
 *	Return 1 if the given context has a real (async) backend.
 *
 * Declared in dbinc/os_aio.h: int __os_aio_ctx_available (DB_AIO_CONTEXT *);
 */
int __os_aio_ctx_available(DB_AIO_CONTEXT *ctx)
{
    return ctx != NULL && ctx->backend != NULL;
}
