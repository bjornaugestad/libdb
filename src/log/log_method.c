#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include "dbinc/log.h"

bool env_is_recovering(const struct __env *env)
{
    return env->env_lg_handle != NULL &&
        (env->env_lg_handle->flags & DBLOG_RECOVER) != 0;
}

/*
 *	Log specific initialization of the DB_ENV structure.
 */
int __log_env_create(DB_ENV *dbenv)
{
    /*
     * !!!
     * Our caller has not yet had the opportunity to reset the panic
     * state or turn off mutex locking, and so we can neither check
     * the panic state or acquire a mutex in the DB_ENV create path.
     */
    dbenv->lg_bsize = 0;
    dbenv->lg_regionmax = 0;

    return 0;
}

/*
 *	Log specific destruction of the DB_ENV structure.
 */
void __log_env_destroy(DB_ENV *dbenv __attribute__((unused)))
{
}

int __log_get_lg_bsize(DB_ENV *dbenv, uint32_t *lg_bsizep)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_logging_on(env))
        return __env_not_config(env, "DB_ENV->get_lg_bsize", DB_INIT_LOG);

    if (env_logging_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *lg_bsizep = ((LOG *)env->env_lg_handle->reginfo.primary)->buffer_size;
    } else
        *lg_bsizep = dbenv->lg_bsize;
    return 0;
}

/*
 *	DB_ENV->set_lg_bsize.
 */
int __log_set_lg_bsize(DB_ENV *dbenv, uint32_t lg_bsize)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lg_bsize", 1);

    dbenv->lg_bsize = lg_bsize;
    return 0;
}

int __log_get_lg_filemode(DB_ENV *dbenv, int *lg_modep)
{
    DB_LOG *dblp;
    DB_THREAD_INFO *ip;

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_logging_on(env))
        return __env_not_config(env, "DB_ENV->get_lg_filemode", DB_INIT_LOG);

    if (env_logging_on(env)) {
        dblp = env->env_lg_handle;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        LOG_SYSTEM_LOCK(env);
        *lg_modep = ((LOG *)dblp->reginfo.primary)->filemode;
        LOG_SYSTEM_UNLOCK(env);
        env_leave(env, ip);
    } else
        *lg_modep = dbenv->lg_filemode;

    return 0;
}

/*
 *	DB_ENV->set_lg_filemode.
 */
int __log_set_lg_filemode(DB_ENV *dbenv, int lg_mode)
{
    DB_LOG *dblp;
    DB_THREAD_INFO *ip;
    LOG *lp;

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_logging_on(env))
        return __env_not_config(env, "DB_ENV->set_lg_filemode", DB_INIT_LOG);

    if (env_logging_on(env)) {
        dblp = env->env_lg_handle;
        lp = dblp->reginfo.primary;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        LOG_SYSTEM_LOCK(env);
        lp->filemode = lg_mode;
        LOG_SYSTEM_UNLOCK(env);
        env_leave(env, ip);
    } else
        dbenv->lg_filemode = lg_mode;

    return 0;
}

int __log_get_lg_max(DB_ENV *dbenv, uint32_t *lg_maxp)
{
    DB_LOG *dblp;
    DB_THREAD_INFO *ip;

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_logging_on(env))
        return __env_not_config(env, "DB_ENV->get_lg_max", DB_INIT_LOG);

    if (env_logging_on(env)) {
        dblp = env->env_lg_handle;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        LOG_SYSTEM_LOCK(env);
        *lg_maxp = ((LOG *)dblp->reginfo.primary)->log_nsize;
        LOG_SYSTEM_UNLOCK(env);
        env_leave(env, ip);
    } else
        *lg_maxp = dbenv->lg_size;

    return 0;
}

/*
 *	DB_ENV->set_lg_max.
 */
