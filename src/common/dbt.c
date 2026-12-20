#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Take a copy of the user's data, if a callback is supplied.
 */
int __dbt_usercopy(struct __env *env, struct db_dbt *dbt)
{
    int ret;

    if (dbt == NULL || !f_isset(dbt->flags, DB_DBT_USERCOPY) || dbt->size == 0 || dbt->data != NULL)
        return 0;

    void *buf = NULL;
    if ((ret = __os_umalloc(env, dbt->size, &buf)) != 0 ||
        (ret = env->dbt_usercopy(dbt, 0, buf, dbt->size, DB_USERCOPY_GETDATA)) != 0)
        goto err;
    dbt->data = buf;

    return 0;

err:
    if (buf != NULL) {
        free(buf);
        dbt->data = NULL;
    }

    return ret;
}
