#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2000, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/qam.h"

static int __env_lsn_reset(struct __env *, DB_THREAD_INFO *, const char *, int);

/*
 *	struct __env->lsn_reset pre/post processing.
 */
int __env_lsn_reset_pp(DB_ENV *dbenv, const char *name, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_open_called(env))
        return __db_mi_open(env, "DB_ENV->lsn_reset", 0);

    /*
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     */
    if (flags != 0 && flags != DB_ENCRYPT)
        return (__db_ferr(env, "DB_ENV->lsn_reset", 0));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__env_lsn_reset(env, ip, name, flags_isset(flags, DB_ENCRYPT) ? 1 : 0)), 1, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	Reset the LSNs for every page in the file.
 */
static int __env_lsn_reset(struct __env *env, DB_THREAD_INFO *ip, const char *name, int encrypted)
{
    struct db *dbp;
    int t_ret, ret;

    /* Create the struct db object. */
    ret = __db_create_internal(&dbp, env, 0);
    if (ret != 0)
        return ret;

    /* If configured with a password, the databases are encrypted. */
    if (encrypted && (ret = __db_set_flags(dbp, DB_ENCRYPT)) != 0)
        goto err;

    /*
     * Open the struct db file.
     *
     * !!!
     * Note DB_RDWRMASTER flag, we need to open the master database file
     * for writing in this case.
     */
    if ((ret = __db_open(dbp, ip, NULL, name, NULL, DB_UNKNOWN, DB_RDWRMASTER, 0, PGNO_BASE_MD)) !=
        0) {
        __db_err(env, ret, "%s", name);
        goto err;
    }

    ret = __db_lsn_reset(dbp->mpf, ip);
#ifdef HAVE_PARTITION
    if (ret == 0 && DB_IS_PARTITIONED(dbp))
        ret = __part_lsn_reset(dbp, ip);
    else
#endif
        if (ret == 0 && dbp->type == DB_QUEUE)
#ifdef HAVE_QUEUE
        ret = __qam_lsn_reset(dbp, ip);
#else
        ret = __db_no_queue_am(env);
#endif

err:
    if ((t_ret = __db_close(dbp, NULL, 0)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

/*
 * reset the lsn for a db mpool handle.
 */
int __db_lsn_reset(DB_MPOOLFILE *mpf, DB_THREAD_INFO *ip)
{
    PAGE *pagep;
    db_pgno_t pgno;
    int ret;

    /* Reset the LSN on every page of the database file. */
    for (pgno = 0; (ret = __memp_fget(mpf, &pgno, ip, NULL, DB_MPOOL_DIRTY, &pagep)) == 0; ++pgno) {
        lsn_set_not_logged(&pagep->lsn);
        ret = __memp_fput(mpf, ip, pagep, DB_PRIORITY_UNCHANGED);
        if (ret != 0)
            break;
    }

    if (ret == DB_PAGE_NOTFOUND)
        ret = 0;

    return ret;
}
