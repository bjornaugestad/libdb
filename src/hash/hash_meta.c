#include <stddef.h>
#include <stdint.h>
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
#include "dbinc/db_page.h"
#include "dbinc/hash.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

/*
 * Acquire the meta-data page.
 */
int __ham_get_meta(DBC *dbc)
{
    uint32_t revision;
    int ret, t_ret;

    struct __db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HASH *hashp = dbp->h_internal;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

again:
    revision = hashp->revision;
    ret = __db_lget(dbc, 0, hashp->meta_pgno, DB_LOCK_READ, 0, &hcp->hlock);
    if (ret != 0)
        return ret;

    if ((ret = __memp_fget(mpf, &hashp->meta_pgno, dbc->thread_info, dbc->txn, DB_MPOOL_CREATE,
                           &hcp->hdr)) != 0) {
        (void)__LPUT(dbc, hcp->hlock);
        return ret;
    }

    if (f_isset(dbp->flags, DB_AM_SUBDB) && (revision != dbp->mpf->mfp->revision ||
                                      (dbmeta_get_type(&hcp->hdr->dbmeta) != P_HASHMETA && !env_is_recovering(dbp->env) &&
                                       !f_isset(dbp->flags, DB_AM_RECOVER)))) {
        ret = __LPUT(dbc, hcp->hlock);
        t_ret = __memp_fput(mpf, dbc->thread_info, hcp->hdr, dbc->priority);
        hcp->hdr = NULL;
        if (ret != 0)
            return ret;
        if (t_ret != 0)
            return t_ret;
        ret = __db_reopen(dbc);
        if (ret != 0)
            return ret;
        goto again;
    }

    return ret;
}

/*
 * Release the meta-data page.
 */
int __ham_release_meta(DBC *dbc)
{
    int ret;

    DB_MPOOLFILE *mpf = dbc->dbp->mpf;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    if (hcp->hdr != NULL) {
        ret = __memp_fput(mpf, dbc->thread_info, hcp->hdr, dbc->priority);
        if (ret != 0)
            return ret;
        hcp->hdr = NULL;
    }

    ret = __TLPUT(dbc, hcp->hlock);
    hcp->hlock.mode = DB_LOCK_NG;
    return ret;
}

/*
 * Mark the meta-data page dirty.
 */
int __ham_dirty_meta(DBC *dbc, uint32_t flags)
{
    int ret;

    if (f_isset(dbc->flags, DBC_OPD))
        dbc = dbc->internal->pdbc;
    HASH *hashp = dbc->dbp->h_internal;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    if (hcp->hlock.mode == DB_LOCK_WRITE)
        return 0;

    DB_MPOOLFILE *mpf = dbc->dbp->mpf;

    if ((ret = __db_lget(dbc, LCK_COUPLE, hashp->meta_pgno, DB_LOCK_WRITE, DB_LOCK_NOWAIT,
                         &hcp->hlock)) != 0) {
        if (ret != DB_LOCK_NOTGRANTED && ret != DB_LOCK_DEADLOCK)
            return ret;
        ret = __memp_fput(mpf, dbc->thread_info, hcp->hdr, dbc->priority);
        if (ret != 0)
            return ret;
        hcp->hdr = NULL;
        if ((ret = __db_lget(dbc, LCK_COUPLE, hashp->meta_pgno, DB_LOCK_WRITE, 0, &hcp->hlock)) !=
            0)
            return ret;
        ret = __memp_fget(mpf, &hashp->meta_pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                          &hcp->hdr);
        return ret;
    }

    return (__memp_dirty(mpf, &hcp->hdr, dbc->thread_info, dbc->txn, dbc->priority, flags));
}

/*
 * Return the meta data page if it is saved in the cursor.
 */
int __ham_return_meta(DBC *dbc, uint32_t flags, DBMETA **metap)
{
    int ret;

    *metap = NULL;
    if (f_isset(dbc->flags, DBC_OPD))
        dbc = dbc->internal->pdbc;

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    if (hcp->hdr == NULL || dbmeta_get_pgno(&hcp->hdr->dbmeta) != PGNO_BASE_MD)
        return 0;

    if (flags_isset(flags, DB_MPOOL_DIRTY) && (ret = __ham_dirty_meta(dbc, flags)) != 0)
        return ret;

    *metap = (DBMETA *)hcp->hdr;
    return 0;
}
