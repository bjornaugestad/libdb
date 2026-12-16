/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/txn.h"
#include "dbinc_auto/xa_ext.h"

/*
 * This file contains all the mapping information that we need to support
 * the DB/XA interface.
 */

/*
 *	Return the environment associated with a given XA rmid.
 */
int __db_rmid_to_env(int rmid, ENV **envp)
{
    ENV *env;

    *envp = NULL;
    if (TAILQ_EMPTY(&DB_GLOBAL(envq)))
        TAILQ_INIT(&DB_GLOBAL(envq));

    /*
     * When we map an rmid, move that environment to be the first one in
     * the list of environments, so we acquire the correct environment
     * in DB->open.
     */
    for (env = TAILQ_FIRST(&DB_GLOBAL(envq)); env != NULL; env = TAILQ_NEXT(env, links)) {
        if (env->env_xa_rmid == rmid) {
            *envp = env;
            if (env != TAILQ_FIRST(&DB_GLOBAL(envq))) {
                TAILQ_REMOVE(&DB_GLOBAL(envq), env, links);
                TAILQ_INSERT_HEAD(&DB_GLOBAL(envq), env, links);
            }
            return 0;
        }
    }
    return 1;
}

/*
 *	Return the txn that corresponds to this XID.
 */
int __db_xid_to_txn(ENV *env, XID *xid, TXN_DETAIL **tdp)
{
    DB_TXNMGR *mgr;
    DB_TXNREGION *region;
    uint8_t *gid;

    mgr = env->env_tx_handle;
    region = mgr->reginfo.primary;

    /*
     * Search the internal active transaction table to find the
     * matching xid.  If this is a performance hit, then we
     * can create a hash table, but I doubt it's worth it.
     */
    TXN_SYSTEM_LOCK(env);
    gid = (uint8_t *)(xid->data);
    SH_TAILQ_FOREACH(*tdp, &region->active_txn, links, __txn_detail)
    if (memcmp(gid, (*tdp)->gid, sizeof((*tdp)->gid)) == 0)
        break;
    TXN_SYSTEM_UNLOCK(env);

    /*
     * This returns an error, because TXN_SYSTEM_{UN}LOCK may return
     * an error.
     */
    return 0;
}

/*
 *	Create a mapping between the specified rmid and environment.
 */
void __db_map_rmid(int rmid, ENV *env)
{
    env->env_xa_rmid = rmid;
    TAILQ_INSERT_HEAD(&DB_GLOBAL(envq), env, links);
}

/*
 *	Destroy the mapping for the given rmid.
 */
int __db_unmap_rmid(int rmid)
{
    ENV *e;

    for (e = TAILQ_FIRST(&DB_GLOBAL(envq)); e->env_xa_rmid != rmid; e = TAILQ_NEXT(e, links))
        ;

    if (e == NULL)
        return EINVAL;

    TAILQ_REMOVE(&DB_GLOBAL(envq), e, links);
    return 0;
}

/*
 *	Destroy the mapping for the specified XID.
 */

void __db_unmap_xid(ENV *env, XID *xid __attribute__((unused)), size_t off)
{
    TXN_DETAIL *td;


    td = R_ADDR(&env->env_tx_handle->reginfo, off);
    memset(td->gid, 0, sizeof(td->gid));
}
