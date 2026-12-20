#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#ifndef DB_DISTAB_H
#define DB_DISTAB_H

#include <stddef.h>
#include "dbinc/db_forwards.h"
#include "dbinc/db_recops.h"

/*
 * Dispatch structure for recovery, log verification and print routines. Since
 * internal and external routines take different arguments (ENV versus DB_ENV),
 * we need something more elaborate than a single pointer and size.
 */
struct __db_distab {
    int   (**int_dispatch) (struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
    size_t	int_size;
    int   (**ext_dispatch) (DB_ENV *, struct db_dbt *, struct db_lsn *, db_recops);
    size_t	ext_size;
};

#endif // guard
