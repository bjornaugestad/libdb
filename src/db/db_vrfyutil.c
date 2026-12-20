#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2000, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/db_verify.h"
#include "dbinc/db_am.h"

static int __db_vrfy_childinc(DBC *, VRFY_CHILDINFO *);
static int __db_vrfy_pageinfo_create(struct __env *, VRFY_PAGEINFO **);

/*
 *	Allocate and initialize a VRFY_DBINFO structure.
 */
int __db_vrfy_dbinfo_create(struct __env *env, DB_THREAD_INFO *ip, uint32_t pgsize, VRFY_DBINFO **vdpp)
{
    struct db *cdbp, *pgdbp, *pgset;
    int ret;

    VRFY_DBINFO *vdp = NULL;
    cdbp = pgdbp = pgset = NULL;

    vdp = calloc(1, sizeof(VRFY_DBINFO));
    ret = 0;
    if (vdp == NULL) {
        ret = errno;
        __db_err(NULL, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(VRFY_DBINFO)));
        goto err;
    }

    ret = __db_create_internal(&cdbp, env, 0);
    if (ret != 0)
        goto err;

    if ((ret = __db_set_flags(cdbp, DB_DUP)) != 0)
        goto err;

    ret = __db_set_pagesize(cdbp, pgsize);
    if (ret != 0)
        goto err;

    /* If transactional, make sure we don't log. */
    if (env_txn_on(env) && (ret = __db_set_flags(cdbp, DB_TXN_NOT_DURABLE)) != 0)
        goto err;
    if ((ret = __db_open(cdbp, ip, NULL, NULL, NULL, DB_BTREE, DB_CREATE, 0600, PGNO_BASE_MD)) != 0)
        goto err;

    ret = __db_create_internal(&pgdbp, env, 0);
    if (ret != 0)
        goto err;

    ret = __db_set_pagesize(pgdbp, pgsize);
    if (ret != 0)
        goto err;

    /* If transactional, make sure we don't log. */
    if (env_txn_on(env) && (ret = __db_set_flags(pgdbp, DB_TXN_NOT_DURABLE)) != 0)
        goto err;

    if ((ret = __db_open(pgdbp, ip, NULL, NULL, NULL, DB_BTREE, DB_CREATE, 0600, PGNO_BASE_MD)) !=
        0)
        goto err;

    ret = __db_vrfy_pgset(env, ip, pgsize, &pgset);
    if (ret != 0)
        goto err;

    if (env_cdb_locking(env) && (ret = __cdsgroup_begin(env, &vdp->txn)) != 0)
        goto err;

    LIST_INIT(&vdp->subdbs);
    LIST_INIT(&vdp->activepips);

    vdp->cdbp = cdbp;
    vdp->pgdbp = pgdbp;
    vdp->pgset = pgset;
    vdp->thread_info = ip;
    *vdpp = vdp;
    return 0;

err:
    if (cdbp != NULL)
        (void)__db_close(cdbp, NULL, 0);
    if (pgdbp != NULL)
        (void)__db_close(pgdbp, NULL, 0);
    if (vdp->txn != NULL)
        (void)vdp->txn->commit(vdp->txn, 0);
    if (vdp != NULL)
        free(vdp);
    return ret;
}

/*
 *	Destructor for VRFY_DBINFO.  Destroys VRFY_PAGEINFOs and deallocates
 *	structure.
 */
int __db_vrfy_dbinfo_destroy(struct __env *env, VRFY_DBINFO *vdp)
{
    VRFY_CHILDINFO *c;
    int t_ret, ret;

    ret = 0;

    /*
     * Discard active page structures.  Ideally there wouldn't be any,
     * but in some error cases we may not have cleared them all out.
     */
    while (LIST_FIRST(&vdp->activepips) != NULL)
        if ((t_ret = __db_vrfy_putpageinfo(env, vdp, LIST_FIRST(&vdp->activepips))) != 0) {
            if (ret == 0)
                ret = t_ret;
            break;
        }

    /* Discard subdatabase list structures. */
    while ((c = LIST_FIRST(&vdp->subdbs)) != NULL) {
        LIST_REMOVE(c, links);
        free(c);
    }

    if ((t_ret = __db_close(vdp->pgdbp, NULL, 0)) != 0)
        ret = t_ret;

    if ((t_ret = __db_close(vdp->cdbp, NULL, 0)) != 0 && ret == 0)
        ret = t_ret;

    if ((t_ret = __db_close(vdp->pgset, NULL, 0)) != 0 && ret == 0)
        ret = t_ret;

    if (vdp->txn != NULL && (t_ret = vdp->txn->commit(vdp->txn, 0)) != 0 && ret == 0)
        ret = t_ret;

    if (vdp->extents != NULL)
        free(vdp->extents);
    free(vdp);
    return ret;
}

