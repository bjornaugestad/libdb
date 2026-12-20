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

#endif // guard

