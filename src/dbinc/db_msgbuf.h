#ifndef DB_MSGBUF_H
#define DB_MSGBUF_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

#include "dbinc/db_forwards.h"

/*
 * Structure used for callback message aggregation.
 *
 * Display values in XXX_stat_print calls.
 */
struct __db_msgbuf {
    char *buf;			/* Heap allocated buffer. */
    char *cur;			/* Current end of message. */
    size_t len;			/* Allocated length of buffer. */
};

#if defined(__cplusplus)
extern "C" {
#endif

void db_msgbuf_init(DB_MSGBUF *mbp);
void db_msgbuf_clear(DB_MSGBUF *mbp);
void db_msgbuf_flush(const ENV *env, DB_MSGBUF *mbp);
bool db_msgbuf_is_empty(const DB_MSGBUF *mbp);
const char *db_msgbuf_get_buf(const DB_MSGBUF *mbp);

void __db_msgadd(ENV *env, DB_MSGBUF *mbp, const char *fmt, ...)
    __attribute__((__format__(__printf__, 3, 4)));
void __db_msgadd_ap(ENV *env, DB_MSGBUF *mbp, const char *fmt, va_list ap);

#if defined(__cplusplus)
}
#endif

#endif // guard
