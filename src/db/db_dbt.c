#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#include "db.h"
#include "dbinc/db_dbt.h"

void dbt_set(DBT *dbt, const void *data, size_t size)
{
    dbt->data = (void *)data;
    dbt->size = (uint32_t)size;
}

void dbt_init(DBT *dbt, const void *data, size_t size)
{
    memset(dbt, 0, sizeof(*dbt));
    dbt_set(dbt, data, size);
}

/* Free the callback-allocated buffer, if necessary. */
void dbt_free_if_needed(DBT *dbt)
{
    if ((dbt->flags & DB_DBT_APPMALLOC) != 0) {
        free(dbt->data);
        dbt->flags &= ~(uint32_t)DB_DBT_APPMALLOC;
    }
}
