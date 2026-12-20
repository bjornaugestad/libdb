#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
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
#include "dbinc/db_lock.h"
#include "dbinc/db_lockreq.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/db_page.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"
#include "dbinc/lock.h"
#include "dbinc/fop.h"
#include "dbinc/btree.h"
#include "dbinc/hash.h"

#ifdef HAVE_DST
#include "sim_inject.h" /* DST planted-bug harness. */
#endif


static inline int rec_read_db_addrem(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_addrem_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_addrem_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_addrem_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_addrem_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_addrem_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_big(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_big_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_big_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_big_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_big_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_big_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_ovref(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_ovref_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_ovref_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_noop(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_noop_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_noop_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_alloc(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_alloc_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_alloc_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_free(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_free_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_free_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_freedata(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_freedata_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_freedata_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_init(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_init_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_init_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_trunc(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_trunc_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_trunc_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_realloc(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_realloc_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_realloc_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_sort_44(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_sort_44_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_sort_44_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_alloc_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_alloc_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_alloc_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_free_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_free_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_free_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pg_freedata_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pg_freedata_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pg_freedata_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_relink_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_relink_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_relink_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_relink(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_relink_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_relink_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_merge(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_merge_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_merge_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_db_pgno(struct __env *env, struct rec_state *s,
    void *td, void *data, __db_pgno_args **args)
{
    int ret = rec_read(env, s, td, data,
        __db_pgno_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

/*
 * This log message is generated whenever we add or remove a duplicate
 * to/from a duplicate page.  On recover, we just do the opposite.
 */
int __db_addrem_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_addrem_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_addrem_print);
    int ret = rec_read_db_addrem(env, &rec,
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
    int modified = 0;

    uint32_t opcode = OP_MODE_GET(argp->opcode);
    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if ((cmp_p == 0 && DB_REDO(op) && opcode == DB_ADD_DUP) ||
        (cmp_n == 0 && DB_UNDO(op) && opcode == DB_REM_DUP)) {
        /* Need to redo an add, or undo a delete. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if ((ret = __db_pitem(rec.dbc, pagep, argp->indx, argp->nbytes,
                              argp->hdr.size == 0 ? NULL : &argp->hdr,
                              argp->dbt.size == 0 ? NULL : &argp->dbt)) != 0)
            goto out;
        modified = 1;

    } else if ((cmp_n == 0 && DB_UNDO(op) && opcode == DB_ADD_DUP) ||
               (cmp_p == 0 && DB_REDO(op) && opcode == DB_REM_DUP)) {
        /* Need to undo an add, or redo a delete. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        ret = __db_ditem(rec.dbc, pagep, argp->indx, argp->nbytes);
        if (ret != 0)
            goto out;
        modified = 1;
    }

    if (modified) {
#if defined(HAVE_DST)
#if DB_DST_BUG(6)
        /*
         * PLANTED BUG REDONOSTAMP (DB_DST_INJECT_BUG=6): apply the
         * redo/undo but SKIP stamping the page LSN, so LSN(pagep)
         * never advances past this record.  The idempotency guard
         * (cmp_p == 0) therefore still holds on a SECOND recovery
         * pass, which re-applies the same redo -- recovery is no
         * longer idempotent.  test_sim_recover_idempotent's
         * "identical state hash across two recoveries" invariant
         * fires.  Compiled out of every normal build.
         */
        ;
#else
        if (DB_REDO(op))
            page_set_lsn(pagep, *lsnp);
        else
            page_set_lsn(pagep, argp->pagelsn);
#endif
#else
        if (DB_REDO(op))
            page_set_lsn(pagep, *lsnp);
        else
            page_set_lsn(pagep, argp->pagelsn);
#endif
    }

    ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 * This log message is generated whenever we add or remove a duplicate
 * to/from a duplicate page.  On recover, we just do the opposite.
 */
int __db_addrem_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_addrem_42_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_addrem_print);
    int ret = rec_read_db_addrem_42(env, &rec,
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
    int modified = 0;

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_ADD_DUP) ||
        (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_REM_DUP)) {
        /* Need to redo an add, or undo a delete. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if ((ret = __db_pitem(rec.dbc, pagep, argp->indx, argp->nbytes,
                              argp->hdr.size == 0 ? NULL : &argp->hdr,
                              argp->dbt.size == 0 ? NULL : &argp->dbt)) != 0)
            goto out;
        modified = 1;

    } else if ((cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_ADD_DUP) ||
               (cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_REM_DUP)) {
        /* Need to undo an add, or redo a delete. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        ret = __db_ditem(rec.dbc, pagep, argp->indx, argp->nbytes);
        if (ret != 0)
            goto out;
        modified = 1;
    }

    if (modified) {
        if (DB_REDO(op))
            page_set_lsn(pagep, *lsnp);
        else
            page_set_lsn(pagep, argp->pagelsn);
    }

    ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

int __db_big_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_big_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_big_print);
    int ret = rec_read_db_big(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    uint32_t opcode = OP_MODE_GET(argp->opcode);
    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, ppage);
    int modified = 0;

    /*
     * There are three pages we need to check.  The one on which we are
     * adding data, the previous one whose next_pointer may have
     * been updated, and the next one whose prev_pointer may have
     * been updated.
     */
    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if ((cmp_p == 0 && DB_REDO(op) && opcode == DB_ADD_BIG) ||
        (cmp_n == 0 && DB_UNDO(op) && opcode == DB_REM_BIG)) {
        /* We are either redo-ing an add, or undoing a delete. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->pgno, argp->prev_pgno, argp->next_pgno, 0,
               P_OVERFLOW);
        OV_LEN(pagep) = argp->dbt.size;
        OV_REF(pagep) = 1;
        memcpy((uint8_t *)pagep + p_overhead(file_dbp), argp->dbt.data, argp->dbt.size);
        page_set_prev_pgno(pagep, argp->prev_pgno);
        modified = 1;
    } else if ((cmp_n == 0 && DB_UNDO(op) && opcode == DB_ADD_BIG) ||
               (cmp_p == 0 && DB_REDO(op) && opcode == DB_REM_BIG)) {
        /*
         * We are either undo-ing an add or redo-ing a delete.
         * The page is about to be reclaimed in either case, so
         * there really isn't anything to do here.
         */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        modified = 1;
    } else if (cmp_p == 0 && DB_REDO(op) && opcode == DB_APPEND_BIG) {
        /* We are redoing an append. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        memcpy((uint8_t *)pagep + p_overhead(file_dbp) + OV_LEN(pagep), argp->dbt.data,
               argp->dbt.size);
        OV_LEN(pagep) += argp->dbt.size;
        modified = 1;
    } else if (cmp_n == 0 && DB_UNDO(op) && opcode == DB_APPEND_BIG) {
        /* We are undoing an append. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        OV_LEN(pagep) -= argp->dbt.size;
        memset((uint8_t *)pagep + p_overhead(file_dbp) + OV_LEN(pagep), 0, argp->dbt.size);
        modified = 1;
    }
    if (modified)
        page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->pagelsn);

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    pagep = NULL;
    if (ret != 0)
        goto out;

    /*
     * We only delete a whole chain of overflow items, and appends only
     * apply to a single page.  Adding a page is the only case that
     * needs to update the chain.
     */
ppage:
    if (opcode != DB_ADD_BIG)
        goto done;

    /* Now check the previous page. */
    if (argp->prev_pgno != PGNO_INVALID) {
        REC_FGET(rec.mpf, ip, argp->prev_pgno, &pagep, npage);
        modified = 0;

        cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
        cmp_p = log_compare(page_lsn_ref(pagep), &argp->prevlsn);
        CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->prevlsn);
        CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

        if (cmp_p == 0 && DB_REDO(op) && opcode == DB_ADD_BIG) {
            /* Redo add, undo delete. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_next_pgno(pagep, argp->pgno);
            modified = 1;
        } else if (cmp_n == 0 && DB_UNDO(op) && opcode == DB_ADD_BIG) {
            /* Redo delete, undo add. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_next_pgno(pagep, argp->next_pgno);
            modified = 1;
        }
        if (modified)
            page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->prevlsn);
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        pagep = NULL;
        if (ret != 0)
            goto out;
    }
    pagep = NULL;

    /* Now check the next page.  Can only be set on a delete. */
npage:
    if (argp->next_pgno != PGNO_INVALID) {
        REC_FGET(rec.mpf, ip, argp->next_pgno, &pagep, done);
        modified = 0;

        cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
        cmp_p = log_compare(page_lsn_ref(pagep), &argp->nextlsn);
        CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->nextlsn);
        CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
        if (cmp_p == 0 && DB_REDO(op)) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_prev_pgno(pagep, PGNO_INVALID);
            modified = 1;
        } else if (cmp_n == 0 && DB_UNDO(op)) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_prev_pgno(pagep, argp->pgno);
            modified = 1;
        }
        if (modified)
            page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->nextlsn);
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        pagep = NULL;
        if (ret != 0)
            goto out;
    }
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

int __db_big_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_big_42_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_big_print);
    int ret = rec_read_db_big_42(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, ppage);
    int modified = 0;

    /*
     * There are three pages we need to check.  The one on which we are
     * adding data, the previous one whose next_pointer may have
     * been updated, and the next one whose prev_pointer may have
     * been updated.
     */
    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_ADD_BIG) ||
        (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_REM_BIG)) {
        /* We are either redo-ing an add, or undoing a delete. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->pgno, argp->prev_pgno, argp->next_pgno, 0,
               P_OVERFLOW);
        OV_LEN(pagep) = argp->dbt.size;
        OV_REF(pagep) = 1;
        memcpy((uint8_t *)pagep + p_overhead(file_dbp), argp->dbt.data, argp->dbt.size);
        page_set_prev_pgno(pagep, argp->prev_pgno);
        modified = 1;
    } else if ((cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_ADD_BIG) ||
               (cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_REM_BIG)) {
        /*
         * We are either undo-ing an add or redo-ing a delete.
         * The page is about to be reclaimed in either case, so
         * there really isn't anything to do here.
         */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        modified = 1;
    } else if (cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_APPEND_BIG) {
        /* We are redoing an append. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        memcpy((uint8_t *)pagep + p_overhead(file_dbp) + OV_LEN(pagep), argp->dbt.data,
               argp->dbt.size);
        OV_LEN(pagep) += argp->dbt.size;
        modified = 1;
    } else if (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_APPEND_BIG) {
        /* We are undoing an append. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        OV_LEN(pagep) -= argp->dbt.size;
        memset((uint8_t *)pagep + p_overhead(file_dbp) + OV_LEN(pagep), 0, argp->dbt.size);
        modified = 1;
    }
    if (modified)
        page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->pagelsn);

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    pagep = NULL;
    if (ret != 0)
        goto out;

    /*
     * We only delete a whole chain of overflow items, and appends only
     * apply to a single page.  Adding a page is the only case that
     * needs to update the chain.
     */
ppage:
    if (argp->opcode != DB_ADD_BIG)
        goto done;

    /* Now check the previous page. */
    if (argp->prev_pgno != PGNO_INVALID) {
        REC_FGET(rec.mpf, ip, argp->prev_pgno, &pagep, npage);
        modified = 0;

        cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
        cmp_p = log_compare(page_lsn_ref(pagep), &argp->prevlsn);
        CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->prevlsn);
        CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

        if (cmp_p == 0 && DB_REDO(op) && argp->opcode == DB_ADD_BIG) {
            /* Redo add, undo delete. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_next_pgno(pagep, argp->pgno);
            modified = 1;
        } else if (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DB_ADD_BIG) {
            /* Redo delete, undo add. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_next_pgno(pagep, argp->next_pgno);
            modified = 1;
        }
        if (modified)
            page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->prevlsn);
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        pagep = NULL;
        if (ret != 0)
            goto out;
    }
    pagep = NULL;

    /* Now check the next page.  Can only be set on a delete. */
npage:
    if (argp->next_pgno != PGNO_INVALID) {
        REC_FGET(rec.mpf, ip, argp->next_pgno, &pagep, done);
        modified = 0;

        cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
        cmp_p = log_compare(page_lsn_ref(pagep), &argp->nextlsn);
        CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->nextlsn);
        CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
        if (cmp_p == 0 && DB_REDO(op)) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_prev_pgno(pagep, PGNO_INVALID);
            modified = 1;
        } else if (cmp_n == 0 && DB_UNDO(op)) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            page_set_prev_pgno(pagep, argp->pgno);
            modified = 1;
        }
        if (modified)
            page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->nextlsn);
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        pagep = NULL;
        if (ret != 0)
            goto out;
    }
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}
/*
 *	Recovery function for __db_ovref().
 */
int __db_ovref_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_ovref_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_ovref_print);
    int ret = rec_read_db_ovref(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, done);

    int cmp = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(env, op, cmp, page_lsn_ref(pagep), &argp->lsn);
    if (cmp == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        OV_REF(pagep) += argp->adjust;
        pagep->lsn = *lsnp;
    } else if (log_compare(lsnp, page_lsn_ref(pagep)) == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        OV_REF(pagep) -= argp->adjust;
        pagep->lsn = argp->lsn;
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    pagep = NULL;
    if (ret != 0)
        goto out;
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for debug.
 */
int __db_debug_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op __attribute__((unused)), void *info __attribute__((unused)))
{
    int ret;

    REC_PRINT(__db_debug_print);
    __db_debug_args *argp = NULL;
    ret = __db_debug_read(env, dbtp->data, &argp);
    if (ret != 0)
        return ret;

    *lsnp = argp->prev_lsn;
    ret = 0;

    free(argp);
    return ret;
}

/*
 *	Recovery function for noop.
 */
int __db_noop_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_noop_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_noop_print);
    int ret = rec_read_db_noop(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, done);

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->prevlsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->prevlsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_lsn(pagep, argp->prevlsn);
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for pg_alloc.
 */
int __db_pg_alloc_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_alloc_args *argp;
    struct rec_state rec;
    int cmp_n, cmp_p, created, level, ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    DBMETA *meta = NULL;
    PAGE *pagep = NULL;
    created = 0;
    REC_PRINT(__db_pg_alloc_print);
    ret = rec_read_db_pg_alloc(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /*
     * Fix up the metadata page.  If we're redoing the operation, we have
     * to get the metadata page and update its LSN and its free pointer.
     * If we're undoing the operation and the page was ever created, we put
     * it on the freelist.
     */
    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &meta)) != 0) {
        /* The metadata page must always exist on redo. */
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, pgno, ret);
            goto out;
        } else
            goto done;
    }
    cmp_n = log_compare(lsnp, dbmeta_lsn_ref(meta));
    cmp_p = log_compare(dbmeta_lsn_ref(meta), &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, dbmeta_lsn_ref(meta), &argp->meta_lsn);
    CHECK_ABORT(env, op, cmp_n, dbmeta_lsn_ref(meta), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(meta), ret);
            goto out;
        }
