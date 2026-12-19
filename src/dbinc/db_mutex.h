#ifndef DB_MUTEX_H
#define DB_MUTEX_H

#include <stdint.h>

#include "dbinc/db_types.h"

/*
 * When mixed size addressing is supported mutexes need to be the same size
 * independent of the process address size is.
 */
typedef uintptr_t	db_mutex_t;

struct __db_mutex_stat { /* SHARED */
    /* The following fields are maintained in the region's copy. */
    uint32_t st_mutex_align;	/* Mutex alignment */
    uint32_t st_mutex_tas_spins;	/* Mutex test-and-set spins */
    uint32_t st_mutex_init;	/* Initial mutex count */
    uint32_t st_mutex_cnt;		/* Mutex count */
    uint32_t st_mutex_max;		/* Mutex max */
    uint32_t st_mutex_free;	/* Available mutexes */
    uint32_t st_mutex_inuse;	/* Mutexes in use */
    uint32_t st_mutex_inuse_max;	/* Maximum mutexes ever in use */

    /* The following fields are filled-in from other places. */
#ifndef __TEST_DB_NO_STATISTICS
    uintmax_t st_region_wait;	/* Region lock granted after wait. */
    uintmax_t st_region_nowait;	/* Region lock granted without wait. */
    roff_t	  st_regsize;		/* Region size. */
    roff_t	  st_regmax;		/* Region max. */
#endif
};

#endif // guard