int __log_set_lg_max(DB_ENV *dbenv, uint32_t lg_max)
{
    DB_LOG *dblp;
    DB_THREAD_INFO *ip;
    LOG *lp;

    struct __env *env = dbenv->env;
    int ret = 0;

    if (env_open_called(env) && !env_logging_on(env))
        return __env_not_config(env, "DB_ENV->set_lg_max", DB_INIT_LOG);

    if (env_logging_on(env)) {
        dblp = env->env_lg_handle;
        lp = dblp->reginfo.primary;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        ret = __log_check_sizes(env, lg_max, 0);
        if (ret == 0) {
            LOG_SYSTEM_LOCK(env);
            lp->log_nsize = lg_max;
            LOG_SYSTEM_UNLOCK(env);
        }
        env_leave(env, ip);
    } else
        dbenv->lg_size = lg_max;

    return ret;
}

int __log_get_lg_regionmax(DB_ENV *dbenv, uint32_t *lg_regionmaxp)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_logging_on(env))
        return __env_not_config(env, "DB_ENV->get_lg_regionmax", DB_INIT_LOG);

    if (env_logging_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *lg_regionmaxp = ((LOG *)env->env_lg_handle->reginfo.primary)->regionmax;
    } else
        *lg_regionmaxp = dbenv->lg_regionmax;
    return 0;
}

/*
 *	DB_ENV->set_lg_regionmax.
 */
int __log_set_lg_regionmax(DB_ENV *dbenv, uint32_t lg_regionmax)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_lg_regionmax", 1);

    /* Let's not be silly. */
    if (lg_regionmax != 0 && lg_regionmax < LG_BASE_REGION_SIZE) {
        __db_errx(env, DB_STR_A("2569", "log region size must be >= %d", "%d"),
                  LG_BASE_REGION_SIZE);
        return EINVAL;
    }

    dbenv->lg_regionmax = lg_regionmax;
    return 0;
}

int __log_get_lg_dir(DB_ENV *dbenv, const char **dirp)
{
    *dirp = dbenv->db_log_dir;
    return 0;
}

/*
 *	DB_ENV->set_lg_dir.
 */
int __log_set_lg_dir(DB_ENV *dbenv, const char *dir)
{

    struct __env *env = dbenv->env;

    if (dbenv->db_log_dir != NULL)
        free(dbenv->db_log_dir);
    return (__os_strdup(env, dir, &dbenv->db_log_dir));
}

/*
 *	DB_ENV->get_flags.
 */
void __log_get_flags(DB_ENV *dbenv, uint32_t *flagsp)
{
    DB_LOG *dblp;

    struct __env *env = dbenv->env;

    if ((dblp = env->env_lg_handle) == NULL)
        return;

    LOG *lp = dblp->reginfo.primary;

    uint32_t flags = *flagsp;
    if (lp->db_log_autoremove)
        flags_set(&flags, DB_LOG_AUTO_REMOVE);
    else
        flags_clear(&flags, DB_LOG_AUTO_REMOVE);
    if (lp->db_log_inmemory)
        flags_set(&flags, DB_LOG_IN_MEMORY);
    else
        flags_clear(&flags, DB_LOG_IN_MEMORY);
    *flagsp = flags;
}

/*
 *	DB_ENV->set_flags.
 */
void __log_set_flags(struct __env *env, uint32_t flags, int on)
{
    DB_LOG *dblp;

    if ((dblp = env->env_lg_handle) == NULL)
        return;

    LOG *lp = dblp->reginfo.primary;

    if (flags_isset(flags, DB_LOG_AUTO_REMOVE))
        lp->db_log_autoremove = on ? 1 : 0;
    if (flags_isset(flags, DB_LOG_IN_MEMORY))
        lp->db_log_inmemory = on ? 1 : 0;
}

/*
 * List of flags we can handle here.  DB_LOG_INMEMORY must be
 * processed before creating the region, leave it out for now.
 */
#undef OK_FLAGS
#define OK_FLAGS                                                                                   \
    (DB_LOG_AUTO_REMOVE | DB_LOG_DIRECT | DB_LOG_DSYNC | DB_LOG_IN_MEMORY | DB_LOG_ZERO)
static const FLAG_MAP LogMap[] = {{DB_LOG_AUTO_REMOVE, DBLOG_AUTOREMOVE},
                                  {DB_LOG_DIRECT, DBLOG_DIRECT},
                                  {DB_LOG_DSYNC, DBLOG_DSYNC},
                                  {DB_LOG_IN_MEMORY, DBLOG_INMEMORY},
                                  {DB_LOG_ZERO, DBLOG_ZERO}};
