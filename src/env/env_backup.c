#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2011, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

static int __env_backup_alloc(DB_ENV *dbenv)
{

    struct __env *env = dbenv->env;
    if (env->env_backup_handle != NULL)
        return 0;
    env->env_backup_handle = calloc(1, sizeof(*env->env_backup_handle));
    if (env->env_backup_handle == NULL) {
        int ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)1,
                 sizeof(*env->env_backup_handle));
        return ret;
    }
    return 0;
}

int __env_get_backup_config(DB_ENV *dbenv, DB_BACKUP_CONFIG config, uint32_t *valuep)
{

    DB_BACKUP *backup = dbenv->env->env_backup_handle;
    if (backup == NULL)
        return EINVAL;

    switch (config) {
    case DB_BACKUP_WRITE_DIRECT:
        *valuep = backup_isset_flags(backup, BACKUP_WRITE_DIRECT);
        break;

    case DB_BACKUP_READ_COUNT:
        *valuep = backup->dbb_read_count;
        break;

    case DB_BACKUP_READ_SLEEP:
        *valuep = backup->dbb_read_sleep;
        break;

    case DB_BACKUP_SIZE:
        *valuep = backup->dbb_size;
        break;
    }
    return 0;
}

int __env_set_backup_config(DB_ENV *dbenv, DB_BACKUP_CONFIG config, uint32_t value)
{
    int ret;

    ret = __env_backup_alloc(dbenv);
    if (ret != 0)
        return ret;

    DB_BACKUP *backup = dbenv->env->env_backup_handle;
    switch (config) {
    case DB_BACKUP_WRITE_DIRECT:
        if (value == 0)
            backup_clear_flags(backup, BACKUP_WRITE_DIRECT);
        else
            backup_set_flags(backup, BACKUP_WRITE_DIRECT);
        break;

    case DB_BACKUP_READ_COUNT:
        backup->dbb_read_count = value;
        break;

    case DB_BACKUP_READ_SLEEP:
        backup->dbb_read_sleep = value;
        break;

    case DB_BACKUP_SIZE:
        backup->dbb_size = value;
        break;
    }

    return 0;
}

int __env_get_backup_callbacks(DB_ENV *dbenv,
    int (**openp)(DB_ENV *, const char *, const char *, void **),
    int (**writep)(DB_ENV *, uint32_t, uint32_t, uint32_t, uint8_t *, void *),
    int (**closep)(DB_ENV *, const char *, void *))
{

    DB_BACKUP *backup = dbenv->env->env_backup_handle;
    if (backup == NULL)
        return EINVAL;

    *openp = backup->dbb_open;
    *writep = backup->dbb_write;
    *closep = backup->dbb_close;
    return 0;
}

int __env_set_backup_callbacks(DB_ENV *dbenv,
    int (*open_func)(DB_ENV *, const char *, const char *, void **),
    int (*write_func)(DB_ENV *, uint32_t, uint32_t, uint32_t, uint8_t *, void *),
    int (*close_func)(DB_ENV *, const char *, void *))
{
    int ret;

    ret = __env_backup_alloc(dbenv);
    if (ret != 0)
        return ret;

    DB_BACKUP *backup = dbenv->env->env_backup_handle;
    backup->dbb_open = open_func;
    backup->dbb_write = write_func;
    backup->dbb_close = close_func;
    return 0;
}
