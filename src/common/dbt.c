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
int __dbt_usercopy(ENV *env, DBT *dbt)
{
    void *buf;
    int ret;

    if (dbt == NULL || !f_isset((dbt)->flags, DB_DBT_USERCOPY) || dbt->size == 0 || dbt->data != NULL)
        return 0;

    buf = NULL;
    if ((ret = __os_umalloc(env, dbt->size, &buf)) != 0 ||
        (ret = env->dbt_usercopy(dbt, 0, buf, dbt->size, DB_USERCOPY_GETDATA)) != 0)
        goto err;
    dbt->data = buf;

    return 0;

err:
    if (buf != NULL) {
        __os_ufree(env, buf);
        dbt->data = NULL;
    }

    return ret;
}

/*
 *	Free a copy of the user's data, if necessary.
 */
void __dbt_userfree(ENV *env, DBT *key, DBT *pkey, DBT *data)
{
    if (key != NULL && f_isset((key)->flags, DB_DBT_USERCOPY) && key->data != NULL) {
        __os_ufree(env, key->data);
        key->data = NULL;
    }
    if (pkey != NULL && f_isset((pkey)->flags, DB_DBT_USERCOPY) && pkey->data != NULL) {
        __os_ufree(env, pkey->data);
        pkey->data = NULL;
    }
    if (data != NULL && f_isset((data)->flags, DB_DBT_USERCOPY) && data->data != NULL) {
        __os_ufree(env, data->data);
        data->data = NULL;
    }
}
