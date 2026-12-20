#include <errno.h>
#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

/*
 *	Upgrade a page from a read-only to a writable pointer.
 */
int __memp_dirty(DB_MPOOLFILE *dbmfp, void *addrp, DB_THREAD_INFO *ip, DB_TXN *txn,
    DB_CACHE_PRIORITY priority, uint32_t flags)
{
    BH *bhp;
    DB_MPOOL *dbmp;
    DB_MPOOL_HASH *hp;
    DB_TXN *ancestor;
    struct __env *env;
    MPOOL *c_mp;
#ifdef DIAG_MVCC
    MPOOLFILE *mfp;
#endif
    int mvcc, ret;

    env = dbmfp->env;
    dbmp = env->env_mp_handle;
    mvcc = atomic_read(&dbmfp->mfp->multiversion);

    /* Convert the page address to a buffer header. */
    void *pgaddr = *(void **)addrp;
    bhp = (BH *)((uint8_t *)pgaddr - SSZA(BH, buf));
    db_pgno_t pgno = bhp->pgno;

    /* If we have it exclusively then its already dirty. */
    if (f16_isset((bhp)->flags, BH_EXCLUSIVE)) {
        DB_ASSERT(env, f16_isset((bhp)->flags, BH_DIRTY));
        return 0;
    }

    if (flags == 0)
        flags = DB_MPOOL_DIRTY;
    DB_ASSERT(env, flags == DB_MPOOL_DIRTY || flags == DB_MPOOL_EDIT);

    if (f_isset(dbmfp->flags, MP_READONLY)) {
        __db_errx(env, DB_STR_A("3008", "%s: dirty flag set for readonly file page", "%s"),
                  __memp_fn(dbmfp));
        return EACCES;
    }

    for (ancestor = txn; ancestor != NULL && ancestor->parent != NULL; ancestor = ancestor->parent)
        ;

    if (mvcc && txn != NULL && flags == DB_MPOOL_DIRTY &&
        (!BH_OWNED_BY(env, bhp, ancestor) || SH_CHAIN_HASNEXT(bhp, vc))) {
        atomic_inc(&bhp->ref);
        *(void **)addrp = NULL;
        ret = __memp_fput(dbmfp, ip, pgaddr, priority);
        if (ret != 0) {
            __db_errx(env, DB_STR_A("3009", "%s: error releasing a read-only page", "%s"),
                      __memp_fn(dbmfp));
            atomic_dec(&bhp->ref);
            return ret;
        }
        ret = __memp_fget(dbmfp, &pgno, ip, txn, flags, addrp);
        if (ret != 0) {
            /*
             * A deadlock or an SSI abort is an ordinary outcome the
             * caller resolves by aborting the txn; only report a real
             * failure to get the page.
             */
            if (ret != DB_LOCK_DEADLOCK && ret != DB_SNAPSHOT_CONFLICT && ret != DB_SNAPSHOT_UNSAFE)
                __db_errx(env, DB_STR_A("3010", "%s: error getting a page for writing", "%s"),
                          __memp_fn(dbmfp));
            atomic_dec(&bhp->ref);
            return ret;
        }
        atomic_dec(&bhp->ref);

        /*
         * If the MVCC handle count hasn't changed, we should get a
         * different version of the page.
         */
        DB_ASSERT(env, *(void **)addrp != pgaddr || mvcc != atomic_read(&dbmfp->mfp->multiversion));

        pgaddr = *(void **)addrp;
        bhp = (BH *)((uint8_t *)pgaddr - SSZA(BH, buf));
        DB_ASSERT(env, pgno == bhp->pgno);
        return 0;
    }

    REGINFO *infop = &dbmp->reginfo[bhp->region];
    c_mp = infop->primary;
    hp = R_ADDR(infop, c_mp->htab);
    hp = &hp[bhp->bucket];

    /* Drop the shared latch and get an exclusive. We have the buf ref'ed.*/
    if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
        return DB_RUNRECOVERY;
    if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_lock(env, bhp->mtx_buf, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    DB_ASSERT(env, !f16_isset((bhp)->flags, BH_EXCLUSIVE));
    bh_set_exclusive(bhp);

    /* Set/clear the page bits. */
    if (!f16_isset((bhp)->flags, BH_DIRTY)) {
#ifndef NDEBUG
        do { if ((hp->mtx_hash) != MUTEX_INVALID && mutex_lock(env, hp->mtx_hash, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);
#endif
        atomic_inc(&hp->hash_page_dirty);
        f16_set(&(bhp)->flags, BH_DIRTY);
#ifndef NDEBUG
        do { if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0) return DB_RUNRECOVERY; } while (0);
#endif
    }

#ifdef DIAG_MVCC
    mfp = R_ADDR(env->mp_handle->reginfo, bhp->mf_offset);
    MVCC_MPROTECT(bhp->buf, mfp->pagesize, PROT_READ | PROT_WRITE);
#endif
    DB_ASSERT(env, !f16_isset((bhp)->flags, BH_DIRTY) || atomic_read_relaxed(&hp->hash_page_dirty) != 0);
    return 0;
}

/*
 *	Downgrade a page from exlusively held to shared.
 */
int __memp_shared(DB_MPOOLFILE *dbmfp, void *pgaddr)
{

    struct __env *env = dbmfp->env;
    /* Convert the page address to a buffer header. */
    BH *bhp = (BH *)((uint8_t *)pgaddr - SSZA(BH, buf));

    if (f16_isset((bhp)->flags, BH_DIRTY))
        dbmfp->mfp->file_written = 1;
    DB_ASSERT(env, f16_isset((bhp)->flags, BH_EXCLUSIVE));
    bh_clear_exclusive(bhp);
    if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_unlock(env, bhp->mtx_buf) != 0)
        return DB_RUNRECOVERY;
    if ((bhp->mtx_buf) != MUTEX_INVALID && mutex_readlock(env, bhp->mtx_buf, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;

    return 0;
}