#if defined(HAVE_DST)
#if DB_DST_BUG(9)
        /*
         * PLANTED BUG RECINITNOSTAMP (DB_DST_INJECT_BUG=9): apply the
         * page-alloc redo (advance the meta free list / last_pgno) but
         * SKIP the `LSN(meta) = *lsnp` stamp, so the meta page LSN
         * never advances past this record.  The idempotency guard
         * (cmp_p == 0) still holds on a LATER recovery pass, so a
         * recovery that is CRASHED partway and re-run RE-APPLIES this
         * same allocation -- the free list is advanced twice, so
         * recovery is not idempotent UNDER INTERRUPTION.  Distinct
         * from bug 6 (a non-idempotent __db_addrem redo, caught by the
         * plain double-recover test): this one is caught only by the
         * crash-DURING-recovery loop (test_sim_crash_in_recovery /
         * test_sim_recovery_redo_crash), where a partial recovery is
         * interrupted then re-run -- the convergence invariant (final
         * state must equal the clean-recovery reference) fires.
         * Compiled out of every normal build.
         */
        ;
#else
        page_set_lsn(meta, *lsnp);
#endif
#else
        dbmeta_set_lsn(meta, *lsnp);
#endif
        meta->free = argp->next;
        if (argp->pgno > meta->last_pgno)
            meta->last_pgno = argp->pgno;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(meta), ret);
            goto out;
        }
        dbmeta_set_lsn(meta, argp->meta_lsn);
        /*
         * If the page has a zero LSN then its newly created and
         * will be truncated rather than go on the free list.
         */
        if (!lsn_is_zero(argp->page_lsn))
            meta->free = argp->pgno;
        meta->last_pgno = argp->last_pgno;
    }

    /*
     * check to see if we are keeping a sorted freelist, if so put
     * this back in the in memory list.  It must be the first element.
     */
    if (op == DB_TXN_ABORT && !lsn_is_zero(argp->page_lsn)) {
        db_pgno_t *list;
        uint32_t nelem;

        ret = __memp_get_freelist(rec.mpf, &nelem, &list);
        if (ret != 0)
            goto out;
        if (list != NULL && (nelem == 0 || *list != argp->pgno)) {
            ret = __memp_extend_freelist(rec.mpf, nelem + 1, &list);
            if (ret != 0)
                goto out;
            if (nelem != 0)
                memmove(list + 1, list, nelem * sizeof(*list));
            *list = argp->pgno;
        }
    }

    /*
     * Fix up the allocated page. If the page does not exist
     * and we can truncate it then don't create it.
     * Otherwise if we're redoing the operation, we have
     * to get the page (creating it if it doesn't exist), and update its
     * LSN.  If we're undoing the operation, we have to reset the page's
     * LSN and put it on the free list.
     */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        /*
         * We have to be able to identify if a page was newly
         * created so we can recover it properly.  We cannot simply
         * look for an empty header, because hash uses a pgin
         * function that will set the header.  Instead, we explicitly
         * try for the page without CREATE and if that fails, then
         * create it.
         */
        if (DB_UNDO(op))
            goto do_truncate;
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            if (DB_UNDO(op) && ret == ENOSPC)
                goto do_truncate;
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
        created = 1;
    }

    /* Fix up the allocated page. */
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->page_lsn);

    /*
     * If an initial allocation is aborted and then reallocated during
     * an archival restore the log record will have an LSN for the page
     * but the page will be empty.
     */
    if (lsn_is_zero(page_get_lsn(pagep)))
        cmp_p = 0;

    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->page_lsn);
    /*
     * Another special case we have to handle is if we ended up with a
     * page of all 0's which can happen if we abort between allocating a
     * page in mpool and initializing it.  In that case, even if we're
     * undoing, we need to re-initialize the page.
     */
    if (DB_REDO(op) && cmp_p == 0) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        switch (argp->ptype) {
        case P_LBTREE:
        case P_LRECNO:
        case P_LDUP:
            level = LEAFLEVEL;
            break;
        default:
            level = 0;
            break;
        }
        page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, PGNO_INVALID, level, argp->ptype);

        pagep->lsn = *lsnp;
    } else if (DB_UNDO(op) && (cmp_n == 0 || created)) {
        /*
         * This is where we handle the case of a 0'd page (pagep->pgno
         * is equal to PGNO_INVALID).
         * Undo the allocation, reinitialize the page and
         * link its next pointer to the free list.
         */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, argp->next, 0, P_INVALID);

        pagep->lsn = argp->page_lsn;
    }

