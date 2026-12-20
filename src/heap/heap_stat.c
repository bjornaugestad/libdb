#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_page.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

#ifdef HAVE_STATISTICS
/*
 *	Gather/print the heap statistics
 */
int __heap_stat(DBC *dbc, void *spp, uint32_t flags)
{
    struct db_lock metalock;
    int ret, t_ret, write_meta;

    struct db *dbp = dbc->dbp;
    ENV *env = dbp->env;

    HEAPMETA *meta = NULL;
    lock_init(&metalock);
    DB_MPOOLFILE *mpf = dbp->mpf;
    struct db_heap_stat *sp = NULL;
    ret = t_ret = write_meta = 0;

    /* Allocate and clear the structure. */
    ret = __os_umalloc(env, sizeof(*sp), &sp);
    if (ret != 0)
        goto err;
    memset(sp, 0, sizeof(*sp));

    /* Get the metadata page for the entire database. */
    db_pgno_t metapgno = PGNO_BASE_MD;
    ret = __db_lget(dbc, 0, metapgno, DB_LOCK_READ, 0, &metalock);
    if (ret != 0)
        goto err;
    ret = __memp_fget(mpf, &metapgno, dbc->thread_info, dbc->txn, 0, &meta);
    if (ret != 0)
        goto err;

    sp->heap_metaflags = meta->dbmeta.flags;
    sp->heap_pagecnt = meta->dbmeta.last_pgno + 1;
    sp->heap_pagesize = meta->dbmeta.pagesize;
    sp->heap_magic = meta->dbmeta.magic;
    sp->heap_version = meta->dbmeta.version;
    sp->heap_nregions = meta->nregions;
    sp->heap_regionsize = meta->region_size;

    if (flags_isset(flags, DB_FAST_STAT)) {
        sp->heap_nrecs = meta->dbmeta.record_count;
    } else {
        /* Count the entries in the database. */
        ret = __heap_traverse(dbc, __heap_stat_callback, sp);
        if (ret != 0)
            goto err;

        write_meta = !f_isset(dbp->flags, DB_AM_RDONLY) && (!MULTIVERSION(dbp) || dbc->txn != NULL);
        if (write_meta) {
            ret = __memp_fput(mpf, dbc->thread_info, meta, dbc->priority);
            meta = NULL;
            if ((t_ret = __LPUT(dbc, metalock)) != 0 && ret == 0)
                ret = t_ret;
            if (ret != 0)
                goto err;

            ret = __db_lget(dbc, 0, metapgno, DB_LOCK_WRITE, 0, &metalock);
            if (ret != 0)
                goto err;
            if ((ret = __memp_fget(mpf, &metapgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                                   &meta)) != 0)
                goto err;

            meta->dbmeta.key_count = sp->heap_nrecs;
            meta->dbmeta.record_count = sp->heap_nrecs;
        }
    }

    *(struct db_heap_stat **)spp = sp;

err: /* Discard metadata page. */
    if ((t_ret = __LPUT(dbc, metalock)) != 0 && ret == 0)
        ret = t_ret;
    if (meta != NULL && (t_ret = __memp_fput(mpf, dbc->thread_info, meta, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;

    if (ret != 0 && sp != NULL) {
        free(sp);
        *(struct db_btree_stat **)spp = NULL;
    }

    return ret;
}

/*
 *	Display heap statistics.
 */
int __heap_stat_print(DBC *dbc, uint32_t flags)
{
    struct db_heap_stat *sp;
    int ret;

    struct db *dbp = dbc->dbp;
    ENV *env = dbp->env;

    if ((ret = __heap_stat(dbc, &sp, flags_isset(flags, DB_FAST_STAT))) != 0)
        return ret;

    if (flags_isset(flags, DB_STAT_ALL)) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Default Heap database information:");
    }
    __db_msg(env, "%lx\tHeap magic number", (unsigned long)sp->heap_magic);
    __db_msg(env, "%lu\tHeap version number", (unsigned long)sp->heap_version);
    __db_dl(env, "Underlying database page size", (unsigned long)sp->heap_pagesize);
    __db_dl(env, "Number of records in the database", (unsigned long)sp->heap_nrecs);
    __db_dl(env, "Number of database pages", (unsigned long)sp->heap_pagecnt);
    __db_dl(env, "Number of database regions", (unsigned long)sp->heap_nregions);
    __db_dl(env, "Number of pages in a region", (unsigned long)sp->heap_regionsize);

    free(sp);

    return 0;
}

/*
 *	Display the current cursor.
 */
void __heap_print_cursor(DBC *dbc __attribute__((unused)))
{

    return;
}

/*
 *	Statistics callback.
 */
int __heap_stat_callback(DBC *dbc, PAGE *h, void *cookie, int *putp)
{
    HEAPHDR *hdr;
    int i;

    struct db *dbp = dbc->dbp;
    struct db_heap_stat *sp = cookie;
    *putp = 0;

    switch (page_get_type(h)) {
    case P_HEAP:
        /*
         * We can't just use NUM_ENT, otherwise we'd mis-count split
         * records.
         */
        for (i = 0; i < page_get_entries(h); i++) {
            hdr = (HEAPHDR *)p_entry(dbp, h, i);
            if (!f8_isset((hdr)->flags, HEAP_RECSPLIT) || f8_isset((hdr)->flags, HEAP_RECFIRST))
                sp->heap_nrecs++;
        }
        break;
    case P_HEAPMETA: /* Fallthrough */
    case P_IHEAP:    /* Fallthrough */
    default:
        break;
    }

    return 0;
}

#else /* !HAVE_STATISTICS */

int __heap_stat(DBC *dbc, void *spp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbc->env));
}
#endif

/*
 *	Walk a Heap database.
 */
int __heap_traverse(DBC *dbc, int (*callback)(DBC *, PAGE *, void *, int *), void *cookie)
{
    struct db_lock lock;
    PAGE *h;
    int already_put, ret, t_ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    lock_init(&lock);
    db_pgno_t pgno = FIRST_HEAP_DPAGE;

    for (;;) {
        already_put = 0;
        h = NULL;

        ret = __db_lget(dbc, 0, pgno, DB_LOCK_READ, 0, &lock);
        if (ret != 0)
            break;
        ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, 0, &h);
        if (ret != 0) {
            if (ret == DB_PAGE_NOTFOUND)
                ret = 0;
            if ((t_ret = __TLPUT(dbc, lock)) != 0 && ret == 0)
                ret = t_ret;
            break;
        }

        ret = callback(dbc, h, cookie, &already_put);

        if (!already_put && (t_ret = __memp_fput(mpf, dbc->thread_info, h, dbc->priority)) != 0 &&
            ret == 0)
            ret = t_ret;
        if ((t_ret = __TLPUT(dbc, lock)) != 0 && ret == 0)
            ret = t_ret;

        if (ret != 0)
            break;
        pgno++;
    }

    return ret;
}
