#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/heap.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"

static inline int rec_read_heap_addrem(struct __env *env, struct rec_state *s,
    void *td, void *data, __heap_addrem_args **args)
{
    int ret = rec_read(env, s, td, data,
        __heap_addrem_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_heap_pg_alloc(struct __env *env, struct rec_state *s,
    void *td, void *data, __heap_pg_alloc_args **args)
{
    int ret = rec_read(env, s, td, data,
        __heap_pg_alloc_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_heap_trunc_meta(struct __env *env, struct rec_state *s,
    void *td, void *data, __heap_trunc_meta_args **args)
{
    int ret = rec_read(env, s, td, data,
        __heap_trunc_meta_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_heap_trunc_page(struct __env *env, struct rec_state *s,
    void *td, void *data, __heap_trunc_page_args **args)
{
    int ret = rec_read(env, s, td, data,
        __heap_trunc_page_desc, sizeof(**args));
    *args = s->args;
    return ret;
}


/*
 *	Recovery function for addrem.
 */
int __heap_addrem_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __heap_addrem_args *argp;
    struct rec_state rec;
    PAGE *pagep, *regionp;
    int cmp_n, cmp_p, modified, oldspace, ret, space;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    pagep = NULL;
    REC_PRINT(__heap_addrem_print);
    ret = rec_read_heap_addrem(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;
    ret = rec_open_cursor(&rec, ip);
    if (ret != 0)
        goto out;
    db_pgno_t region_pgno = HEAP_REGION_PGNO(file_dbp, argp->pgno);

    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, done);
    modified = 0;
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);

    if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_ADD_HEAP) ||
        (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_REM_HEAP)) {
        /* We are either redo-ing an add or undoing a delete. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        ret = __heap_pitem(rec.dbc, pagep, argp->indx, argp->nbytes, &argp->hdr, &argp->dbt);
        if (ret != 0)
            goto out;
        modified = 1;
    } else if ((cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_ADD_HEAP) ||
               (cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_REM_HEAP)) {
        /* We are either undoing an add or redo-ing a delete. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        ret = __heap_ditem(rec.dbc, pagep, argp->indx, argp->nbytes);
        if (ret != 0)
            goto out;
        modified = 1;
    }

    if (modified) {
        REC_FGET(rec.mpf, ip, region_pgno, &regionp, done);
        if (DB_REDO(op))
            page_set_lsn(pagep, *lsnp);
        else
            page_set_lsn(pagep, argp->pagelsn);

        /* Update the available space bitmap, if necessary. */
        HEAP_CALCSPACEBITS(file_dbp, HEAP_FREESPACE(file_dbp, pagep), space);
        oldspace = HEAP_SPACE(file_dbp, regionp, argp->pgno - region_pgno - 1);
        if (space != oldspace) {
            REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &regionp);
            HEAP_SETSPACE(file_dbp, regionp, argp->pgno - region_pgno - 1, space);
        }
        ret = __memp_fput(rec.mpf, ip, regionp, rec.dbc->priority);
        if (ret != 0)
            goto out;
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for pg_alloc.
 */
int __heap_pg_alloc_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __heap_pg_alloc_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    HEAPMETA *meta = NULL;
    HEAPPG *pagep = NULL;

    REC_PRINT(__heap_pg_alloc_print);
    int ret = rec_read_heap_pg_alloc(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    int trunc = 0;
    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &meta)) != 0) {
        /* The metadata page must always exist on redo. */
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, pgno, ret);
            goto out;
        } else {
            ret = 0;
            goto done;
        }
    }
    int cmp_n = log_compare(lsnp, dbmeta_lsn_ref(&meta->dbmeta));
    int cmp_p = log_compare(dbmeta_lsn_ref(&meta->dbmeta), &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, dbmeta_lsn_ref(&meta->dbmeta), &argp->meta_lsn);
    CHECK_ABORT(env, op, cmp_n, dbmeta_lsn_ref(&meta->dbmeta), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
            goto out;
        }
        dbmeta_set_lsn(&meta->dbmeta, *lsnp);
        if (argp->pgno > meta->dbmeta.last_pgno)
            meta->dbmeta.last_pgno = argp->pgno;
        if (argp->ptype == P_IHEAP && HEAP_REGION_NUM(file_dbp, argp->pgno) > meta->nregions)
            meta->nregions = HEAP_REGION_NUM(file_dbp, argp->pgno);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
            goto out;
        }
        dbmeta_set_lsn(&meta->dbmeta, argp->meta_lsn);
        if (meta->dbmeta.last_pgno != argp->last_pgno) {
            if (file_dbp->mpf->mfp->last_pgno == meta->dbmeta.last_pgno)
                trunc = 1;
            meta->dbmeta.last_pgno = argp->last_pgno;
        }
        if (argp->ptype == P_IHEAP && HEAP_REGION_NUM(file_dbp, argp->pgno) == meta->nregions) {
            do
                meta->nregions--;
            while (argp->last_pgno < (meta->nregions - 1) * HEAP_REGION_SIZE(file_dbp));
        }
    }
    /*
     * Fix up the allocated page.
     * If we're undoing and the page doesn't exist, there's nothing to do,
     * if the page does exist we simply zero it out.
     * Otherwise if we're redoing the operation, we have
     * to get the page (creating it if it doesn't exist), and update its
     * LSN.
     */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (DB_UNDO(op)) {
            ret = 0;
            goto do_meta;
        }
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
    }

    cmp_n = log_compare(lsnp, heap_page_lsn_ref(pagep));
    if (DB_REDO(op) && lsn_is_zero(heap_page_get_lsn(pagep))) {
        if ((ret = __memp_dirty(rec.mpf, &pagep, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, pagep->pgno, ret);
            goto out;
        }
        heap_page_init(pagep, file_dbp->pgsize, argp->pgno, argp->ptype);
        heap_page_set_lsn(pagep, *lsnp);
    } else if ((cmp_n == 0 || lsn_is_zero(heap_page_get_lsn(pagep))) && DB_UNDO(op)) {
        if (argp->pgno == file_dbp->mpf->mfp->last_pgno)
            trunc = 1;
        else if (!lsn_is_zero(heap_page_get_lsn(pagep))) {
            if ((ret = __memp_dirty(rec.mpf, &pagep, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, pagep->pgno, ret);
                goto out;
            }
            memset(pagep, 0, file_dbp->pgsize);
        }
    }
    /* If the page is newly allocated and aborted, give it back. */
    if (pagep != NULL && (trunc == 1 || (lsn_is_zero(heap_page_get_lsn(pagep)) && heap_page_get_type(pagep) != P_IHEAP))) {
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        if (ret != 0)
            goto out;
        pagep = NULL;
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_FREE, &pagep)) != 0)
            goto out;
        if (trunc == 0 && argp->pgno <= rec.mpf->mfp->last_flushed_pgno) {
            /*
             * If this page is on disk we need to zero it.
             * This is safe since we never free pages other
             * than backing out an allocation, so there can
             * not be a previous allocate and free of this
             * page that is reflected on disk.
             */
            ret = __db_zero_extend(env, rec.mpf->fhp, argp->pgno, argp->pgno, file_dbp->pgsize);
            if (ret !=
                0)
                goto out;
        }
    }
    /*
     * Keep the region high_pgno up to date	This not logged so we
     * always need to check it.
     */
    if (DB_REDO(op)) {
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        if (ret != 0)
            goto out;
        pagep = NULL;
        pgno = HEAP_REGION_PGNO(file_dbp, argp->pgno);
        if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &pagep)) != 0)
            goto out;
        if (pagep->high_pgno >= argp->pgno)
            goto done;
        if ((ret = __memp_dirty(rec.mpf, &pagep, ip, NULL, DB_PRIORITY_UNCHANGED, 0)) != 0)
            goto done;
        pagep->high_pgno = argp->pgno;
    }