/*
 *	Configure the logging subsystem.
 */
int __log_get_config(DB_ENV *dbenv, uint32_t which, int *onp)
{
    uint32_t flags;

    struct __env *env = dbenv->env;
    if (fld_isset(which, ~OK_FLAGS))
        return (__db_ferr(env, "DB_ENV->log_get_config", 0));
    DB_LOG *dblp = env->env_lg_handle;
    if (env_open_called(env) && dblp == NULL)
        return __env_not_config(env, "DB_ENV->log_get_config", DB_INIT_LOG);

    if (env_logging_on(env)) {
        __env_fetch_flags(LogMap, sizeof(LogMap), &dblp->flags, &flags);
        __log_get_flags(dbenv, &flags);
    } else
        flags = dbenv->lg_flags;

    if (flags_isset(flags, which))
        *onp = 1;
    else
        *onp = 0;

    return 0;
}

/*
 *	Configure the logging subsystem.
 */
int __log_set_config(DB_ENV *dbenv, uint32_t flags, int on)
{
    return (__log_set_config_int(dbenv, flags, on, 0));
}
/*
 *	Configure the logging subsystem.
 */
int __log_set_config_int(DB_ENV *dbenv, uint32_t flags, int on, int in_open)
{
    uint32_t mapped_flags;

    struct __env *env = dbenv->env;
    DB_LOG *dblp = env->env_lg_handle;
    if (fld_isset(flags, ~OK_FLAGS))
        return (__db_ferr(env, "DB_ENV->log_set_config", 0));
    if (env_open_called(env) && dblp == NULL)
        return __env_not_config(env, "DB_ENV->log_set_config", DB_INIT_LOG);
    if (flags_isset(flags, DB_LOG_DIRECT) && __os_support_direct_io() == 0) {
        __db_errx(env, "DB_ENV->log_set_config: direct I/O either not configured or not supported");
        return EINVAL;
    }

    if (env_logging_on(env)) {
        if (!in_open && flags_isset(flags, DB_LOG_IN_MEMORY) &&
            ((LOG *)dblp->reginfo.primary)->db_log_inmemory == 0 &&
            env_open_called(env))
            return __db_mi_open(env, "DB_ENV->log_set_config: DB_LOG_IN_MEMORY", 1);
        __log_set_flags(env, flags, on);
        mapped_flags = 0;
        __env_map_flags(LogMap, sizeof(LogMap), &flags, &mapped_flags);
        if (on)
            f_set(&dblp->flags, mapped_flags);
        else
            f_clear(&dblp->flags, mapped_flags);
    } else {
        /*
         * DB_LOG_IN_MEMORY, DB_TXN_NOSYNC and DB_TXN_WRITE_NOSYNC
         * are mutually incompatible.  If we're setting one of them,
         * clear all current settings.
         */
        if (on && flags_isset(flags, DB_LOG_IN_MEMORY))
            f_clear(&dbenv->flags, DB_ENV_TXN_NOSYNC | DB_ENV_TXN_WRITE_NOSYNC);

        if (on)
            fld_set(&(dbenv->lg_flags), flags);
        else
            fld_clear(&(dbenv->lg_flags), flags);
    }

    return 0;
}

/*
 *	Makes sure that the log file size and log buffer size are compatible.
 */
int __log_check_sizes(struct __env *env, uint32_t lg_max, uint32_t lg_bsize)
{
    LOG *lp;
    int inmem;

    DB_ENV *dbenv = env->env_dbenv;

    if (env_logging_on(env)) {
        lp = env->env_lg_handle->reginfo.primary;
        inmem = lp->db_log_inmemory;
        lg_bsize = lp->buffer_size;
    } else
        inmem = (fld_isset(dbenv->lg_flags, DB_LOG_IN_MEMORY) != 0);

    if (inmem) {
        if (lg_bsize == 0)
            lg_bsize = LG_BSIZE_INMEM;
        if (lg_max == 0)
            lg_max = LG_MAX_INMEM;

        if (lg_bsize <= lg_max) {
            __db_errx(env, "in-memory log buffer must be larger than the log file size");
            return EINVAL;
        }
    }

    return 0;
}
