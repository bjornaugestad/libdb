#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stddef.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"

/*
 *	struct __env->memp_register pre/post processing.
 */
int __memp_register_pp(DB_ENV *dbenv, int ftype, int (*pgin)(DB_ENV *, db_pgno_t, void *, struct db_dbt *),
    int (*pgout)(DB_ENV *, db_pgno_t, void *, struct db_dbt *))
{
    DB_THREAD_INFO *ip;

    struct __env *env = dbenv->env;

    if (!env_mpool_on(env))
        return __env_not_config(env, "DB_ENV->memp_register", DB_INIT_MPOOL);

    if (env_rep_on(env)) {
        __db_errx(env,
                  DB_STR_A("3001", "%smethod not permitted when replication is configured", "%s"),
                  "DB_ENV->memp_register: ");
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    int ret = __memp_register(env, ftype, pgin, pgout);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->memp_register.
 */
int __memp_register(struct __env *env, int ftype, int (*pgin)(DB_ENV *, db_pgno_t, void *, struct db_dbt *),
    int (*pgout)(DB_ENV *, db_pgno_t, void *, struct db_dbt *))
{
    DB_MPREG *mpreg;
    int ret;

    DB_MPOOL *dbmp = env->env_mp_handle;

    /*
     * We keep the struct db pgin/pgout functions outside of the linked list
     * to avoid locking/unlocking the linked list on every page I/O.
     *
     * The Berkeley struct db I/O conversion functions are registered when the
     * environment is first created, so there's no need for locking here.
     */
    if (ftype == DB_FTYPE_SET) {
        if (dbmp->pg_inout != NULL)
            return 0;
        ret = __os_malloc(env, sizeof(DB_MPREG), &dbmp->pg_inout);
        if (ret != 0)
            return ret;
        dbmp->pg_inout->ftype = ftype;
        dbmp->pg_inout->pgin = pgin;
        dbmp->pg_inout->pgout = pgout;
        return 0;
    }

    /*
     * The item may already have been registered.  If already registered,
     * just update the entry, although it's probably unchanged.
     */
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_lock(env, dbmp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    LIST_FOREACH(mpreg, &dbmp->dbregq, q)
    if (mpreg->ftype == ftype) {
        mpreg->pgin = pgin;
        mpreg->pgout = pgout;
        break;
    }

    if (mpreg == NULL) { /* New entry. */
        ret = __os_malloc(env, sizeof(DB_MPREG), &mpreg);
        if (ret != 0) {
            if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
                return DB_RUNRECOVERY;
            return ret;
        }
        mpreg->ftype = ftype;
        mpreg->pgin = pgin;
        mpreg->pgout = pgout;

        LIST_INSERT_HEAD(&dbmp->dbregq, mpreg, q);
    }
    if ((dbmp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbmp->mutex) != 0)
        return DB_RUNRECOVERY;

    return 0;
}