do_meta:
    if (trunc == 1 && (ret = __memp_ftruncate(rec.mpf, NULL, ip, meta->dbmeta.last_pgno + 1,
                                              MP_TRUNC_RECOVER | MP_TRUNC_NOCACHE)) != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (meta != NULL)
        (void)__memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for trunc_meta.
 */
int __heap_trunc_meta_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __heap_trunc_meta_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__heap_trunc_meta_print);
    int ret = rec_read_heap_trunc_meta(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;
    ret = rec_open_cursor(&rec, ip);
    if (ret != 0)
        goto out;

    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, done);
    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    HEAPMETA *meta = (HEAPMETA *)pagep;

    if (cmp_n == 0 && DB_UNDO(op)) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        meta->dbmeta.last_pgno = argp->last_pgno;
        meta->dbmeta.key_count = argp->key_count;
        meta->dbmeta.record_count = argp->record_count;
        meta->curregion = argp->curregion;
        meta->nregions = argp->nregions;
        dbmeta_set_lsn(&meta->dbmeta, argp->pagelsn);
    } else if (cmp_p == 0 && DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        /* last_pgno to 1 to account for region page */
        meta->dbmeta.last_pgno = 1;
        meta->dbmeta.key_count = 0;
        meta->dbmeta.record_count = 0;
        meta->curregion = FIRST_HEAP_RPAGE;
        meta->nregions = 1;
        dbmeta_set_lsn(&meta->dbmeta, *lsnp);
        if ((ret = __memp_ftruncate(rec.mpf, rec.dbc->txn, ip, PGNO_BASE_MD + 1, MP_TRUNC_NOCACHE)) != 0)
            goto out;
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for trunc_page.
 */
int __heap_trunc_page_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __heap_trunc_page_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__heap_trunc_page_print);
    int ret = rec_read_heap_trunc_page(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;
    ret = rec_open_cursor(&rec, ip);
    if (ret != 0)
        goto out;

    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (DB_REDO(op))
            goto done;
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
    }
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);

    if (DB_UNDO(op) && lsn_is_zero(page_get_lsn(pagep))) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        memcpy(pagep, argp->old_data.data, argp->old_data.size);
        page_set_lsn(pagep, argp->pagelsn);
    } else if (cmp_p == 0 && DB_REDO(op)) {
        ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
        if (ret != 0)
            goto out;
        pagep = NULL;
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, rec.dbc->thread_info, rec.dbc->txn, DB_MPOOL_FREE,
                               &pagep)) != 0)
            goto out;
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    return rec_close(rec.args, rec.dbc, ret);
}