do_truncate:
    /*
     * If the page was newly created, give it back.
     */
    if ((pagep == NULL || lsn_is_zero(page_get_lsn(pagep))) && lsn_is_zero(argp->page_lsn) && DB_UNDO(op)) {
        /* Discard the page. */
        if (pagep != NULL) {
            ret = __memp_fput(rec.mpf, ip, pagep, DB_PRIORITY_VERY_LOW);
            if (ret != 0)
                goto out;
            pagep = NULL;
        }
        /* Give the page back to the OS. */
        if (meta->last_pgno <= argp->pgno &&
            (ret = __memp_ftruncate(rec.mpf, NULL, ip, argp->pgno, MP_TRUNC_RECOVER)) != 0)
            goto out;
    }

    if (pagep != NULL) {
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        pagep = NULL;
        if (ret != 0)
            goto out;
    }

    ret = __memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    meta = NULL;
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (meta != NULL)
        (void)__memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

static int __db_pg_free_recover_int(struct __env *env, DB_THREAD_INFO *ip, __db_pg_freedata_args *argp,
    struct db *file_dbp, struct db_lsn *lsnp, DB_MPOOLFILE *mpf, db_recops op, int data)
{
    struct db_lsn copy_lsn;
    PAGE *pagep, *prevp;
    int cmp_n, cmp_p, is_meta, ret;

    DBMETA *meta = NULL;
    pagep = prevp = NULL;

    /*
     * The log record refers either to the metadata page or to the
     * preceding freelist page. Keep the two pointer types separate.
     */
    is_meta = argp->meta_pgno == PGNO_BASE_MD;

    if (is_meta) {
        REC_FGET(mpf, ip, argp->meta_pgno, &meta, check_meta);
    } else {
        REC_FGET(mpf, ip, argp->meta_pgno, &prevp, check_meta);
    }

    struct db_lsn *meta_lsnp = is_meta ? dbmeta_lsn_ref(meta) : page_lsn_ref(prevp);
    cmp_n = log_compare(lsnp, meta_lsnp);
    cmp_p = log_compare(meta_lsnp, &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, meta_lsnp, &argp->meta_lsn);
    CHECK_ABORT(env, op, cmp_n, meta_lsnp, lsnp);