/*
 *	Get a PAGEINFO structure for a given page, creating it if necessary.
 */
int __db_vrfy_getpageinfo(VRFY_DBINFO *vdp, db_pgno_t pgno, VRFY_PAGEINFO **pipp)
{
    struct db *pgdbp;
    struct db_dbt key, data;
    VRFY_PAGEINFO *pip;
    int ret;

    /*
     * We want a page info struct.  There are three places to get it from,
     * in decreasing order of preference:
     *
     * 1. vdp->activepips.  If it's already "checked out", we're
     *	already using it, we return the same exact structure with a
     *	bumped refcount.  This is necessary because this code is
     *	replacing array accesses, and it's common for f() to make some
     *	changes to a pip, and then call g() and h() which each make
     *	changes to the same pip.  vdps are never shared between threads
     *	(they're never returned to the application), so this is safe.
     * 2. The pgdbp.  It's not in memory, but it's in the database, so
     *	get it, give it a refcount of 1, and stick it on activepips.
     * 3. malloc.  It doesn't exist yet;  create it, then stick it on
     *	activepips.  We'll put it in the database when we putpageinfo
     *	later.
     */

    /* Case 1. */
    LIST_FOREACH(pip, &vdp->activepips, links)
    if (pip->pgno == pgno)
        goto found;

    /* Case 2. */
    pgdbp = vdp->pgdbp;
    struct __env *env = pgdbp->env;
    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));
    f_set(&(&data)->flags, DB_DBT_MALLOC);
    key.data = &pgno;
    key.size = sizeof(db_pgno_t);

    ret = __db_get(pgdbp, vdp->thread_info, vdp->txn, &key, &data, 0);
    if (ret == 0) {
        /* Found it. */
        DB_ASSERT(env, data.size == sizeof(VRFY_PAGEINFO));
        pip = data.data;
        LIST_INSERT_HEAD(&vdp->activepips, pip, links);
        goto found;
    } else if (ret != DB_NOTFOUND) /* Something nasty happened. */
        return ret;

    /* Case 3 */
    ret = __db_vrfy_pageinfo_create(env, &pip);
    if (ret != 0)
        return ret;

    LIST_INSERT_HEAD(&vdp->activepips, pip, links);
found:
    pip->pi_refcount++;

    *pipp = pip;
    return 0;
}

/*
 *	Put back a VRFY_PAGEINFO that we're done with.
 */
int __db_vrfy_putpageinfo(struct __env *env __attribute__((unused)), VRFY_DBINFO *vdp, VRFY_PAGEINFO *pip)
{
    struct db_dbt key = { 0 }, data = { 0 };
    VRFY_PAGEINFO *p;
    int ret;

    if (--pip->pi_refcount > 0)
        return 0;

    struct db *pgdbp = vdp->pgdbp;

    key.data = &pip->pgno;
    key.size = sizeof(db_pgno_t);
    data.data = pip;
    data.size = sizeof(VRFY_PAGEINFO);

    ret = __db_put(pgdbp, vdp->thread_info, vdp->txn, &key, &data, 0);
    if (ret != 0)
        return ret;

    LIST_FOREACH(p, &vdp->activepips, links)
    if (p == pip)
        break;
    if (p != NULL)
        LIST_REMOVE(p, links);

    free(p);
    return 0;
}

