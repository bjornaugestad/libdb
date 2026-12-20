#include <errno.h>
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
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"

static int __qam_rr __P((struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, const char *,
                         qam_name_op));
static int __qam_set_extentsize(struct db *, uint32_t);

/*
 *	Queue specific initialization of the struct db structure.
 */
int __qam_db_create(struct db *dbp)
{
    QUEUE *t;
    int ret;

    /* Allocate and initialize the private queue structure. */
    t = calloc(1, sizeof(QUEUE));
    ret = 0;
    if (t == NULL) {
        ret = errno;
        __db_err(dbp->env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(QUEUE)));
        return ret;
    }
    dbp->q_internal = t;
    dbp->get_q_extentsize = __qam_get_extentsize;
    dbp->set_q_extentsize = __qam_set_extentsize;

    t->re_pad = ' ';

    return 0;
}

/*
 *	Queue specific discard of the struct db structure.
 */
int __qam_db_close(struct db *dbp, uint32_t flags)
{
    DB_MPOOLFILE *mpf;
    QUEUE *t;
    struct __qmpf *mpfp;
    uint32_t i;
    int ret, t_ret;

    ret = 0;
    if ((t = dbp->q_internal) == NULL)
        return 0;

    MPFARRAY *array = &t->array1;
again:
    mpfp = array->mpfarray;
    if (mpfp != NULL) {
        for (i = array->low_extent; i <= array->hi_extent; i++, mpfp++) {
            mpf = mpfp->mpf;
            mpfp->mpf = NULL;
            if (mpf != NULL &&
                (t_ret = __memp_fclose(mpf, flags_isset(flags, DB_AM_DISCARD) ? DB_MPOOL_DISCARD : 0)) != 0 &&
                ret == 0)
                ret = t_ret;
        }
        free(array->mpfarray);
    }
    if (t->array2.n_extent != 0) {
        array = &t->array2;
        array->n_extent = 0;
        goto again;
    }

    if (flags_isset(flags, DB_AM_DISCARD) && (t_ret = __qam_nameop(dbp, NULL, NULL, QAM_NAME_DISCARD)) != 0 &&
        ret == 0)
        ret = t_ret;

    if (t->path != NULL)
        free(t->path);
    free(t);
    dbp->q_internal = NULL;

    return ret;
}

/*
 *	The struct db->q_get_extentsize method.
 */
int __qam_get_extentsize(struct db *dbp, uint32_t *q_extentsizep)
{
    *q_extentsizep = ((QUEUE *)dbp->q_internal)->page_ext;
    return 0;
}

static int __qam_set_extentsize(struct db *dbp, uint32_t extentsize)
{
    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_extentsize");

    if (extentsize < 1) {
        __db_errx(dbp->env, DB_STR("1140", "Extent size must be at least 1"));
        return EINVAL;
    }

    ((QUEUE *)dbp->q_internal)->page_ext = extentsize;

    return 0;
}

/*
 * __queue_pageinfo -
 *	Given a dbp, get first/last page information about a queue.
 */