    /* Modify the pinned page, using the pointer returned by memp_dirty. */
    if (cmp_p == 0 && DB_REDO(op)) {
        if (is_meta)
            ret = __memp_dirty(mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        else
            ret = __memp_dirty(mpf, &prevp, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        if (ret != 0) {
            ret = __db_pgerr(file_dbp, argp->meta_pgno, ret);
            goto out;
        }
        if (is_meta) {
            if (argp->pgno == argp->last_pgno)
                meta->last_pgno = argp->pgno - 1;
            else
                meta->free = argp->pgno;
            dbmeta_set_lsn(meta, *lsnp);
        } else {
            page_set_next_pgno(prevp, argp->pgno);
            page_set_lsn(prevp, *lsnp);
        }
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        if (is_meta)
            ret = __memp_dirty(mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        else
            ret = __memp_dirty(mpf, &prevp, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        if (ret != 0) {
            ret = __db_pgerr(file_dbp, argp->meta_pgno, ret);
            goto out;
        }
        if (is_meta) {
            if (meta->last_pgno < argp->pgno)
                meta->last_pgno = argp->pgno;
            meta->free = argp->next;
            dbmeta_set_lsn(meta, argp->meta_lsn);
        } else {
            page_set_next_pgno(prevp, argp->next);
            page_set_lsn(prevp, argp->meta_lsn);
        }
    }

check_meta:
    if (ret != 0 && is_meta) {
        /* The metadata page must always exist. */
        ret = __db_pgerr(file_dbp, argp->meta_pgno, ret);
        goto out;
    }

    /*
     * Get the freed page.  Don't create the page if we are going to
     * free it.  If we're redoing the operation we get the page and
     * explicitly discard its contents, then update its LSN. If we're
     * undoing the operation, we get the page and restore its header.
     */
    if (DB_REDO(op) || (is_meta && meta->last_pgno < argp->pgno)) {
        if ((ret = __memp_fget(mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
            if (ret != DB_PAGE_NOTFOUND)
                goto out;
            if (is_meta && DB_REDO(op) && meta->last_pgno <= argp->pgno)
                goto trunc;
            goto done;
        }
    } else if ((ret = __memp_fget(mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0)
        goto out;

    memcpy(&copy_lsn, argp->header.data, sizeof(copy_lsn));
    cmp_n = lsn_is_zero(page_get_lsn(pagep)) ? 0 : log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &copy_lsn);

    /*
     * This page got extended by a later allocation,
     * but its allocation was not in the scope of this
     * recovery pass.
     */
    if (lsn_is_zero(page_get_lsn(pagep)))
        cmp_p = 0;

    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &copy_lsn);
    /*
     * We need to check that the page could have the current LSN
     * which was copied before it was truncated in addition to
     * the usual of having the previous LSN.
     */
    if (DB_REDO(op) &&
        (cmp_p == 0 || cmp_n == 0 ||
         (lsn_is_zero(copy_lsn) && log_compare(page_lsn_ref(pagep), &argp->meta_lsn) <= 0))) {
        /* Need to redo the deallocation. */
        /*
         * The page can be truncated if it was truncated at runtime
         * and the current metapage reflects the truncation.
         */
        if (is_meta && meta->last_pgno <= argp->pgno && argp->last_pgno <= argp->pgno) {
            ret = __memp_fput(mpf, ip, pagep, DB_PRIORITY_VERY_LOW);
            if (ret != 0)
                goto out;
            pagep = NULL;
trunc:
            if ((ret = __memp_ftruncate(mpf, NULL, ip, argp->pgno, MP_TRUNC_RECOVER)) != 0)
                goto out;
        } else if (argp->last_pgno == argp->pgno) {
            /* The page was truncated at runtime, zero it out. */
            REC_DIRTY(mpf, ip, file_dbp->priority, &pagep);
            page_init(pagep, 0, PGNO_INVALID, PGNO_INVALID, PGNO_INVALID, 0, P_INVALID);
            lsn_set_zero(&pagep->lsn);
        } else
            if (cmp_p == 0 || lsn_is_zero(page_get_lsn(pagep))) {
            REC_DIRTY(mpf, ip, file_dbp->priority, &pagep);
            page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, argp->next, 0, P_INVALID);
            pagep->lsn = *lsnp;
        }
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to reallocate the page. */
        REC_DIRTY(mpf, ip, file_dbp->priority, &pagep);
        memcpy(pagep, argp->header.data, argp->header.size);
        if (data)
            memcpy((uint8_t *)pagep + page_get_hf_offset(pagep), argp->data.data, argp->data.size);
    }
    if (pagep != NULL && (ret = __memp_fput(mpf, ip, pagep, file_dbp->priority)) != 0)
        goto out;

    pagep = NULL;
    /*
     * If we are keeping an in memory free list remove this
     * element from the list.
     */
    if (op == DB_TXN_ABORT && argp->pgno != argp->last_pgno) {
        db_pgno_t *lp;
        uint32_t nelem, pos;

        ret = __memp_get_freelist(mpf, &nelem, &lp);
        if (ret != 0)
            goto out;
        if (lp != NULL) {
            pos = 0;
            if (!is_meta) {
                __db_freelist_pos(argp->pgno, lp, nelem, &pos);

                /*
                 * If we aborted after logging but before
                 * updating the free list don't do anything.
                 */
                if (argp->pgno != lp[pos]) {
                    DB_ASSERT(env, argp->meta_pgno == lp[pos]);
                    goto done;
                }
                DB_ASSERT(env, argp->meta_pgno == lp[pos - 1]);
            } else if (nelem != 0 && argp->pgno != lp[pos])
                goto done;

            if (pos < nelem)
                memmove(&lp[pos], &lp[pos + 1], ((nelem - pos) - 1) * sizeof(*lp));

            /* Shrink the list */
            ret = __memp_extend_freelist(mpf, nelem - 1, &lp);
            if (ret != 0)
                goto out;
        }
    }
done:
    if (meta != NULL && (ret = __memp_fput(mpf, ip, meta, file_dbp->priority)) != 0)
        goto out;
    meta = NULL;
    if (prevp != NULL && (ret = __memp_fput(mpf, ip, prevp, file_dbp->priority)) != 0)
        goto out;
    prevp = NULL;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(mpf, ip, pagep, file_dbp->priority);
    if (meta != NULL)
        (void)__memp_fput(mpf, ip, meta, file_dbp->priority);

    if (prevp != NULL)
        (void)__memp_fput(mpf, ip, prevp, file_dbp->priority);

    return ret;
}

/*
 *	Recovery function for pg_free.
 */
int __db_pg_free_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_free_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pg_free_print);
    int ret = rec_read_db_pg_free(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    ret = __db_pg_free_recover_int(env, ip, (__db_pg_freedata_args *)argp, file_dbp, lsnp, rec.mpf,
                                        op, 0);
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for pg_freedata.
 */
int __db_pg_freedata_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_freedata_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pg_freedata_print);
    int ret = rec_read_db_pg_freedata(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    ret = __db_pg_free_recover_int(env, ip, argp, file_dbp, lsnp, rec.mpf, op, 1);
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for checksum failure log record.
 */
int __db_cksum_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp __attribute__((unused)), db_recops op __attribute__((unused)), void *info __attribute__((unused)))
{
    __db_cksum_args *argp;
    int ret;

    REC_PRINT(__db_cksum_print);

    ret = __db_cksum_read(env, dbtp->data, &argp);
    if (ret != 0)
        return ret;

    /*
     * We had a checksum failure -- the only option is to run catastrophic
     * recovery.
     */
    if (env_isset_flags(env, ENV_RECOVER_FATAL))
        ret = 0;
    else {
        __db_errx(env, DB_STR("0642", "Checksum failure requires catastrophic recovery"));
        ret = __env_panic(env, DB_RUNRECOVERY);
    }

    free(argp);
    return ret;
}

/*
 *	Recovery function to reinit pages after truncation.
 */
int __db_pg_init_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_init_args *argp;
    struct rec_state rec;
    struct db_lsn copy_lsn;
    PAGE *pagep;
    int cmp_n, cmp_p, ret, type;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pg_init_print);
    ret = rec_read_db_pg_init(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    rec.mpf = file_dbp->mpf;
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (DB_UNDO(op)) {
            if (ret == DB_PAGE_NOTFOUND)
                goto done;
            else {
                ret = __db_pgerr(file_dbp, argp->pgno, ret);
                goto out;
            }
        }

        /*
         * This page was truncated and may simply not have
         * had an item written to it yet.  This should only
         * happen on hash databases, so confirm that.
         */
        DB_ASSERT(env, file_dbp->type == DB_HASH);
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
    }

    memcpy(&copy_lsn, argp->header.data, sizeof(copy_lsn));
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &copy_lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &copy_lsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    if (cmp_p == 0 && DB_REDO(op)) {
        if (page_get_type(pagep) == P_HASH)
            type = P_HASH;
        else
            type = file_dbp->type == DB_RECNO ? P_LRECNO : P_LBTREE;
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, page_get_pgno(pagep), PGNO_INVALID, PGNO_INVALID,
               page_get_type(pagep) == P_HASH ? 0 : 1, type);
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Put the data back on the page. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        memcpy(pagep, argp->header.data, argp->header.size);
        if (argp->data.size > 0)
            memcpy((uint8_t *)pagep + page_get_hf_offset(pagep), argp->data.data, argp->data.size);
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for pg_trunc.
 */
int __db_pg_trunc_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_trunc_args *argp;
    struct rec_state rec;
    DBMETA *meta;
    PAGE *pagep;
    db_pglist_t *pglist, *lp;
    db_pgno_t last_pgno, *list;
    uint32_t felem, nelem, pos;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pg_trunc_print);
    int ret = rec_read_db_pg_trunc(env, &rec,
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

    pglist = (db_pglist_t *)argp->list.data;
    nelem = argp->list.size / sizeof(db_pglist_t);
    if (DB_REDO(op)) {
        /*
         * First call __db_pg_truncate to find the truncation
         * point, truncate the file and return the new last_pgno.
         */
        last_pgno = argp->last_pgno;
        if ((ret = __db_pg_truncate(rec.dbc, NULL, pglist, NULL, &nelem, argp->next_free, &last_pgno,
                                    lsnp, 1)) != 0)
            goto out;

        if (argp->last_free != PGNO_INVALID) {
            /*
             * Update the next pointer of the last page in
             * the freelist.  If the truncation point is
             * beyond next_free then this is still in the freelist
             * otherwise the last_free page is at the end.
             */
            PAGE *last_free_page;
            if ((ret = __memp_fget(rec.mpf, &argp->last_free, ip, NULL, 0, &last_free_page)) == 0) {
                if (log_compare(page_lsn_ref(last_free_page), &argp->last_lsn) == 0) {
                    REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &last_free_page);
                    if (pglist->pgno > last_pgno)
                        page_set_next_pgno(last_free_page, PGNO_INVALID);
                    else
                        page_set_next_pgno(last_free_page, pglist->pgno);
                    page_set_lsn(last_free_page, *lsnp);
                }
                ret = __memp_fput(rec.mpf, ip, last_free_page, file_dbp->priority);
                if (ret != 0)
                    goto out;
            } else if (ret != DB_PAGE_NOTFOUND)
                goto out;
        }
        if ((ret = __memp_fget(rec.mpf, &argp->meta, ip, NULL, 0, &meta)) != 0)
            goto out;
        if (log_compare(dbmeta_lsn_ref(meta), &argp->meta_lsn) == 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(meta), ret);
                goto out;
            }
            if (argp->last_free == PGNO_INVALID) {
                if (nelem == 0)
                    meta->free = PGNO_INVALID;
                else
                    meta->free = pglist->pgno;
            }
            /*
             * If this is part of a multi record truncate
             * this could be just the last page of this record
             * don't move the meta->last_pgno forward.
             */
            if (meta->last_pgno > last_pgno)
                meta->last_pgno = last_pgno;
            dbmeta_set_lsn(meta, *lsnp);
        }
    } else {
        /* Put the free list back in its original order. */
        for (lp = pglist; lp < &pglist[nelem]; lp++) {
            if ((ret = __memp_fget(rec.mpf, &lp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0)
                goto out;
            if (lsn_is_zero(page_get_lsn(pagep)) || log_compare(page_lsn_ref(pagep), lsnp) == 0) {
                REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
                page_init(pagep, file_dbp->pgsize, lp->pgno, PGNO_INVALID, lp->next_pgno, 0,
                       P_INVALID);
                page_set_lsn(pagep, lp->lsn);
            }
            ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
            if (ret != 0)
                goto out;
        }
        /*
         * Link the truncated part back into the free list.
         * Its either after the last_free page or directly
         * linked to the metadata page.
         */
        if (argp->last_free != PGNO_INVALID) {
            PAGE *last_free_page;
            if ((ret = __memp_fget(rec.mpf, &argp->last_free, ip, NULL, DB_MPOOL_EDIT, &last_free_page)) == 0) {
                if (log_compare(page_lsn_ref(last_free_page), lsnp) == 0) {
                    page_set_next_pgno(last_free_page, argp->next_free);
                    page_set_lsn(last_free_page, argp->last_lsn);
                }
                ret = __memp_fput(rec.mpf, ip, last_free_page, file_dbp->priority);
                if (ret != 0)
                    goto out;
            } else if (ret != DB_PAGE_NOTFOUND)
                goto out;
        }
        if ((ret = __memp_fget(rec.mpf, &argp->meta, ip, NULL, DB_MPOOL_EDIT, &meta)) != 0)
            goto out;
        if (log_compare(dbmeta_lsn_ref(meta), lsnp) == 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(meta), ret);
                goto out;
            }
            /*
             * If we had to break up the list last_pgno
             * may only represent the end of the block.
             */
            if (meta->last_pgno < argp->last_pgno)
                meta->last_pgno = argp->last_pgno;
            if (argp->last_free == PGNO_INVALID)
                meta->free = argp->next_free;
            dbmeta_set_lsn(meta, argp->meta_lsn);
        }
    }

    ret = __memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    if (ret != 0)
        goto out;

    if (op == DB_TXN_ABORT) {
        /*
         * Put the pages back on the in memory free list.
         * If this is part of a multi-record truncate then
         * we need to find this batch, it may not be at the end.
         * If we aborted while writing one of the log records
         * then this set may still be in the list.
         */
        ret = __memp_get_freelist(rec.mpf, &felem, &list);
        if (ret != 0)
            goto out;
        if (list != NULL) {
            if (felem != 0 && list[felem - 1] > pglist->pgno) {
                __db_freelist_pos(pglist->pgno, list, felem, &pos);
                DB_ASSERT(env, pos < felem);
                if (pglist->pgno == list[pos])
                    goto done;
                pos++;
            } else if (felem != 0 && list[felem - 1] == pglist->pgno)
                goto done;
            else
                pos = felem;
            ret = __memp_extend_freelist(rec.mpf, felem + nelem, &list);
            if (ret != 0)
                goto out;
            if (pos != felem)
                memmove(&list[nelem + pos], &list[pos], sizeof(*list) * (felem - pos));
            for (lp = pglist; lp < &pglist[nelem]; lp++)
                list[pos++] = lp->pgno;
        }
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    return rec_close(rec.args, rec.dbc, ret);
}
/*
 *	Recovery function for realloc.
 */