/*
 *	Create a temporary database for the storing of sets of page numbers.
 *	(A mapping from page number to int, used by the *_meta2pgset functions,
 *	as well as for keeping track of which pages the verifier has seen.)
 */
int __db_vrfy_pgset(struct __env *env, DB_THREAD_INFO *ip, uint32_t pgsize, struct db **dbpp)
{
    struct db *dbp;
    int ret;

    ret = __db_create_internal(&dbp, env, 0);
    if (ret != 0)
        return ret;
    ret = __db_set_pagesize(dbp, pgsize);
    if (ret != 0)
        goto err;

    /* If transactional, make sure we don't log. */
    if (env_txn_on(env) && (ret = __db_set_flags(dbp, DB_TXN_NOT_DURABLE)) != 0)
        goto err;
    if ((ret = __db_open(dbp, ip, NULL, NULL, NULL, DB_BTREE, DB_CREATE, 0600, PGNO_BASE_MD)) == 0)
        *dbpp = dbp;
    else
err:
        (void)__db_close(dbp, NULL, 0);

    return ret;
}

/*
 *	Get the value associated in a page set with a given pgno.  Return
 *	a 0 value (and succeed) if we've never heard of this page.
 */
int __db_vrfy_pgset_get(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, db_pgno_t pgno, int *valp)
{
    struct db_dbt key, data;
    int ret, val;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    key.data = &pgno;
    key.size = sizeof(db_pgno_t);
    data.data = &val;
    data.ulen = sizeof(int);
    f_set(&(&data)->flags, DB_DBT_USERMEM);

    ret = __db_get(dbp, ip, txn, &key, &data, 0);
    if (ret == 0) {
        DB_ASSERT(dbp->env, data.size == sizeof(int));
    } else if (ret == DB_NOTFOUND)
        val = 0;
    else
        return ret;

    *valp = val;
    return 0;
}

/*
 *	Increment the value associated with a pgno by 1.
 */
int __db_vrfy_pgset_inc(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, db_pgno_t pgno)
{
    struct db_dbt key, data;
    int ret;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    int val = 0;

    key.data = &pgno;
    key.size = sizeof(db_pgno_t);
    data.data = &val;
    data.ulen = sizeof(int);
    f_set(&(&data)->flags, DB_DBT_USERMEM);

    ret = __db_get(dbp, ip, txn, &key, &data, 0);
    if (ret == 0) {
        DB_ASSERT(dbp->env, data.size == sizeof(int));
    } else if (ret != DB_NOTFOUND)
        return ret;

    data.size = sizeof(int);
    ++val;

    return (__db_put(dbp, ip, txn, &key, &data, 0));
}

/*
 *	Given a cursor open in a pgset database, get the next page in the
 *	set.
 */
int __db_vrfy_pgset_next(DBC *dbc, db_pgno_t *pgnop)
{
    struct db_dbt key, data;
    db_pgno_t pgno;
    int ret;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));
    /* We don't care about the data, just the keys. */
    f_set(&(&data)->flags, DB_DBT_USERMEM | DB_DBT_PARTIAL);
    f_set(&(&key)->flags, DB_DBT_USERMEM);
    key.data = &pgno;
    key.ulen = sizeof(db_pgno_t);

    if ((ret = __dbc_get(dbc, &key, &data, DB_NEXT)) != 0)
        return ret;

    DB_ASSERT(dbc->env, key.size == sizeof(db_pgno_t));
    *pgnop = pgno;

    return 0;
}

/*
 *	Create a cursor to walk the child list with.  Returns with a nonzero
 *	final argument if the specified page has no children.
 */
int __db_vrfy_childcursor(VRFY_DBINFO *vdp, DBC **dbcp)
{
    DBC *dbc;
    int ret;

    struct db *cdbp = vdp->cdbp;

    ret = __db_cursor(cdbp, vdp->thread_info, vdp->txn, &dbc, 0);
    if (ret == 0)
        *dbcp = dbc;

    return ret;
}

/*
 *	Add a child structure to the set for a given page.
 */
