#ifndef DB_MSGBUF_H
#define DB_MSGBUF_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

struct __env;

/*
 * Structure used for callback message aggregation.
 *
 * Display values in XXX_stat_print calls.
 */
struct db_msgbuf {
    char *buf;			/* Heap allocated buffer. */
    char *cur;			/* Current end of message. */
    size_t len;			/* Allocated length of buffer. */
};

#if defined(__cplusplus)
extern "C" {
#endif

void db_msgbuf_init(struct db_msgbuf *mbp);
void db_msgbuf_clear(struct db_msgbuf *mbp);
void db_msgbuf_flush(const struct __env *env, struct db_msgbuf *mbp);
bool db_msgbuf_is_empty(const struct db_msgbuf *mbp);
const char *db_msgbuf_get_buf(const struct db_msgbuf *mbp);

void __db_msgadd(struct __env *env, struct db_msgbuf *mbp, const char *fmt, ...)
    __attribute__((__format__(__printf__, 3, 4)));
void __db_msgadd_ap(struct __env *env, struct db_msgbuf *mbp, const char *fmt, va_list ap);

#if defined(__cplusplus)
}
#endif

#endif // guard