int __db_realloc_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_realloc_args *argp;
    struct rec_state rec;
    PAGE *pagep;
    db_pglist_t *pglist, *lp;
    db_pgno_t *list;
    uint32_t felem, pos;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;

    REC_PRINT(__db_realloc_print);
    int ret = rec_read_db_realloc(env, &rec,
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
    rec.mpf = file_dbp->mpf;

    /*
     * First, iterate over all the pages and make sure they are all in
     * their prior or new states (according to the op).
     */
    pglist = (db_pglist_t *)argp->list.data;
    uint32_t nelem = argp->list.size / sizeof(db_pglist_t);
    for (lp = pglist; lp < &pglist[nelem]; lp++) {
        if ((ret = __memp_fget(rec.mpf, &lp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0)
            goto out;
        if (DB_REDO(op) && log_compare(page_lsn_ref(pagep), &lp->lsn) == 0) {
            REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
            page_init(pagep, file_dbp->pgsize, lp->pgno, PGNO_INVALID, PGNO_INVALID, 0, argp->ptype);
            page_set_lsn(pagep, *lsnp);
        } else if (DB_UNDO(op) &&
                   (lsn_is_zero(page_get_lsn(pagep)) || log_compare(page_lsn_ref(pagep), lsnp) == 0)) {
            REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
            page_init(pagep, file_dbp->pgsize, lp->pgno, PGNO_INVALID, lp->next_pgno, 0, P_INVALID);
            page_set_lsn(pagep, lp->lsn);
        }
        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        if (ret != 0)
            goto out;
    }

    /* Now, fix up the free list. */
    if ((ret = __memp_fget(rec.mpf, &argp->prev_pgno, ip, NULL, 0, &pagep)) != 0)
        goto out;

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->page_lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->page_lsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    if (DB_REDO(op) && cmp_p == 0) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if (argp->prev_pgno == PGNO_BASE_MD)
            ((DBMETA *)pagep)->free = argp->next_free;
        else
            page_set_next_pgno(pagep, argp->next_free);
        page_set_lsn(pagep, *lsnp);
    } else if (DB_UNDO(op) && cmp_n == 0) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if (argp->prev_pgno == PGNO_BASE_MD)
            ((DBMETA *)pagep)->free = pglist->pgno;
        else
            page_set_next_pgno(pagep, pglist->pgno);
        page_set_lsn(pagep, argp->page_lsn);
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;

    if (op == DB_TXN_ABORT) {
        /* Put the pages back in the sorted list. */
        ret = __memp_get_freelist(rec.mpf, &felem, &list);
        if (ret != 0)
            goto out;
        if (list != NULL) {
            __db_freelist_pos(pglist->pgno, list, felem, &pos);
            if (pglist->pgno == list[pos])
                goto done;
            ret = __memp_extend_freelist(rec.mpf, felem + nelem, &list);
            if (ret != 0)
                goto out;
            pos++;
            if (pos != felem)
                memmove(&list[pos + nelem], &list[pos], nelem * sizeof(*list));
            for (lp = pglist; lp < &pglist[nelem]; lp++)
                list[pos++] = lp->pgno;
        }
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    return rec_close(rec.args, rec.dbc, ret);
}
/*
 *	Recovery function for pg_sort.
 * This is deprecated and kept for replication upgrades.
 */
int __db_pg_sort_44_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_sort_44_args *argp;
    struct rec_state rec;
    DBMETA *meta;
    PAGE *pagep;
    db_pglist_t *pglist, *lp;
    db_pgno_t pgno, *list;
    uint32_t felem, nelem;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pg_sort_44_print);
    int ret = rec_read_db_pg_sort_44(env, &rec,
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

    pglist = (db_pglist_t *)argp->list.data;
    nelem = argp->list.size / sizeof(db_pglist_t);
    if (DB_REDO(op)) {
        pgno = argp->last_pgno;
        __db_freelist_sort(pglist, nelem);
        if ((ret = __db_pg_truncate(rec.dbc, NULL, pglist, NULL, &nelem, PGNO_INVALID, &pgno, lsnp,
                                    1)) != 0)
            goto out;

        if (argp->last_free != PGNO_INVALID) {
            PAGE *last_free_page;
            if ((ret = __memp_fget(rec.mpf, &argp->last_free, ip, NULL, 0, &last_free_page)) == 0) {
                if (log_compare(page_lsn_ref(last_free_page), &argp->last_lsn) == 0) {
                    REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &last_free_page);
                    page_set_next_pgno(last_free_page, PGNO_INVALID);
                    page_set_lsn(last_free_page, *lsnp);
                }
                ret = __memp_fput(rec.mpf, ip, last_free_page, file_dbp->priority);
                if (ret != 0)
                    goto out;
            } else if (ret != DB_PAGE_NOTFOUND)
                goto out;
        }
        if ((ret = __memp_fget(rec.mpf, &argp->meta, ip, NULL, 0, &meta)) != 0)
            goto out;
        if (log_compare(dbmeta_lsn_ref(meta), &argp->meta_lsn) == 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(meta), ret);
                goto out;
            }
            if (argp->last_free == PGNO_INVALID) {
                if (nelem == 0)
                    meta->free = PGNO_INVALID;
                else
                    meta->free = pglist->pgno;
            }
            meta->last_pgno = pgno;
            dbmeta_set_lsn(meta, *lsnp);
        }
    } else {
        /* Put the free list back in its original order. */
        for (lp = pglist; lp < &pglist[nelem]; lp++) {
            if ((ret = __memp_fget(rec.mpf, &lp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0)
                goto out;
            if (lsn_is_zero(page_get_lsn(pagep)) || log_compare(page_lsn_ref(pagep), lsnp) == 0) {
                REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
                if (lp == &pglist[nelem - 1])
                    pgno = PGNO_INVALID;
                else
                    pgno = lp[1].pgno;

                page_init(pagep, file_dbp->pgsize, lp->pgno, PGNO_INVALID, pgno, 0, P_INVALID);
                page_set_lsn(pagep, lp->lsn);
            }
            ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
            if (ret != 0)
                goto out;
        }
        if (argp->last_free != PGNO_INVALID) {
            PAGE *last_free_page;
            if ((ret = __memp_fget(rec.mpf, &argp->last_free, ip, NULL, DB_MPOOL_EDIT, &last_free_page)) == 0) {
                if (log_compare(page_lsn_ref(last_free_page), lsnp) == 0) {
                    page_set_next_pgno(last_free_page, pglist->pgno);
                    page_set_lsn(last_free_page, argp->last_lsn);
                }
                ret = __memp_fput(rec.mpf, ip, last_free_page, file_dbp->priority);
                if (ret != 0)
                    goto out;
            } else if (ret != DB_PAGE_NOTFOUND)
                goto out;
        }
        if ((ret = __memp_fget(rec.mpf, &argp->meta, ip, NULL, DB_MPOOL_EDIT, &meta)) != 0)
            goto out;
        if (log_compare(dbmeta_lsn_ref(meta), lsnp) == 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(meta), ret);
                goto out;
            }
            meta->last_pgno = argp->last_pgno;
            if (argp->last_free == PGNO_INVALID)
                meta->free = pglist->pgno;
            dbmeta_set_lsn(meta, argp->meta_lsn);
        }
    }
    if (op == DB_TXN_ABORT) {
        ret = __memp_get_freelist(rec.mpf, &felem, &list);
        if (ret != 0)
            goto out;
        if (list != NULL) {
            DB_ASSERT(env, felem == 0 || argp->last_free == list[felem - 1]);
            ret = __memp_extend_freelist(rec.mpf, felem + nelem, &list);
            if (ret != 0)
                goto out;
            for (lp = pglist; lp < &pglist[nelem]; lp++)
                list[felem++] = lp->pgno;
        }
    }

    ret = __memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for pg_alloc.
 */