int __db_vrfy_childput(VRFY_DBINFO *vdp, db_pgno_t pgno, VRFY_CHILDINFO *cip)
{
    DBC *cc;
    struct db_dbt key, data;
    VRFY_CHILDINFO *oldcip;
    int ret;

    struct db *cdbp = vdp->cdbp;
    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    key.data = &pgno;
    key.size = sizeof(db_pgno_t);

    /*
     * We want to avoid adding multiple entries for a single child page;
     * we only need to verify each child once, even if a child (such
     * as an overflow key) is multiply referenced.
     *
     * However, we also need to make sure that when walking the list
     * of children, we encounter them in the order they're referenced
     * on a page.  (This permits us, for example, to verify the
     * prev_pgno/next_pgno chain of Btree leaf pages.)
     *
     * Check the child database to make sure that this page isn't
     * already a child of the specified page number.  If it's not,
     * put it at the end of the duplicate set.
     */
    ret = __db_vrfy_childcursor(vdp, &cc);
    if (ret != 0)
        return ret;
    for (ret = __db_vrfy_ccset(cc, pgno, &oldcip); ret == 0; ret = __db_vrfy_ccnext(cc, &oldcip))
        if (oldcip->pgno == cip->pgno) {
            /*
             * Found a matching child.  Increment its reference
             * count--we've run into it again--but don't put it
             * again.
             */
            if ((ret = __db_vrfy_childinc(cc, oldcip)) != 0 || (ret = __db_vrfy_ccclose(cc)) != 0)
                return ret;
            return 0;
        }
    if (ret != DB_NOTFOUND) {
        (void)__db_vrfy_ccclose(cc);
        return ret;
    }
    ret = __db_vrfy_ccclose(cc);
    if (ret != 0)
        return ret;

    cip->refcnt = 1;
    data.data = cip;
    data.size = sizeof(VRFY_CHILDINFO);

    return (__db_put(cdbp, vdp->thread_info, vdp->txn, &key, &data, 0));
}

/*
 *	Increment the refcount of the VRFY_CHILDINFO struct that the child
 * cursor is pointing to.  (The caller has just retrieved this struct, and
 * passes it in as cip to save us a get.)
 */
static int __db_vrfy_childinc(DBC *dbc, VRFY_CHILDINFO *cip)
{
    struct db_dbt key, data;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    cip->refcnt++;
    data.data = cip;
    data.size = sizeof(VRFY_CHILDINFO);

    return (__dbc_put(dbc, &key, &data, DB_CURRENT));
}

/*
 *	Sets a cursor created with __db_vrfy_childcursor to the first
 *	child of the given pgno, and returns it in the third arg.
 */
int __db_vrfy_ccset(DBC *dbc, db_pgno_t pgno, VRFY_CHILDINFO **cipp)
{
    struct db_dbt key, data;
    int ret;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    key.data = &pgno;
    key.size = sizeof(db_pgno_t);

    if ((ret = __dbc_get(dbc, &key, &data, DB_SET)) != 0)
        return ret;

    DB_ASSERT(dbc->env, data.size == sizeof(VRFY_CHILDINFO));
    *cipp = (VRFY_CHILDINFO *)data.data;

    return 0;
}

/*
 *	Gets the next child of the given cursor created with
 *	__db_vrfy_childcursor, and returns it in the memory provided in the
 *	second arg.
 */
int __db_vrfy_ccnext(DBC *dbc, VRFY_CHILDINFO **cipp)
{
    struct db_dbt key, data;
    int ret;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    if ((ret = __dbc_get(dbc, &key, &data, DB_NEXT_DUP)) != 0)
        return ret;

    DB_ASSERT(dbc->env, data.size == sizeof(VRFY_CHILDINFO));
    *cipp = (VRFY_CHILDINFO *)data.data;

    return 0;
}

/*
 *	Closes the cursor created with __db_vrfy_childcursor.
 *
 *	This doesn't actually do anything interesting now, but it's
 *	not inconceivable that we might change the internal database usage
 *	and keep the interfaces the same, and a function call here or there
 *	seldom hurts anyone.
 */
int __db_vrfy_ccclose(DBC *dbc)
{

    return (__dbc_close(dbc));
}

