#include "dbinc/db_dbt.h"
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
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/mp.h"

/*
 *	Traverse a chain of overflow pages and call the callback routine
 * on each one.  The calling convention for the callback is:
 *	callback(dbc, page, cookie, did_put),
 * where did_put is a return value indicating if the page in question has
 * already been returned to the mpool.
 */
int __db_traverse_big(DBC *dbc, db_pgno_t pgno, int (*callback)(DBC *, PAGE *, void *, int *),
    void *cookie)
{
    PAGE *p;
    int did_put, ret;

    DB_MPOOLFILE *mpf = dbc->dbp->mpf;

    do {
        did_put = 0;
        ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, 0, &p);
        if (ret != 0)
            return ret;
        /*
         * If we are freeing pages only process the overflow
         * chain if the head of the chain has a refcount of 1.
         */
        pgno = page_get_next_pgno(p);
        if (callback == __db_truncate_callback && OV_REF(p) != 1)
            pgno = PGNO_INVALID;
        if ((ret = callback(dbc, p, cookie, &did_put)) == 0 && !did_put)
            ret = __memp_fput(mpf, dbc->thread_info, p, dbc->priority);
    } while (ret == 0 && pgno != PGNO_INVALID);

    return ret;
}

/*
 * This is the callback routine used during a delete of a subdatabase.
 * we are traversing a btree or hash table and trying to free all the
 * pages.  Since they share common code for duplicates and overflow
 * items, we traverse them identically and use this routine to do the
 * actual free.  The reason that this is callback is because hash uses
 * the same traversal code for statistics gathering.
 */
int __db_reclaim_callback(DBC *dbc, PAGE *p, void *cookie, int *putp)
{
    int ret;

    struct db *dbp = dbc->dbp;

    /*
     * We don't want to log the free of the root with the subdb.
     * If we abort then the subdb may not be openable to undo
     * the free.
     */
    if ((dbp->type == DB_BTREE || dbp->type == DB_RECNO) &&
        page_get_pgno(p) == ((BTREE *)dbp->bt_internal)->bt_root)
        return 0;
    ret = __db_free(dbc, p, *(uint32_t *)cookie);
    if (ret != 0)
        return ret;
    *putp = 1;

    return 0;
}

/*
 * This is the callback routine used during a truncate.
 * we are traversing a btree or hash table and trying to free all the
 * pages.
 */
int __db_truncate_callback(DBC *dbc, PAGE *p, void *cookie, int *putp)
{
    struct db_dbt ddbt, ldbt;
    db_indx_t indx, len, off, tlen, top;
    uint8_t *hk, type;
    int ret;

    top = page_get_entries(p);
    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    uint32_t *countp = cookie;
    *putp = 1;

    switch (page_get_type(p)) {
    case P_LBTREE:
        /* Skip for off-page duplicates and deleted items. */
        for (indx = 0; indx < top; indx += P_INDX) {
            type = get_bkeydata(dbp, p, indx + O_INDX)->type;
            if (!b_disset(type) && b_type(type) != B_DUPLICATE)
                ++*countp;
        }
        /* FALLTHROUGH */
    case P_IBTREE:
    case P_IRECNO:
    case P_INVALID:
        if (dbp->type != DB_HASH && ((BTREE *)dbp->bt_internal)->bt_root == page_get_pgno(p)) {
            type = dbp->type == DB_RECNO ? P_LRECNO : P_LBTREE;
            goto reinit;
        }
        break;
    case P_OVERFLOW:
        if ((ret = __memp_dirty(mpf, &p, dbc->thread_info, dbc->txn, dbc->priority, 0)) != 0)
            return ret;
        if (DBC_LOGGING(dbc)) {
            ret = __db_ovref_log(dbp, dbc->txn, page_lsn_ref(p), 0, p->pgno, -1, page_lsn_ref(p));
            if (ret != 0)
                return ret;
        } else
            lsn_set_not_logged(page_lsn_ref(p));
        if (--OV_REF(p) != 0)
            *putp = 0;
        break;
    case P_LRECNO:
        for (indx = 0; indx < top; indx += O_INDX) {
            type = get_bkeydata(dbp, p, indx)->type;
            if (!b_disset(type))
                ++*countp;
        }

        if (((BTREE *)dbp->bt_internal)->bt_root == page_get_pgno(p)) {
            type = P_LRECNO;
            goto reinit;
        }
        break;
    case P_LDUP:
        /* Correct for deleted items. */
        for (indx = 0; indx < top; indx += O_INDX)
            if (!b_disset(get_bkeydata(dbp, p, indx)->type))
                ++*countp;

        break;
    case P_HASH:
        /* Correct for on-page duplicates and deleted items. */
        for (indx = 0; indx < top; indx += P_INDX) {
            switch (*H_PAIRDATA(dbp, p, indx)) {
            case H_OFFDUP:
                break;
            case H_OFFPAGE:
            case H_KEYDATA:
                ++*countp;
                break;
            case H_DUPLICATE:
                tlen = LEN_HDATA(dbp, p, 0, indx);
                hk = H_PAIRDATA(dbp, p, indx);
                for (off = 0; off < tlen; off += len + 2 * sizeof(db_indx_t)) {
                    ++*countp;
                    memcpy(&len, HKEYDATA_DATA(hk) + off, sizeof(db_indx_t));
                }
                break;
            default:
                return (__db_pgfmt(dbp->env, p->pgno));
            }
        }
        /* Don't free the head of the bucket. */
        if (page_get_prev_pgno(p) == PGNO_INVALID) {
            type = P_HASH;

reinit:
            if ((ret = __memp_dirty(mpf, &p, dbc->thread_info, dbc->txn, dbc->priority, 0)) != 0)
                return ret;
            *putp = 0;
            if (DBC_LOGGING(dbc)) {
                memset(&ldbt, 0, sizeof(ldbt));
                memset(&ddbt, 0, sizeof(ddbt));
                ldbt.data = p;
                ldbt.size = p_overhead(dbp);
                ldbt.size += p->entries * sizeof(db_indx_t);
                ddbt.data = (uint8_t *)p + page_get_hf_offset(p);
                ddbt.size = dbp->pgsize - page_get_hf_offset(p);
                ret = __db_pg_init_log(dbp, dbc->txn, page_lsn_ref(p), 0, p->pgno, &ldbt, &ddbt);
                if (ret != 0)
                    return ret;
            } else
                lsn_set_not_logged(page_lsn_ref(p));

            page_init(p, dbp->pgsize, page_get_pgno(p), PGNO_INVALID, PGNO_INVALID, type == P_HASH ? 0 : 1,
                   type);
        }
        break;
    default:
        return (__db_pgfmt(dbp->env, p->pgno));
    }

    if (*putp == 1) {
        ret = __db_free(dbc, p, 0);
        if (ret != 0)
            return ret;
    } else {
        ret = __memp_fput(mpf, dbc->thread_info, p, dbc->priority);
        if (ret != 0)
            return ret;
        *putp = 1;
    }

    return 0;
}