int __db_pg_alloc_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_alloc_42_args *argp;
    struct rec_state rec;
    int cmp_n, cmp_p, created, level, ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    DBMETA *meta = NULL;
    PAGE *pagep = NULL;
    created = 0;
    REC_PRINT(__db_pg_alloc_42_print);
    ret = rec_read_db_pg_alloc_42(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /*
     * Fix up the metadata page.  If we're redoing the operation, we have
     * to get the metadata page and update its LSN and its free pointer.
     * If we're undoing the operation and the page was ever created, we put
     * it on the freelist.
     */
    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &meta)) != 0) {
        /* The metadata page must always exist on redo. */
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, pgno, ret);
            goto out;
        } else
            goto done;
    }
    cmp_n = log_compare(lsnp, dbmeta_lsn_ref(meta));
    cmp_p = log_compare(dbmeta_lsn_ref(meta), &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, dbmeta_lsn_ref(meta), &argp->meta_lsn);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(meta), ret);
            goto out;
        }
        dbmeta_set_lsn(meta, *lsnp);
        meta->free = argp->next;
        if (argp->pgno > meta->last_pgno)
            meta->last_pgno = argp->pgno;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        goto no_rollback;
    }

    /*
     * Fix up the allocated page. If the page does not exist
     * and we can truncate it then don't create it.
     * Otherwise if we're redoing the operation, we have
     * to get the page (creating it if it doesn't exist), and update its
     * LSN.  If we're undoing the operation, we have to reset the page's
     * LSN and put it on the free list, or truncate it.
     */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        /*
         * We have to be able to identify if a page was newly
         * created so we can recover it properly.  We cannot simply
         * look for an empty header, because hash uses a pgin
         * function that will set the header.  Instead, we explicitly
         * try for the page without CREATE and if that fails, then
         * create it.
         */
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            if (DB_UNDO(op) && ret == ENOSPC)
                goto do_truncate;
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
        created = 1;
    }

    /* Fix up the allocated page. */
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->page_lsn);

    /*
     * If an initial allocation is aborted and then reallocated during
     * an archival restore the log record will have an LSN for the page
     * but the page will be empty.
     */
    if (lsn_is_zero(page_get_lsn(pagep)) || (lsn_is_zero(argp->page_lsn) && lsn_is_init(page_get_lsn(pagep))))
        cmp_p = 0;

    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->page_lsn);
    /*
     * Another special case we have to handle is if we ended up with a
     * page of all 0's which can happen if we abort between allocating a
     * page in mpool and initializing it.  In that case, even if we're
     * undoing, we need to re-initialize the page.
     */
    if (DB_REDO(op) && cmp_p == 0) {
        /* Need to redo update described. */
        switch (argp->ptype) {
        case P_LBTREE:
        case P_LRECNO:
        case P_LDUP:
            level = LEAFLEVEL;
            break;
        default:
            level = 0;
            break;
        }
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, PGNO_INVALID, level, argp->ptype);

        pagep->lsn = *lsnp;
    } else if (DB_UNDO(op) && (cmp_n == 0 || created)) {
        /*
         * This is where we handle the case of a 0'd page (pagep->pgno
         * is equal to PGNO_INVALID).
         * Undo the allocation, reinitialize the page and
         * link its next pointer to the free list.
         */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, argp->next, 0, P_INVALID);

        pagep->lsn = argp->page_lsn;
    }

do_truncate:
    /*
     * We cannot undo things from 4.2 land, because we nolonger
     * have limbo processing.
     */
    if ((pagep == NULL || lsn_is_zero(page_get_lsn(pagep))) && lsn_is_zero(argp->page_lsn) && DB_UNDO(op)) {
no_rollback:
        __db_errx(
            env, DB_STR("0643",
                        "Cannot replicate prepared transactions from master running release 4.2 "));
        ret = __env_panic(env, EINVAL);
    }

    if (pagep != NULL && (ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority)) != 0)
        goto out;
    pagep = NULL;

    ret = __memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    if (ret != 0)
        goto out;
    meta = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (meta != NULL)
        (void)__memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

static int __db_pg_free_recover_42_int(struct __env *env, DB_THREAD_INFO *ip, __db_pg_freedata_42_args *argp,
    struct db *file_dbp, struct db_lsn *lsnp, DB_MPOOLFILE *mpf, db_recops op, int data)
{
    struct db_lsn copy_lsn;
    int cmp_n, cmp_p, is_meta, ret;

    DBMETA *meta = NULL;
    PAGE *pagep = NULL;
    PAGE *prevp = NULL;

    /*
     * The log record refers either to the metadata page or to the
     * preceding freelist page. Keep the two pointer types separate.
     */
    is_meta = argp->meta_pgno == PGNO_BASE_MD;

    if (is_meta) {
        REC_FGET(mpf, ip, argp->meta_pgno, &meta, check_meta);
    } else {
        REC_FGET(mpf, ip, argp->meta_pgno, &prevp, check_meta);
    }

    struct db_lsn *meta_lsnp = is_meta ? dbmeta_lsn_ref(meta) : page_lsn_ref(prevp);
    cmp_n = log_compare(lsnp, meta_lsnp);
    cmp_p = log_compare(meta_lsnp, &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, meta_lsnp, &argp->meta_lsn);