int __queue_pageinfo(struct db *dbp, db_pgno_t *firstp, db_pgno_t *lastp, int *emptyp, int prpage,
    uint32_t flags)
{
    DB_THREAD_INFO *ip;
    QMETA *meta;
    db_pgno_t first, i, last;
    int empty, ret, t_ret;

    DB_MPOOLFILE *mpf = dbp->mpf;
    int enter_ret = env_enter(dbp->env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Find out the page number of the last page in the database. */
    i = PGNO_BASE_MD;
    if ((ret = __memp_fget(mpf, &i, ip, NULL, 0, &meta)) != 0)
        return ret;

    first = QAM_RECNO_PAGE(dbp, meta->first_recno);
    last = QAM_RECNO_PAGE(dbp, meta->cur_recno == 1 ? 1 : meta->cur_recno - 1);

    empty = meta->cur_recno == meta->first_recno;
    if (firstp != NULL)
        *firstp = first;
    if (lastp != NULL)
        *lastp = last;
    if (emptyp != NULL)
        *emptyp = empty;
#ifdef HAVE_STATISTICS
    if (prpage)
        ret = __db_prpage(dbp, (PAGE *)meta, flags);
#else
    (void)prpage;
    (void)flags;
#endif

    if ((t_ret = __memp_fput(mpf, ip, meta, dbp->priority)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

#ifdef HAVE_STATISTICS
/*
 *	Print out a queue
 */
int __db_prqueue(struct db *dbp, uint32_t flags)
{
    DBC *dbc;
    DB_THREAD_INFO *ip;
    PAGE *h;
    db_pgno_t first, i, last, pg_ext, stop;
    int empty, ret, t_ret;

    ret = __queue_pageinfo(dbp, &first, &last, &empty, 1, flags);
    if (ret != 0)
        return ret;

    if (empty || ret != 0)
        return ret;

    int enter_ret = env_enter(dbp->env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    if ((ret = __db_cursor(dbp, ip, NULL, &dbc, 0)) != 0)
        return ret;
    i = first;
    if (first > last)
        stop = QAM_RECNO_PAGE(dbp, UINT32_MAX);
    else
        stop = last;

    /* Dump each page. */
    pg_ext = ((QUEUE *)dbp->q_internal)->page_ext;
begin:
    for (; i <= stop; ++i) {
        if ((ret = __qam_fget(dbc, &i, 0, &h)) != 0) {
            if (pg_ext == 0) {
                if (ret == DB_PAGE_NOTFOUND && first == last)
                    ret = 0;
                goto err;
            }
            if (ret == ENOENT || ret == DB_PAGE_NOTFOUND) {
                i += (pg_ext - ((i - 1) % pg_ext)) - 1;
                ret = 0;
                continue;
            }
            goto err;
        }
        (void)__db_prpage(dbp, h, flags);
        if ((ret = __qam_fput(dbc, i, h, dbp->priority)) != 0)
            goto err;
    }

    if (first > last) {
        i = 1;
        stop = last;
        first = last;
        goto begin;
    }

err:
    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}
#endif

/*
 *	Remove method for a Queue.
 */
int __qam_remove(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, const char *subdb,
    uint32_t flags __attribute__((unused)))
{
    return (__qam_rr(dbp, ip, txn, name, subdb, NULL, QAM_NAME_REMOVE));
}

/*
 *	Rename method for a Queue.
 */
int __qam_rename(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, const char *subdb,
    const char *newname)
{
    return (__qam_rr(dbp, ip, txn, name, subdb, newname, QAM_NAME_RENAME));
}

/*
 *	Remove/Rename method for a Queue.
 */
static int __qam_rr(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, const char *subdb,
    const char *newname, qam_name_op op)
{
    struct db *tmpdbp;
    int ret, t_ret;

    struct __env *env = dbp->env;
    ret = 0;

    if (subdb != NULL && name != NULL) {
        __db_errx(env, DB_STR("1141", "Queue does not support multiple databases per file"));
        return EINVAL;
    }

    /*
     * Since regular rename no longer opens the database, we may have
     * to do it here.
     */
    if (f_isset(dbp->flags, DB_AM_OPEN_CALLED))
        tmpdbp = dbp;
    else {
        ret = __db_create_internal(&tmpdbp, env, 0);
        if (ret != 0)
            return ret;

        /*
         * We need to make sure we don't self-deadlock, so give
         * this dbp the same locker as the incoming one.
         */
        tmpdbp->locker = dbp->locker;
        if ((ret = __db_open(tmpdbp, ip, txn, name, NULL, DB_QUEUE, DB_RDONLY, 0, PGNO_BASE_MD)) !=
            0)
            goto err;
    }

    QUEUE *qp = (QUEUE *)tmpdbp->q_internal;
    if (qp->page_ext != 0)
        ret = __qam_nameop(tmpdbp, txn, newname, op);

    if (!f_isset(dbp->flags, DB_AM_OPEN_CALLED)) {
err: /*
         * Since we copied the locker ID from the dbp, we'd better not
         * free it here.
         */
        tmpdbp->locker = NULL;

        /* We need to remove the lock event we associated with this. */
        if (txn != NULL)
            __txn_remlock(env, txn, &tmpdbp->handle_lock, DB_LOCK_INVALIDID);

        if ((t_ret = __db_close(tmpdbp, txn, DB_NOSYNC)) != 0 && ret == 0)
            ret = t_ret;
    }
    return ret;
}

/*
 *	Map queue-specific flags from public to the internal values.
 */
void __qam_map_flags(struct db *dbp __attribute__((unused)), uint32_t *inflagsp, uint32_t *outflagsp)
{

    if (fld_isset(*inflagsp, DB_INORDER)) {
        fld_set(&(*outflagsp), DB_AM_INORDER);
        fld_clear(&(*inflagsp), DB_INORDER);
    }
}

/*
 *	Set queue-specific flags.
 */
int __qam_set_flags(struct db *dbp, uint32_t *flagsp)
{

    __qam_map_flags(dbp, flagsp, &dbp->flags);
    return 0;
}