/*
 *	Constructor for VRFY_PAGEINFO;  allocates and initializes.
 */
static int __db_vrfy_pageinfo_create(struct __env *env, VRFY_PAGEINFO **pipp)
{
    VRFY_PAGEINFO *pip;
    int ret;

    /*
     * pageinfo structs are sometimes allocated here and sometimes
     * allocated by fetching them from a database with DB_DBT_MALLOC.
     * There's no easy way for the destructor to tell which was
     * used, and so we always allocate with __os_umalloc so we can free
     * with free.
     */
    ret = __os_umalloc(env, sizeof(VRFY_PAGEINFO), &pip);
    if (ret != 0)
        return ret;
    memset(pip, 0, sizeof(VRFY_PAGEINFO));

    *pipp = pip;
    return 0;
}

/*
 *	Set up salvager database.
 */
int __db_salvage_init(VRFY_DBINFO *vdp)
{
    struct db *dbp;
    int ret;

    if ((ret = __db_create_internal(&dbp, NULL, 0)) != 0)
        return ret;

    ret = __db_set_pagesize(dbp, 1024);
    if (ret != 0)
        goto err;

    if ((ret = __db_open(dbp, vdp->thread_info, NULL, NULL, NULL, DB_BTREE, DB_CREATE, 0,
                         PGNO_BASE_MD)) != 0)
        goto err;

    vdp->salvage_pages = dbp;
    return 0;

err:
    (void)__db_close(dbp, NULL, 0);
    return ret;
}

/*
 *	Close salvager database.
 */
int __db_salvage_destroy(VRFY_DBINFO *vdp)
{
    return (vdp->salvage_pages == NULL ? 0 : __db_close(vdp->salvage_pages, NULL, 0));
}

/*
 *	Get the next (first) unprinted page in the database of pages we need to
 *	print still.  Delete entries for any already-printed pages we encounter
 *	in this search, as well as the page we're returning.
 */
int __db_salvage_getnext(VRFY_DBINFO *vdp, DBC **dbcp, db_pgno_t *pgnop, uint32_t *pgtypep,
    int skip_overflow)
{
    struct db_dbt key, data;
    int ret;
    uint32_t pgtype;

    struct db *dbp = vdp->salvage_pages;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    if (*dbcp == NULL && (ret = __db_cursor(dbp, vdp->thread_info, vdp->txn, dbcp, 0)) != 0)
        return ret;

    while ((ret = __dbc_get(*dbcp, &key, &data, DB_NEXT)) == 0) {
        DB_ASSERT(dbp->env, data.size == sizeof(uint32_t));
        memcpy(&pgtype, data.data, sizeof(pgtype));

        if (skip_overflow && pgtype == SALVAGE_OVERFLOW)
            continue;

        ret = __dbc_del(*dbcp, 0);
        if (ret != 0)
            return ret;
        if (pgtype != SALVAGE_IGNORE) {
            DB_ASSERT(dbp->env, key.size == sizeof(db_pgno_t));
            DB_ASSERT(dbp->env, data.size == sizeof(uint32_t));

            *pgnop = *(db_pgno_t *)key.data;
            *pgtypep = *(uint32_t *)data.data;
            break;
        }
    }

    return ret;
}

/*
 *	Return whether or not the given pgno is already marked
 *	SALVAGE_IGNORE (meaning that we don't need to print it again).
 *
 *	Returns DB_KEYEXIST if it is marked, 0 if not, or another error on
 *	error.
 */
int __db_salvage_isdone(VRFY_DBINFO *vdp, db_pgno_t pgno)
{
    struct db_dbt key, data;
    int ret;

    struct db *dbp = vdp->salvage_pages;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    uint32_t currtype = SALVAGE_INVALID;
    data.data = &currtype;
    data.ulen = sizeof(uint32_t);
    data.flags = DB_DBT_USERMEM;

    key.data = &pgno;
    key.size = sizeof(db_pgno_t);

    /*
     * Put an entry for this page, with pgno as key and type as data,
     * unless it's already there and is marked done.
     * If it's there and is marked anything else, that's fine--we
     * want to mark it done.
     */
    ret = __db_get(dbp, vdp->thread_info, vdp->txn, &key, &data, 0);
    if (ret == 0) {
        /*
         * The key's already here.  Check and see if it's already
         * marked done.  If it is, return DB_KEYEXIST.  If it's not,
         * return 0.
         */
        if (currtype == SALVAGE_IGNORE)
            return DB_KEYEXIST;
        else
            return 0;
    } else if (ret != DB_NOTFOUND)
        return ret;

    /* The pgno is not yet marked anything; return 0. */
    return 0;
}

