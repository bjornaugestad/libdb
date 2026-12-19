#ifndef DB_TYPES_H
#define DB_TYPES_H

#include <stdint.h>

typedef uint32_t	db_timeout_t;	// Type of a timeout

// Region offsets are the difference between a pointer in a
// region and the region's base address. With private
// environments, both addresses are the result of
// calling malloc, and we can't assume anything about
// what malloc will return, so region offsets have to be
// able to hold differences between arbitrary pointers.
typedef	size_t	roff_t;

#endif // guard

