#ifndef DB_DBT_H
#define DB_DBT_H

#include <stddef.h>
#include "dbinc/db_forwards.h"

#if defined(__cplusplus)
extern "C" {
#endif

void dbt_set(DBT *dbt, const void *data, size_t size);
void dbt_init(DBT *dbt, const void *data, size_t size);
void dbt_free_if_needed(DBT *dbt);

#if defined(__cplusplus)
}
#endif

#endif