/*
 *	Mark as done a given page.
 */
int __db_salvage_markdone(VRFY_DBINFO *vdp, db_pgno_t pgno)
{
    struct db_dbt key, data;
    int pgtype, ret;

    pgtype = SALVAGE_IGNORE;
    struct db *dbp = vdp->salvage_pages;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    uint32_t currtype = SALVAGE_INVALID;
    data.data = &currtype;
    data.ulen = sizeof(uint32_t);
    data.flags = DB_DBT_USERMEM;

    key.data = &pgno;
    key.size = sizeof(db_pgno_t);

    /*
     * Put an entry for this page, with pgno as key and type as data,
     * unless it's already there and is marked done.
     * If it's there and is marked anything else, that's fine--we
     * want to mark it done, but db_salvage_isdone only lets
     * us know if it's marked IGNORE.
     *
     * We don't want to return DB_KEYEXIST, though;  this will
     * likely get passed up all the way and make no sense to the
     * application.  Instead, use DB_VERIFY_BAD to indicate that
     * we've seen this page already--it probably indicates a
     * multiply-linked page.
     */
    ret = __db_salvage_isdone(vdp, pgno);
    if (ret != 0)
        return ret == DB_KEYEXIST ? DB_VERIFY_BAD : ret;

    data.size = sizeof(uint32_t);
    data.data = &pgtype;

    return (__db_put(dbp, vdp->thread_info, vdp->txn, &key, &data, 0));
}

/*
 *	If it has not yet been printed, make note of the fact that a page
 *	must be dealt with later.
 */
int __db_salvage_markneeded(VRFY_DBINFO *vdp, db_pgno_t pgno, uint32_t pgtype)
{
    struct db_dbt key, data;

    struct db *dbp = vdp->salvage_pages;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));

    key.data = &pgno;
    key.size = sizeof(db_pgno_t);

    data.data = &pgtype;
    data.size = sizeof(uint32_t);

    /*
     * Put an entry for this page, with pgno as key and type as data,
     * unless it's already there, in which case it's presumably
     * already been marked done.
     */
    int ret = __db_put(dbp, vdp->thread_info, vdp->txn, &key, &data, DB_NOOVERWRITE);
    return ret == DB_KEYEXIST ? 0 : ret;
}

/*
 *	Print out a struct db_dbt data element from a verification routine.
 */
int __db_vrfy_prdbt(struct db_dbt *dbtp, int checkprint, const char *prefix, void *handle,
    int (*callback)(void *, const void *), int is_recno, int is_heap, VRFY_DBINFO *vdp)
{
    if (vdp != NULL) {
        /*
         * If vdp is non-NULL, we might be the first key in the
         * "fake" subdatabase used for key/data pairs we can't
         * associate with a known subdb.
         *
         * Check and clear the SALVAGE_PRINTHEADER flag;  if
         * it was set, print a subdatabase header.
         */
        if (f_isset(vdp->flags, SALVAGE_PRINTHEADER)) {
            (void)__db_prheader(NULL, "__OTHER__", 0, 0, handle, callback, vdp, 0);
            f_clear(&vdp->flags, SALVAGE_PRINTHEADER);
            f_set(&vdp->flags, SALVAGE_PRINTFOOTER);
        }

        /*
         * Even if the printable flag wasn't set by our immediate
         * caller, it may be set on a salvage-wide basis.
         */
        if (f_isset(vdp->flags, SALVAGE_PRINTABLE))
            checkprint = 1;
    }
    return (__db_prdbt(dbtp, checkprint, prefix, handle, callback, is_recno, is_heap));
}
