/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Check for mutexes held by dead processes.
 */
int __mut_failchk(struct __env *env)
{
    DB_ENV *dbenv;
    DB_MUTEX *mutexp;
    DB_MUTEXMGR *mtxmgr;
    DB_MUTEXREGION *mtxregion;
    db_mutex_t i;
    int ret;
    char buf[DB_THREADID_STRLEN];

    if (env_isset_flags(env, ENV_PRIVATE))
        return 0;

    db_threadid_t unused = 0;

    dbenv = env->env_dbenv;
    mtxmgr = env->env_mutex_handle;
    mtxregion = mtxmgr->reginfo.primary;
    ret = 0;

    if (mutex_region_lock(env) != 0)
        return DB_RUNRECOVERY;
    for (i = 1; i <= mtxregion->stat.st_mutex_cnt; ++i, ++mutexp) {
        mutexp = mutex_get(env, i);

        /*
         * We're looking for per-process mutexes where the process
         * has died.
         */
        if (!mutex_isset_flags(mutexp, DB_MUTEX_ALLOCATED) || !mutex_isset_flags(mutexp, DB_MUTEX_PROCESS_ONLY))
            continue;

        /*
         * The thread that allocated the mutex may have exited, but
         * we cannot reclaim the mutex if the process is still alive.
         */
        if (dbenv->is_alive(dbenv, mutexp->pid, unused, DB_MUTEX_PROCESS_ONLY))
            continue;

        __db_msg(env, DB_STR_A("2017", "Freeing mutex for process: %s", "%s"),
                 dbenv->thread_id_string(dbenv, mutexp->pid, unused, buf));

        /* Unlock and free the mutex. */
        if (mutex_isset_flags(mutexp, DB_MUTEX_LOCKED))
            do { if ((i) != MUTEX_INVALID && mutex_unlock(env, i) != 0) return DB_RUNRECOVERY; } while (0);

        ret = __mutex_free_int(env, 0, &i);
        if (ret != 0)
            break;
    }
    if (mutex_region_unlock(env) != 0)
        return DB_RUNRECOVERY;

    return ret;
}
