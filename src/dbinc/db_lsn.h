#ifndef DB_LSN_H
#define DB_LSN_H

#include <stdbool.h>
#include <stdint.h>

/*
 * A struct db_lsn has two parts, a fileid which identifies a specific file, and an
 * offset within that file.  The fileid is an unsigned 4-byte quantity that
 * uniquely identifies a file within the log directory -- currently a simple
 * counter inside the log.  The offset is also an unsigned 4-byte value.  The
 * log manager guarantees the offset is never more than 4 bytes by switching
 * to a new log file before the maximum length imposed by an unsigned 4-byte
 * offset is reached.
 */
struct db_lsn { /* SHARED */
    uint32_t	file;		/* File ID. */
    uint32_t	offset;		/* File offset. */
};


#if defined(__cplusplus)
extern "C" {
#endif

void lsn_set_zero(struct db_lsn *lsn);
void lsn_set_init(struct db_lsn *lsn);
void lsn_set_max(struct db_lsn *lsn);
void lsn_set_not_logged(struct db_lsn *lsn);

bool lsn_is_zero(struct db_lsn lsn);
bool lsn_is_init(struct db_lsn lsn);
bool lsn_is_max(struct db_lsn lsn);
bool lsn_is_not_logged(struct db_lsn lsn);

int log_compare (const struct db_lsn *, const struct db_lsn *);

#if defined(__cplusplus)
}
#endif

#endif