    /* Modify the pinned page, using the pointer returned by memp_dirty. */
    if (cmp_p == 0 && DB_REDO(op)) {
        if (is_meta)
            ret = __memp_dirty(mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        else
            ret = __memp_dirty(mpf, &prevp, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        if (ret != 0) {
            ret = __db_pgerr(file_dbp, argp->meta_pgno, ret);
            goto out;
        }
        if (is_meta) {
            meta->free = argp->pgno;
            /* A replica may not have executed the original allocation. */
            if (meta->last_pgno < meta->free)
                meta->last_pgno = meta->free;
            dbmeta_set_lsn(meta, *lsnp);
        } else {
            page_set_next_pgno(prevp, argp->pgno);
            page_set_lsn(prevp, *lsnp);
        }
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        if (is_meta)
            ret = __memp_dirty(mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        else
            ret = __memp_dirty(mpf, &prevp, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT);
        if (ret != 0) {
            ret = __db_pgerr(file_dbp, argp->meta_pgno, ret);
            goto out;
        }
        if (is_meta) {
            meta->free = argp->next;
            dbmeta_set_lsn(meta, argp->meta_lsn);
            if (meta->last_pgno < argp->pgno)
                meta->last_pgno = argp->pgno;
        } else {
            page_set_next_pgno(prevp, argp->next);
            page_set_lsn(prevp, argp->meta_lsn);
        }
    }

check_meta:
    if (ret != 0 && is_meta) {
        /* The metadata page must always exist. */
        ret = __db_pgerr(file_dbp, argp->meta_pgno, ret);
        goto out;
    }

    /*
     * Get the freed page.  If we support truncate then don't
     * create the page if we are going to free it.  If we're
     * redoing the operation we get the page and explicitly discard
     * its contents, then update its LSN.  If we're undoing the
     * operation, we get the page and restore its header.
     * If we don't support truncate, then we must create the page
     * and roll it back.
     */
    if ((ret = __memp_fget(mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0)
        goto out;

    memcpy(&copy_lsn, argp->header.data, sizeof(copy_lsn));
    cmp_n = lsn_is_zero(page_get_lsn(pagep)) ? 0 : log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &copy_lsn);

    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &copy_lsn);
    if (DB_REDO(op) &&
        (cmp_p == 0 || (lsn_is_zero(copy_lsn) && log_compare(page_lsn_ref(pagep), &argp->meta_lsn) <= 0))) {
        /* Need to redo the deallocation. */
        REC_DIRTY(mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, argp->next, 0, P_INVALID);
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to reallocate the page. */
        REC_DIRTY(mpf, ip, file_dbp->priority, &pagep);
        memcpy(pagep, argp->header.data, argp->header.size);
        if (data)
            memcpy((uint8_t *)pagep + page_get_hf_offset(pagep), argp->data.data, argp->data.size);
    }
    if (pagep != NULL && (ret = __memp_fput(mpf, ip, pagep, file_dbp->priority)) != 0)
        goto out;

    pagep = NULL;
    if (meta != NULL && (ret = __memp_fput(mpf, ip, meta, file_dbp->priority)) != 0)
        goto out;
    meta = NULL;
    if (prevp != NULL && (ret = __memp_fput(mpf, ip, prevp, file_dbp->priority)) != 0)
        goto out;
    prevp = NULL;

    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(mpf, ip, pagep, file_dbp->priority);
    if (meta != NULL)
        (void)__memp_fput(mpf, ip, meta, file_dbp->priority);

    if (prevp != NULL)
        (void)__memp_fput(mpf, ip, prevp, file_dbp->priority);

    return ret;
}

/*
 *	Recovery function for pg_free.
 */
int __db_pg_free_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_free_42_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pg_free_42_print);
    int ret = rec_read_db_pg_free_42(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    ret = __db_pg_free_recover_42_int(env, ip, (__db_pg_freedata_42_args *)argp, file_dbp, lsnp,
                                      rec.mpf, op, 0);

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for pg_freedata.
 */
int __db_pg_freedata_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_pg_freedata_42_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pg_freedata_42_print);
    int ret = rec_read_db_pg_freedata_42(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    ret = __db_pg_free_recover_42_int(env, ip, argp, file_dbp, lsnp, rec.mpf, op, 1);

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for relink.
 */
int __db_relink_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_relink_42_args *argp;
    struct rec_state rec;
    int cmp_n, cmp_p, modified, ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_relink_42_print);
    ret = rec_read_db_relink_42(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /*
     * There are up to three pages we need to check -- the page, and the
     * previous and next pages, if they existed.  For a page add operation,
     * the current page is the result of a split and is being recovered
     * elsewhere, so all we need do is recover the next page.
     */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
        goto next2;
    }
    if (argp->opcode == DB_ADD_PAGE_COMPAT)
        goto next1;

    cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Redo the relink. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->lsn = *lsnp;
    } else if (log_compare(lsnp, page_lsn_ref(pagep)) == 0 && DB_UNDO(op)) {
        /* Undo the relink. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->next_pgno = argp->next;
        pagep->prev_pgno = argp->prev;
        pagep->lsn = argp->lsn;
    }
next1:
    if ((ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority)) != 0)
        goto out;
    pagep = NULL;

next2:
    if ((ret = __memp_fget(rec.mpf, &argp->next, ip, NULL, 0, &pagep)) != 0) {
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, argp->next, ret);
            goto out;
        }
        goto prev;
    }
    modified = 0;
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn_next);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn_next);
    if ((argp->opcode == DB_REM_PAGE_COMPAT && cmp_p == 0 && DB_REDO(op)) ||
        (argp->opcode == DB_ADD_PAGE_COMPAT && cmp_n == 0 && DB_UNDO(op))) {
        /* Redo the remove or undo the add. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->prev_pgno = argp->prev;
        modified = 1;
    } else if ((argp->opcode == DB_REM_PAGE_COMPAT && cmp_n == 0 && DB_UNDO(op)) ||
               (argp->opcode == DB_ADD_PAGE_COMPAT && cmp_p == 0 && DB_REDO(op))) {
        /* Undo the remove or redo the add. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->prev_pgno = argp->pgno;
        modified = 1;
    }
    if (modified) {
        if (DB_UNDO(op))
            pagep->lsn = argp->lsn_next;
        else
            pagep->lsn = *lsnp;
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;
    if (argp->opcode == DB_ADD_PAGE_COMPAT)
        goto done;

prev:
    if ((ret = __memp_fget(rec.mpf, &argp->prev, ip, NULL, 0, &pagep)) != 0) {
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, argp->prev, ret);
            goto out;
        }
        goto done;
    }
    modified = 0;
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn_prev);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn_prev);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Redo the relink. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->next_pgno = argp->next;
        modified = 1;
    } else if (log_compare(lsnp, page_lsn_ref(pagep)) == 0 && DB_UNDO(op)) {
        /* Undo the relink. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->next_pgno = argp->pgno;
        modified = 1;
    }
    if (modified) {
        if (DB_UNDO(op))
            pagep->lsn = argp->lsn_prev;
        else
            pagep->lsn = *lsnp;
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for relink.
 */
int __db_relink_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_relink_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__db_relink_print);
    int ret = rec_read_db_relink(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /*
     * There are up to three pages we need to check -- the page, and the
     * previous and next pages, if they existed.  For a page add operation,
     * the current page is the result of a split and is being recovered
     * elsewhere, so all we need do is recover the next page.
     */
    if (argp->next_pgno == PGNO_INVALID)
        goto prev;
    if ((ret = __memp_fget(rec.mpf, &argp->next_pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->next_pgno, ret);
            goto out;
        } else
            goto prev;
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn_next);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn_next);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Redo the remove or replace. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        if (argp->new_pgno == PGNO_INVALID)
            pagep->prev_pgno = argp->prev_pgno;
        else
            pagep->prev_pgno = argp->new_pgno;

        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Undo the remove or replace. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->prev_pgno = argp->pgno;

        pagep->lsn = argp->lsn_next;
    }

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

prev:
    if (argp->prev_pgno == PGNO_INVALID)
        goto done;
    if ((ret = __memp_fget(rec.mpf, &argp->prev_pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->prev_pgno, ret);
            goto out;
        } else
            goto done;
    }

    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn_prev);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn_prev);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Redo the relink. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        if (argp->new_pgno == PGNO_INVALID)
            pagep->next_pgno = argp->next_pgno;
        else
            pagep->next_pgno = argp->new_pgno;

        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Undo the relink. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->next_pgno = argp->pgno;
        pagep->lsn = argp->lsn_prev;
    }

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for merge.
 */
