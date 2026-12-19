#ifndef DB_MSGBUF_H
#define DB_MSGBUF_H

#include <stddef.h>

/*
 * Structure used for callback message aggregation.
 *
 * Display values in XXX_stat_print calls.
 */
typedef struct __db_msgbuf {
    char *buf;			/* Heap allocated buffer. */
    char *cur;			/* Current end of message. */
    size_t len;			/* Allocated length of buffer. */
} DB_MSGBUF;

#define	DB_MSGBUF_INIT(a) do {	\
    (a)->buf = (a)->cur = NULL;	\
    (a)->len = 0;				\
} while (0)

#define	DB_MSGBUF_FLUSH(env, a) do {					\
    if ((a)->buf != NULL) {						\
        if ((a)->cur != (a)->buf)				\
            __db_msg(env, "%s", (a)->buf);			\
        free((a)->buf);				\
        DB_MSGBUF_INIT(a);					\
    }								\
} while (0)

#endif // guard

