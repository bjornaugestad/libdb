#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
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
#include "dbinc/db_msgbuf.h"

void db_msgbuf_init(struct db_msgbuf *mbp)
{
    mbp->buf = NULL;
    mbp->cur = NULL;
    mbp->len = 0;
}

void db_msgbuf_clear(struct db_msgbuf *mbp)
{
    free(mbp->buf);
    db_msgbuf_init(mbp);
}

void db_msgbuf_flush(const struct __env *env, struct db_msgbuf *mbp)
{
    if (mbp->buf != NULL) {
        if (!db_msgbuf_is_empty(mbp))
            __db_msg(env, "%s", mbp->buf);
        db_msgbuf_clear(mbp);
    }
}

bool db_msgbuf_is_empty(const struct db_msgbuf *mbp)
{
    return mbp->cur == mbp->buf;
}

const char *db_msgbuf_get_buf(const struct db_msgbuf *mbp)
{
    return mbp->buf;
}

/*
 *	Aggregate a set of strings into a buffer for the callback API.
 */
void
__db_msgadd(struct __env *env, struct db_msgbuf *mbp, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    __db_msgadd_ap(env, mbp, fmt, ap);
    va_end(ap);
}

/*
 *	Aggregate a set of strings into a buffer for the callback API.
 */
void __db_msgadd_ap(struct __env *env, struct db_msgbuf *mbp, const char *fmt, va_list ap)
{
    size_t len, olen;
    char buf[2048]; /* !!!: END OF THE STACK DON'T TRUST SPRINTF. */

    len = (size_t)vsnprintf(buf, sizeof(buf), fmt, ap);

    /*
     * There's a heap buffer in the struct __env handle we use to aggregate the
     * message chunks.  We maintain a pointer to the buffer, the next slot
     * to be filled in in the buffer, and a total buffer length.
     */
    olen = (size_t)(mbp->cur - mbp->buf);
    if (olen + len >= mbp->len) {
        if (__os_realloc(env, mbp->len + len + 256, &mbp->buf))
            return;
        mbp->len += (len + 256);
        mbp->cur = mbp->buf + olen;
    }

    memcpy(mbp->cur, buf, len + 1);
    mbp->cur += len;
}