int __db_merge_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __db_merge_args *argp;
    BTREE *bt;
    BKEYDATA *bk;
    struct rec_state rec;
    struct db_lock handle_lock;
    struct db_lockreq request;
    HASH *ht;
    PAGE *pagep;
    db_indx_t indx, *ninp, *pinp;
    uint32_t size;
    uint8_t *bp;
    int cmp_n, cmp_p, i, ret, t_ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_merge_print);
    ret = rec_read_db_merge(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;
    if (op != DB_TXN_APPLY &&
        (ret = rec_open_cursor(&rec, ip)) != 0)
        goto out;

    /* Allocate our own cursor without DB_RECOVER as we need a locker. */
    if (op == DB_TXN_APPLY &&
        (ret = __db_cursor_int(file_dbp, ip, NULL, DB_QUEUE, PGNO_INVALID, 0, NULL, &rec.dbc)) != 0)
        goto out;
    f_set(&(rec.dbc)->flags, DBC_RECOVER);

    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto next;
    }

    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(file_dbp->env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    CHECK_ABORT(file_dbp->env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    if (cmp_p == 0 && DB_REDO(op)) {
        /*
         * When pg_copy is set, we are copying onto a new page.
         */
        DB_ASSERT(env, !argp->pg_copy || page_get_entries(pagep) == 0);
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if (argp->pg_copy) {
            if (argp->data.size == 0) {
                memcpy(pagep, argp->hdr.data, argp->hdr.size);
                pagep->pgno = argp->pgno;
                goto do_lsn;
            }
            page_init(pagep, file_dbp->pgsize, pagep->pgno, page_get_prev_pgno(argp->hdr.data),
                   page_get_next_pgno(argp->hdr.data), page_get_level(argp->hdr.data), page_get_type(argp->hdr.data));
        }
        if (page_get_type(pagep) == P_OVERFLOW) {
            OV_REF(pagep) = OV_REF(argp->hdr.data);
            OV_LEN(pagep) = OV_LEN(argp->hdr.data);
            bp = (uint8_t *)pagep + p_overhead(file_dbp);
            memcpy(bp, argp->data.data, argp->data.size);
        } else {
            /* Copy the data segment. */
            bp = (uint8_t *)pagep + (db_indx_t)(page_get_hf_offset(pagep) - argp->data.size);
            memcpy(bp, argp->data.data, argp->data.size);

            /* Copy index table offset past the current entries. */
            pinp = p_inp(file_dbp, pagep) + page_get_entries(pagep);
            ninp = p_inp(file_dbp, argp->hdr.data);
            for (i = 0; i < page_get_entries(argp->hdr.data); i++)
                *pinp++ = *ninp++ - (file_dbp->pgsize - page_get_hf_offset(pagep));
            page_sub_hf_offset(pagep, argp->data.size);
            page_add_entries(pagep, i);
        }
do_lsn:
        pagep->lsn = *lsnp;
        if (op == DB_TXN_APPLY) {
            /*
             * If applying to an active system we must bump
             * the revision number so that the db will get
             * reopened.  We also need to move the handle
             * locks.  Note that the dbp will not have a
             * locker in a replication client apply thread.
             */
            if (file_dbp->type == DB_HASH) {
                if (argp->npgno == file_dbp->meta_pgno)
                    file_dbp->mpf->mfp->revision++;
            } else {
                bt = file_dbp->bt_internal;
                if (argp->npgno == bt->bt_meta || argp->npgno == bt->bt_root)
                    file_dbp->mpf->mfp->revision++;
            }
            if (argp->npgno == file_dbp->meta_pgno) {
                f_clear(&file_dbp->flags, DB_AM_RECOVER);
                if ((ret = __fop_lock_handle(file_dbp->env, file_dbp, rec.dbc->locker, DB_LOCK_READ,
                                             NULL, 0)) != 0)
                    goto err;
                handle_lock = file_dbp->handle_lock;

                file_dbp->meta_pgno = argp->pgno;
                if ((ret = __fop_lock_handle(file_dbp->env, file_dbp, rec.dbc->locker, DB_LOCK_READ,
                                             NULL, 0)) != 0)
                    goto err;

                /* Move the other handles to the new lock. */
                ret = __lock_change(file_dbp->env, &handle_lock, &file_dbp->handle_lock);

err:
                memset(&request, 0, sizeof(request));
                request.op = DB_LOCK_PUT_ALL;
                if ((t_ret = __lock_vec(file_dbp->env, rec.dbc->locker, 0, &request, 1, NULL)) != 0 &&
                    ret == 0)
                    ret = t_ret;
                f_set(&file_dbp->flags, DB_AM_RECOVER);
                if (ret != 0)
                    goto out;
            }
        }

    } else if (cmp_n == 0 && !DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if (page_get_type(pagep) == P_OVERFLOW) {
            page_set_hf_offset(pagep, file_dbp->pgsize);
            goto setlsn;
        }

        if (argp->pg_copy) {
            /* The page was empty when we started. */
            page_init(pagep, file_dbp->pgsize, pagep->pgno, PGNO_INVALID, PGNO_INVALID, 0,
                   page_get_type(argp->hdr.data));
            goto setlsn;
        }

        /*
         * Since logging is logical at the page level we cannot just
         * truncate the data space.  Delete the proper number of items
         * from the logical end of the page.
         */
        for (i = 0; i < page_get_entries(argp->hdr.data); i++) {
            indx = page_get_entries(pagep) - 1;
            if (page_get_type(pagep) == P_LBTREE && indx != 0 &&
                p_inp(file_dbp, pagep)[indx] == p_inp(file_dbp, pagep)[indx - P_INDX]) {
                page_postdec_entries(pagep);
                continue;
            }
            switch (page_get_type(pagep)) {
            case P_LBTREE:
            case P_LRECNO:
            case P_LDUP:
                bk = get_bkeydata(file_dbp, pagep, indx);
                size = bitem_size(bk);
                break;

            case P_IBTREE:
                size = binternal_size(get_binternal(file_dbp, pagep, indx)->len);
                break;
            case P_IRECNO:
                size = RINTERNAL_SIZE;
                break;
            case P_HASH:
                size = LEN_HITEM(file_dbp, pagep, file_dbp->pgsize, indx);
                break;
            default:
                ret = __db_pgfmt(env, page_get_pgno(pagep));
                goto out;
            }
            ret = __db_ditem(rec.dbc, pagep, indx, size);
            if (ret != 0)
                goto out;
        }
setlsn:
        pagep->lsn = argp->lsn;
    }

    ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    if (ret != 0)
        goto out;

next:
    if ((ret = __memp_fget(rec.mpf, &argp->npgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto done;
    }

    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->nlsn);
    CHECK_LSN(file_dbp->env, op, cmp_p, page_lsn_ref(pagep), &argp->nlsn);

    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to truncate the page. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        page_set_hf_offset(pagep, file_dbp->pgsize);
        page_set_entries(pagep, 0);
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && !DB_REDO(op)) {
        /* Need to put the data back on the page. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if (page_get_type(pagep) == P_OVERFLOW) {
            OV_REF(pagep) = OV_REF(argp->hdr.data);
            OV_LEN(pagep) = OV_LEN(argp->hdr.data);
            bp = (uint8_t *)pagep + p_overhead(file_dbp);
            memcpy(bp, argp->data.data, argp->data.size);
        } else {
            bp = (uint8_t *)pagep + (db_indx_t)(page_get_hf_offset(pagep) - argp->data.size);
            memcpy(bp, argp->data.data, argp->data.size);

            if (argp->pg_copy)
                memcpy(pagep, argp->hdr.data, argp->hdr.size);
            else {
                /* Copy index table. */
                pinp = p_inp(file_dbp, pagep) + page_get_entries(pagep);
                ninp = p_inp(file_dbp, argp->hdr.data);
                for (i = 0; i < page_get_entries(argp->hdr.data); i++)
                    *pinp++ = *ninp++;
                page_sub_hf_offset(pagep, argp->data.size);
                page_add_entries(pagep, i);
            }
        }
        pagep->lsn = argp->nlsn;
        if (op == DB_TXN_ABORT) {
            /*
             * If we are undoing a meta/root page move we must
             * bump the revision number. Put the handle
             * locks back to their original state if we
             * moved the metadata page.
             */
            i = 0;
            if (file_dbp->type == DB_HASH) {
                ht = file_dbp->h_internal;
                if (argp->pgno == ht->meta_pgno) {
                    ht->meta_pgno = argp->npgno;
                    file_dbp->mpf->mfp->revision++;
                    i = 1;
                }
            } else {
                bt = file_dbp->bt_internal;
                if (argp->pgno == bt->bt_meta) {
                    file_dbp->mpf->mfp->revision++;
                    bt->bt_meta = argp->npgno;
                    i = 1;
                } else if (argp->pgno == bt->bt_root) {
                    file_dbp->mpf->mfp->revision++;
                    bt->bt_root = argp->npgno;
                }
            }
            if (argp->pgno == file_dbp->meta_pgno)
                file_dbp->meta_pgno = argp->npgno;

            /*
             * If we detected a metadata page above, move
             * the handle locks to the new page.
             */
            if (i == 1) {
                handle_lock = file_dbp->handle_lock;
                if ((ret = __fop_lock_handle(file_dbp->env, file_dbp, file_dbp->locker,
                                             DB_LOCK_READ, NULL, 0)) != 0)
                    goto out;

                /* Move the other handles to the new lock. */
                ret = __lock_change(file_dbp->env, &handle_lock, &file_dbp->handle_lock);
                if (ret != 0)
                    goto out;
            }
        }
    }

    ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    if (ret != 0)
        goto out;
done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for page number replacment.
 */
int __db_pgno_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    BINTERNAL *bi;
    __db_pgno_args *argp;
    struct rec_state rec;
    PAGE *pagep, *npagep;
    db_pgno_t pgno, *pgnop;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__db_pgno_print);
    int ret = rec_read_db_pgno(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, done);

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(file_dbp->env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    CHECK_ABORT(file_dbp->env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    if ((cmp_p == 0 && DB_REDO(op)) || (cmp_n == 0 && !DB_REDO(op))) {
        switch (page_get_type(pagep)) {
        case P_IBTREE:
            /*
             * An internal record can have both a overflow
             * and child pointer.  Fetch the page to see
             * which it is.
             */
            bi = get_binternal(file_dbp, pagep, argp->indx);
            if (b_type(bi->type) == B_OVERFLOW) {
                REC_FGET(rec.mpf, ip, argp->npgno, &npagep, out);

                if (page_get_type(npagep) == P_OVERFLOW)
                    pgnop = &((BOVERFLOW *)(bi->data))->pgno;
                else
                    pgnop = &bi->pgno;
                ret = __memp_fput(rec.mpf, ip, npagep, file_dbp->priority);
                if (ret != 0)
                    goto out;
                break;
            }
            pgnop = &bi->pgno;
            break;
        case P_IRECNO:
            pgnop = &get_rinternal(file_dbp, pagep, argp->indx)->pgno;
            break;
        case P_HASH:
            pgnop = &pgno;
            break;
        default:
            pgnop = &get_boverflow(file_dbp, pagep, argp->indx)->pgno;
            break;
        }

        if (DB_REDO(op)) {
            /* Need to redo update described. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            *pgnop = argp->npgno;
            pagep->lsn = *lsnp;
        } else {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            *pgnop = argp->opgno;
            pagep->lsn = argp->lsn;
        }
        if (page_get_type(pagep) == P_HASH)
            memcpy(HOFFDUP_PGNO(p_entry(file_dbp, pagep, argp->indx)), pgnop, sizeof(db_pgno_t));
    }

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 * swap a list of freelist pages.
 */
void __db_pglist_swap(uint32_t size, void *list)
{

    uint32_t nelem = size / sizeof(db_pglist_t);

    db_pglist_t *lp = (db_pglist_t *)list;
    while (nelem-- > 0) {
        P_32_SWAP(&lp->pgno);
        P_32_SWAP(&lp->lsn.file);
        P_32_SWAP(&lp->lsn.offset);
        lp++;
    }
}

/*
 * print a list of freelist pages.
 */
void __db_pglist_print(struct __env *env, struct db_msgbuf *mbp, struct db_dbt *list)
{

    uint32_t nelem = list->size / sizeof(db_pglist_t);
    db_pglist_t *lp = (db_pglist_t *)list->data;
    __db_msgadd(env, mbp, "\t");
    while (nelem-- > 0) {
        __db_msgadd(env, mbp, "%lu [%lu][%lu]", (unsigned long)lp->pgno, (unsigned long)lp->lsn.file,
                    (unsigned long)lp->lsn.offset);
        if (nelem % 4 == 0)
            __db_msgadd(env, mbp, "\n\t");
        else
            __db_msgadd(env, mbp, " ");
        lp++;
    }
}
