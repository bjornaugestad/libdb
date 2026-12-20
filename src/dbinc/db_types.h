#ifndef DB_TYPES_H
#define DB_TYPES_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/* Basic types exported by the API. */
typedef size_t db_size_t;
typedef ssize_t db_ssize_t;
typedef int64_t db_seq_t;
typedef pthread_t db_threadid_t;
typedef uint32_t db_pgno_t; /* Page number type. */
typedef uint16_t db_indx_t; /* Page offset type. */
typedef uint32_t db_recno_t; /* Record number type. */

typedef uintptr_t db_mutex_t;

typedef uint32_t db_timeout_t; /* Type of a timeout. */

// Region offsets are the difference between a pointer in a
// region and the region's base address. With private
// environments, both addresses are the result of
// calling malloc, and we can't assume anything about
// what malloc will return, so region offsets have to be
// able to hold differences between arbitrary pointers.
typedef size_t roff_t;

/*
 * Simple R/W lock modes and for multi-granularity intention locking.
 *
 * !!!
 * These values are NOT random, as they are used as an index into the lock
 * conflict matrices (DB_LOCK_IWRITE = 4 and DB_LOCK_IREAD = 5).
 */
typedef enum {
    DB_LOCK_NG=0,			/* Not granted. */
    DB_LOCK_READ=1,			/* Shared/read. */
    DB_LOCK_WRITE=2,		/* Exclusive/write. */
    DB_LOCK_WAIT=3,			/* Wait for event */
    DB_LOCK_IWRITE=4,		/* Intent exclusive/write. */
    DB_LOCK_IREAD=5,		/* Intent to share/read. */
    DB_LOCK_IWR=6,			/* Intent to read and write. */
    DB_LOCK_READ_UNCOMMITTED=7,	/* Degree 1 isolation. */
    DB_LOCK_WWRITE=8,		/* Was Written. */
    DB_LOCK_SIREAD=9		/* Snapshot isolation read (SSI). */
} db_lockmode_t;

/*
 * Request types.
 */
typedef enum {
    DB_LOCK_DUMP=0,			/* Display held locks. */
    DB_LOCK_GET=1,			/* Get the lock. */
    DB_LOCK_GET_TIMEOUT=2,		/* Get lock with a timeout. */
    DB_LOCK_INHERIT=3,		/* Pass locks to parent. */
    DB_LOCK_PUT=4,			/* Release the lock. */
    DB_LOCK_PUT_ALL=5,		/* Release locker's locks. */
    DB_LOCK_PUT_OBJ=6,		/* Release locker's locks on obj. */
    DB_LOCK_PUT_READ=7,		/* Release locker's read locks. */
    DB_LOCK_TIMEOUT=8,		/* Force a txn to timeout. */
    DB_LOCK_TRADE=9,		/* Trade locker ids on a lock. */
    DB_LOCK_UPGRADE_WRITE=10	/* Upgrade writes for dirty reads. */
} db_lockop_t;

/*
 * Status of a lock.
 */
typedef enum  {
    DB_LSTAT_ABORTED=1,		/* Lock belongs to an aborted txn. */
    DB_LSTAT_EXPIRED=2,		/* Lock has expired. */
    DB_LSTAT_FREE=3,		/* Lock is unallocated. */
    DB_LSTAT_HELD=4,		/* Lock is currently held. */
    DB_LSTAT_PENDING=5,		/* Lock was waiting and has been
                     * promoted; waiting for the owner
                     * to run and upgrade it to held. */
    DB_LSTAT_WAITING=6		/* Lock is on the wait queue. */
} db_status_t;

#endif // guard

