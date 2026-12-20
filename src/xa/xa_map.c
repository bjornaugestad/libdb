#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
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

static int envq_empty(const struct __envq *head)
{
    return head->tqh_first == NULL;
}

static void envq_init(struct __envq *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static struct __env *envq_next(const struct __env *elem)
{
    return elem->links.tqe_next;
}

static void envq_insert_head(struct __envq *head, struct __env *elem)
{
    elem->links.tqe_next = head->tqh_first;
    if (elem->links.tqe_next != NULL)
        head->tqh_first->links.tqe_prev = &elem->links.tqe_next;
    else
        head->tqh_last = &elem->links.tqe_next;
    head->tqh_first = elem;
    elem->links.tqe_prev = &head->tqh_first;
}

static void envq_remove(struct __envq *head, struct __env *elem)
{
    if (elem->links.tqe_next != NULL)
        elem->links.tqe_next->links.tqe_prev = elem->links.tqe_prev;
    else
        head->tqh_last = elem->links.tqe_prev;
    *elem->links.tqe_prev = elem->links.tqe_next;
}

/*
 * This file contains all the mapping information that we need to support
 * the struct db/XA interface.
 */

/*
 *	Return the environment associated with a given XA rmid.
 */
int __db_rmid_to_env(int rmid, struct __env **envp)
{
    struct __env *env;

    *envp = NULL;
    if (envq_empty(&DB_GLOBAL(envq)))
        envq_init(&DB_GLOBAL(envq));

    /*
     * When we map an rmid, move that environment to be the first one in
     * the list of environments, so we acquire the correct environment
     * in struct db->open.
     */
    for (env = envq_first(&DB_GLOBAL(envq)); env != NULL; env = envq_next(env)) {
        if (env->env_xa_rmid == rmid) {
            *envp = env;
            if (env != envq_first(&DB_GLOBAL(envq))) {
                envq_remove(&DB_GLOBAL(envq), env);
                envq_insert_head(&DB_GLOBAL(envq), env);
            }
            return 0;
        }
    }
    return 1;
}

/*
 *	Return the txn that corresponds to this XID.
 */
int __db_xid_to_txn(struct __env *env, XID *xid, TXN_DETAIL **tdp)
{

    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_TXNREGION *region = mgr->reginfo.primary;

    /*
     * Search the internal active transaction table to find the
     * matching xid.  If this is a performance hit, then we
     * can create a hash table, but I doubt it's worth it.
     */
    TXN_SYSTEM_LOCK(env);
    uint8_t *gid = (uint8_t *)(xid->data);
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
void __db_map_rmid(int rmid, struct __env *env)
{
    env->env_xa_rmid = rmid;
    envq_insert_head(&DB_GLOBAL(envq), env);
}

/*
 *	Destroy the mapping for the given rmid.
 */
int __db_unmap_rmid(int rmid)
{
    struct __env *e;

    for (e = envq_first(&DB_GLOBAL(envq)); e->env_xa_rmid != rmid; e = envq_next(e))
        ;

    if (e == NULL)
        return EINVAL;

    envq_remove(&DB_GLOBAL(envq), e);
    return 0;
}

/*
 *	Destroy the mapping for the specified XID.
 */

void __db_unmap_xid(struct __env *env, XID *xid __attribute__((unused)), size_t off)
{


    TXN_DETAIL *td = R_ADDR(&env->env_tx_handle->reginfo, off);
    memset(td->gid, 0, sizeof(td->gid));
}
