#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1998, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

/*
 *	Truncate a database.
 */
int __heap_truncate(DBC *dbc, uint32_t *countp)
{
    struct db_lock lock, meta_lock;
    struct db_dbt log_dbt;
    HEAPHDR *hdr;
    HEAPMETA *meta;
    HEAPPG *pg;
    int i, ret, t_ret;

    lock_init(&lock);
    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    uint32_t count = 0;
    uint32_t next_region = FIRST_HEAP_RPAGE;
    uint32_t region_size = HEAP_REGION_SIZE(dbp);

    /* Traverse the entire database, starting with the metadata pg. */
    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __db_lget(dbc, LCK_ALWAYS, pgno, DB_LOCK_WRITE, 0, &meta_lock)) != 0)
        return ret;
    if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY, &meta)) != 0) {
        __TLPUT(dbc, lock);
        goto err;
    }

    for (;;) {
        pgno++;
        if ((ret = __db_lget(dbc, LCK_COUPLE, pgno, DB_LOCK_WRITE, 0, &lock)) != 0)
            break;
        if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY, &pg)) != 0) {
            if (ret == DB_PAGE_NOTFOUND)
                ret = 0;
            break;
        }
        if (DBC_LOGGING(dbc)) {
            memset(&log_dbt, 0, sizeof(struct db_dbt));
            log_dbt.data = pg;
            log_dbt.size = dbp->pgsize;
            ret = __heap_trunc_page_log(dbp, dbc->txn, heap_page_lsn_ref(pg), 0, pgno, &log_dbt,
                                             (pgno == next_region), heap_page_lsn_ref(pg));
            if (ret != 0)
                goto err;
        } else
            lsn_set_not_logged(heap_page_lsn_ref(pg));

        if (pgno == next_region) {
            DB_ASSERT(dbp->env, heap_page_get_type(pg) == P_IHEAP);
            next_region += region_size + 1;
        } else {
            /*
             * We can't use pg->entries to calculate the record
             * count, because it can include split records.  So we
             * check the header for each entry and only count
             * non-split records and the first piece of split
             * records. But if the page is empty, there's no work to
             * do.
             */
            if (heap_page_get_entries(pg) != 0)
                for (i = 0; i <= HEAP_HIGHINDX(pg); i++) {
                    if (heap_page_offsettbl(dbp, pg)[i] == 0)
                        continue;
                    hdr = (HEAPHDR *)heap_page_entry(dbp, pg, i);
                    if (!f8_isset((hdr)->flags, HEAP_RECSPLIT) || f8_isset((hdr)->flags, HEAP_RECFIRST))
                        count++;
                }
        }
        ret = __memp_fput(mpf, dbc->thread_info, pg, dbc->priority);
        if (ret != 0)
            break;
        if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_FREE, &pg)) != 0)
            break;
    }
    if ((t_ret = __TLPUT(dbc, lock)) != 0 && ret == 0)
        ret = t_ret;

    if (countp != NULL && ret == 0)
        *countp = count;

    if (DBC_LOGGING(dbc)) {
        ret = __heap_trunc_meta_log(dbp, dbc->txn, dbmeta_lsn_ref(&meta->dbmeta), 0, meta->dbmeta.pgno,
                                         meta->dbmeta.last_pgno, meta->dbmeta.key_count,
                                         meta->dbmeta.record_count, meta->curregion, meta->nregions,
                                         dbmeta_lsn_ref(&meta->dbmeta));
        if (ret != 0)
            goto err;
    } else
        lsn_set_not_logged(dbmeta_lsn_ref(&meta->dbmeta));
    meta->dbmeta.key_count = 0;
    meta->dbmeta.record_count = 0;
    meta->dbmeta.last_pgno = PGNO_BASE_MD + 1;
    meta->curregion = 1;
    meta->nregions = 1;

    if ((ret = __memp_ftruncate(mpf, dbc->txn, dbc->thread_info, PGNO_BASE_MD + 1,
                                MP_TRUNC_NOCACHE)) != 0)
        goto err;

    /* Create the first region. */
    pgno = PGNO_BASE_MD + 1;
    if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY,
                           &pg)) != 0)
        goto err;

    memset(pg, 0, dbp->pgsize);
    heap_page_init(pg, dbp->pgsize, 1, P_IHEAP);
    ret = __db_log_page(dbp, dbc->txn, &pg->lsn, pgno, (PAGE *)pg);
    if ((t_ret = __memp_fput(mpf, dbc->thread_info, pg, dbp->priority)) != 0 && ret == 0)
        ret = t_ret;

err:
    if ((t_ret = __memp_fput(mpf, dbc->thread_info, meta, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __TLPUT(dbc, meta_lock)) && ret == 0)
        ret = t_ret;
    return ret;
}
