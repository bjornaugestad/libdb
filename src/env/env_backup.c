/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2011, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

static int __env_backup_alloc(DB_ENV *);

static int __env_backup_alloc(DB_ENV *dbenv)
{
    ENV *env;

    env = dbenv->env;
    if (env->backup_handle != NULL)
        return 0;
    return (__os_calloc(env, 1, sizeof(*env->backup_handle), &env->backup_handle));
}

int __env_get_backup_config(DB_ENV *dbenv, DB_BACKUP_CONFIG config, uint32_t *valuep)
{
    DB_BACKUP *backup;

    backup = dbenv->env->backup_handle;
    if (backup == NULL)
        return EINVAL;

    switch (config) {
    case DB_BACKUP_WRITE_DIRECT:
        *valuep = backup_isset_flags(backup, BACKUP_WRITE_DIRECT);
        break;

    case DB_BACKUP_READ_COUNT:
        *valuep = backup->read_count;
        break;

    case DB_BACKUP_READ_SLEEP:
        *valuep = backup->read_sleep;
        break;

    case DB_BACKUP_SIZE:
        *valuep = backup->size;
        break;
    }
    return 0;
}

int __env_set_backup_config(DB_ENV *dbenv, DB_BACKUP_CONFIG config, uint32_t value)
{
    DB_BACKUP *backup;
    int ret;

    if ((ret = __env_backup_alloc(dbenv)) != 0)
        return ret;

    backup = dbenv->env->backup_handle;
    switch (config) {
    case DB_BACKUP_WRITE_DIRECT:
        if (value == 0)
            backup_clear_flags(backup, BACKUP_WRITE_DIRECT);
        else
            backup_set_flags(backup, BACKUP_WRITE_DIRECT);
        break;

    case DB_BACKUP_READ_COUNT:
        backup->read_count = value;
        break;

    case DB_BACKUP_READ_SLEEP:
        backup->read_sleep = value;
        break;

    case DB_BACKUP_SIZE:
        backup->size = value;
        break;
    }

    return 0;
}

int __env_get_backup_callbacks(DB_ENV *dbenv,
    int (**openp)(DB_ENV *, const char *, const char *, void **),
    int (**writep)(DB_ENV *, uint32_t, uint32_t, uint32_t, uint8_t *, void *),
    int (**closep)(DB_ENV *, const char *, void *))
{
    DB_BACKUP *backup;

    backup = dbenv->env->backup_handle;
    if (backup == NULL)
        return EINVAL;

    *openp = backup->open;
    *writep = backup->write;
    *closep = backup->close;
    return 0;
}

int __env_set_backup_callbacks(DB_ENV *dbenv,
    int (*open_func)(DB_ENV *, const char *, const char *, void **),
    int (*write_func)(DB_ENV *, uint32_t, uint32_t, uint32_t, uint8_t *, void *),
    int (*close_func)(DB_ENV *, const char *, void *))
{
    DB_BACKUP *backup;
    int ret;

    if ((ret = __env_backup_alloc(dbenv)) != 0)
        return ret;

    backup = dbenv->env->backup_handle;
    backup->open = open_func;
    backup->write = write_func;
    backup->close = close_func;
    return 0;
}
