#ifndef DB_LSN_H
#define DB_LSN_H

#include <stdbool.h>
#include <stdint.h>

/*
 * A DB_LSN has two parts, a fileid which identifies a specific file, and an
 * offset within that file.  The fileid is an unsigned 4-byte quantity that
 * uniquely identifies a file within the log directory -- currently a simple
 * counter inside the log.  The offset is also an unsigned 4-byte value.  The
 * log manager guarantees the offset is never more than 4 bytes by switching
 * to a new log file before the maximum length imposed by an unsigned 4-byte
 * offset is reached.
 */
struct __db_lsn { /* SHARED */
    uint32_t	file;		/* File ID. */
    uint32_t	offset;		/* File offset. */
};

typedef struct __db_lsn DB_LSN;

#if defined(__cplusplus)
extern "C" {
#endif

void lsn_set_zero(DB_LSN *lsn);
void lsn_set_init(DB_LSN *lsn);
void lsn_set_max(DB_LSN *lsn);
void lsn_set_not_logged(DB_LSN *lsn);

bool lsn_is_zero(DB_LSN lsn);
bool lsn_is_init(DB_LSN lsn);
bool lsn_is_max(DB_LSN lsn);
bool lsn_is_not_logged(DB_LSN lsn);

int log_compare (const DB_LSN *, const DB_LSN *);

#if defined(__cplusplus)
}
#endif

#endif
