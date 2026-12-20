#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */
/*
 * Copyright (c) 1995, 1996
 *	Margo Seltzer.  All rights reserved.
 */
/*
 * Copyright (c) 1995, 1996
 *	The President and Fellows of Harvard University.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Margo Seltzer.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/hash.h"
#include "dbinc/mp.h"

static int __ham_alloc_pages(DBC *, __ham_groupalloc_args *, struct db_lsn *);
static int __ham_alloc_pages_42(DBC *, __ham_groupalloc_42_args *, struct db_lsn *);

static inline int rec_read_ham_insdel(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_insdel_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_insdel_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_insdel_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_insdel_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_insdel_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_newpage(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_newpage_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_newpage_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_replace(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_replace_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_replace_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_replace_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_replace_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_replace_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_splitdata(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_splitdata_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_splitdata_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_copypage(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_copypage_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_copypage_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_metagroup(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_metagroup_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_metagroup_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_contract(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_contract_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_contract_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_groupalloc(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_groupalloc_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_groupalloc_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_changeslot(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_changeslot_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_changeslot_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_curadj(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_curadj_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_curadj_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_chgpg(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_chgpg_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_chgpg_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_metagroup_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_metagroup_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_metagroup_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_ham_groupalloc_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __ham_groupalloc_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __ham_groupalloc_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

int __ham_insdel_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_insdel_args *argp;
    struct rec_state rec;
    db_indx_t dindx;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__ham_insdel_print);
    int ret = rec_read_ham_insdel(env, &rec,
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
        if (DB_UNDO(op)) {
            if (ret == DB_PAGE_NOTFOUND)
                goto done;
            else {
                ret = __db_pgerr(file_dbp, argp->pgno, ret);
                goto out;
            }
        }
        /* If the page is not here then it was later truncated. */
        if (!lsn_is_zero(argp->pagelsn))
            goto done;
        /*
         * This page was created by a group allocation and
         * the file may not have been extend yet.
         * Create the page if necessary.
         */
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);

    /*
     * Two possible things going on:
     * redo a delete/undo a put: delete the item from the page.
     * redo a put/undo a delete: add the item to the page.
     * If we are undoing a delete, then the information logged is the
     * entire entry off the page, not just the data of a dbt.  In
     * this case, we want to copy it back onto the page verbatim.
     * We do this by calling __insertpair with the type H_OFFPAGE instead
     * of H_KEYDATA.
     */
    if ((argp->opcode == DELPAIR && cmp_n == 0 && DB_UNDO(op)) ||
        (argp->opcode == PUTPAIR && cmp_p == 0 && DB_REDO(op))) {
        /*
         * Need to redo a PUT or undo a delete.
         */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        dindx = (db_indx_t)argp->ndx;
        if ((ret = __ham_insertpair(rec.dbc, pagep, &dindx, &argp->key, &argp->data,
                                    OP_MODE_GET(argp->keytype), OP_MODE_GET(argp->datatype))) != 0)
            goto out;
        page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->pagelsn);
    } else if ((argp->opcode == DELPAIR && cmp_p == 0 && DB_REDO(op)) ||
               (argp->opcode == PUTPAIR && cmp_n == 0 && DB_UNDO(op))) {
        /* Need to undo a put or redo a delete. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        __ham_dpair(file_dbp, pagep, argp->ndx);
        page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->pagelsn);
    }

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

    /* Return the previous LSN. */
done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

int __ham_insdel_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_insdel_42_args *argp;
    struct rec_state rec;
    db_indx_t dindx;
    uint32_t dtype, ktype, opcode;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__ham_insdel_print);
    int ret = rec_read_ham_insdel_42(env, &rec,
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
        if (DB_UNDO(op)) {
            if (ret == DB_PAGE_NOTFOUND)
                goto done;
            else {
                ret = __db_pgerr(file_dbp, argp->pgno, ret);
                goto out;
            }
        }
        /* If the page is not here then it was later truncated. */
        if (!lsn_is_zero(argp->pagelsn))
            goto done;
        /*
         * This page was created by a group allocation and
         * the file may not have been extend yet.
         * Create the page if necessary.
         */
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);

    /*
     * Two possible things going on:
     * redo a delete/undo a put: delete the item from the page.
     * redo a put/undo a delete: add the item to the page.
     * If we are undoing a delete, then the information logged is the
     * entire entry off the page, not just the data of a dbt.  In
     * this case, we want to copy it back onto the page verbatim.
     * We do this by calling __insertpair with the type H_OFFPAGE instead
     * of H_KEYDATA.
     */
    opcode = OPCODE_OF(argp->opcode);
    if ((opcode == DELPAIR && cmp_n == 0 && DB_UNDO(op)) ||
        (opcode == PUTPAIR && cmp_p == 0 && DB_REDO(op))) {
        /*
         * Need to redo a PUT or undo a delete.
         */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        ktype = DB_UNDO(op) || PAIR_ISKEYBIG(argp->opcode) ? H_OFFPAGE : H_KEYDATA;
        if (PAIR_ISDATADUP(argp->opcode))
            dtype = H_DUPLICATE;
        else if (DB_UNDO(op) || PAIR_ISDATABIG(argp->opcode))
            dtype = H_OFFPAGE;
        else
            dtype = H_KEYDATA;
        dindx = (db_indx_t)argp->ndx;
        ret = __ham_insertpair(rec.dbc, pagep, &dindx, &argp->key, &argp->data, ktype, dtype);
        if (ret !=
            0)
            goto out;
        page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->pagelsn);
    } else if ((opcode == DELPAIR && cmp_p == 0 && DB_REDO(op)) ||
               (opcode == PUTPAIR && cmp_n == 0 && DB_UNDO(op))) {
        /* Need to undo a put or redo a delete. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        __ham_dpair(file_dbp, pagep, argp->ndx);
        page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->pagelsn);
    }

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

    /* Return the previous LSN. */
done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	This log message is used when we add/remove overflow pages.  This
 *	message takes care of the pointer chains, not the data on the pages.
 */
int __ham_newpage_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_newpage_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__ham_newpage_print);
    int ret = rec_read_ham_newpage(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    REC_FGET(rec.mpf, ip, argp->new_pgno, &pagep, ppage);
    int change = 0;

    /*
     * There are potentially three pages we need to check: the one
     * that we created/deleted, the one before it and the one after
     * it.
     */

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == PUTOVFL) ||
        (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DELOVFL)) {
        /* Redo a create new page or undo a delete new page. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->new_pgno, argp->prev_pgno, argp->next_pgno, 0,
               P_HASH);
        change = 1;
    } else if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == DELOVFL) ||
               (cmp_n == 0 && DB_UNDO(op) && argp->opcode == PUTOVFL)) {
        /*
         * Redo a delete or undo a create new page.  All we
         * really need to do is change the LSN.
         */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        change = 1;
    }

    if (change)
        page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->pagelsn);

    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

    /* Now do the prev page. */
ppage:
    if (argp->prev_pgno != PGNO_INVALID) {
        REC_FGET(rec.mpf, ip, argp->prev_pgno, &pagep, npage);

        cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
        cmp_p = log_compare(page_lsn_ref(pagep), &argp->prevlsn);
        CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->prevlsn);
        CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
        change = 0;

        if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == PUTOVFL) ||
            (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DELOVFL)) {
            /* Redo a create new page or undo a delete new page. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            pagep->next_pgno = argp->new_pgno;
            change = 1;
        } else if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == DELOVFL) ||
                   (cmp_n == 0 && DB_UNDO(op) && argp->opcode == PUTOVFL)) {
            /* Redo a delete or undo a create new page. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            pagep->next_pgno = argp->next_pgno;
            change = 1;
        }

        if (change)
            page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->prevlsn);

        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        if (ret != 0)
            goto out;
        pagep = NULL;
    }

    /* Now time to do the next page */
npage:
    if (argp->next_pgno != PGNO_INVALID) {
        REC_FGET(rec.mpf, ip, argp->next_pgno, &pagep, done);

        cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
        cmp_p = log_compare(page_lsn_ref(pagep), &argp->nextlsn);
        CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->nextlsn);
        CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
        change = 0;

        if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == PUTOVFL) ||
            (cmp_n == 0 && DB_UNDO(op) && argp->opcode == DELOVFL)) {
            /* Redo a create new page or undo a delete new page. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            pagep->prev_pgno = argp->new_pgno;
            change = 1;
        } else if ((cmp_p == 0 && DB_REDO(op) && argp->opcode == DELOVFL) ||
                   (cmp_n == 0 && DB_UNDO(op) && argp->opcode == PUTOVFL)) {
            /* Redo a delete or undo a create new page. */
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
            pagep->prev_pgno = argp->prev_pgno;
            change = 1;
        }

        if (change)
            page_set_lsn(pagep, DB_REDO(op) ? *lsnp : argp->nextlsn);

        ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
        if (ret != 0)
            goto out;
        pagep = NULL;
    }
done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (pagep != NULL)
        (void)__memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	This log message refers to partial puts that are local to a single
 *	page.  You can think of them as special cases of the more general
 *	insdel log message.
 */
int __ham_replace_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_replace_args *argp;
    struct rec_state rec;
    struct db_dbt dbt;
    uint32_t change;
    int cmp_n, cmp_p, is_plus, modified, off, ret;
    uint8_t *hk;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__ham_replace_print);
    ret = rec_read_ham_replace(env, &rec,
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

    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    memset(&dbt, 0, sizeof(dbt));
    modified = 0;

    /*
     * Before we know the direction of the transformation we will
     * determine the size differential; then once we know if we are
     * redoing or undoing, we'll adjust the sign (is_plus) appropriately.
     */
    if (argp->newitem.size > argp->olditem.size) {
        change = argp->newitem.size - argp->olditem.size;
        is_plus = 1;
    } else {
        change = argp->olditem.size - argp->newitem.size;
        is_plus = 0;
    }
    /*
     * When chaining from a "regular" record to an off page record
     * the old record does not contain a header while the new record
     * does and is at an offset of -1 relative to the data part of
     * the record. We add this to the amount of the change (which is
     * an absolute value).  If we are undoing then the offset is not
     * used in the placement of the data.
     */
    off = argp->off;
    if (off < 0 &&
        (OP_MODE_GET(argp->oldtype) == H_DUPLICATE || OP_MODE_GET(argp->oldtype) == H_KEYDATA)) {
        change -= (uint32_t)off;
        if (DB_UNDO(op))
            off = 0;
    }
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Reapply the change as specified. */
        dbt.data = argp->newitem.data;
        dbt.size = argp->newitem.size;
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_lsn(pagep, *lsnp);
        /*
         * The is_plus flag is set properly to reflect
         * newitem.size - olditem.size.
         */
        modified = 1;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Undo the already applied change. */
        dbt.data = argp->olditem.data;
        dbt.size = argp->olditem.size;
        /*
         * Invert is_plus to reflect sign of
         * olditem.size - newitem.size.
         */
        is_plus = !is_plus;
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_lsn(pagep, argp->pagelsn);
        modified = 1;
    }

    if (modified) {
        __ham_onpage_replace(file_dbp, pagep, argp->ndx, off, change, is_plus, &dbt);
        if (argp->oldtype != argp->newtype) {
            hk = p_entry(file_dbp, pagep, argp->ndx);
            if (DB_REDO(op))
                HPAGE_PTYPE(hk) = OP_MODE_GET(argp->newtype);
            else
                HPAGE_PTYPE(hk) = OP_MODE_GET(argp->oldtype);
        }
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
 *	This log message refers to partial puts that are local to a single
 *	page.  You can think of them as special cases of the more general
 *	insdel log message.
 */
int __ham_replace_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_replace_42_args *argp;
    struct rec_state rec;
    struct db_dbt dbt;
    uint32_t change;
    int cmp_n, cmp_p, is_plus, modified, ret;
    uint8_t *hk;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__ham_replace_print);
    ret = rec_read_ham_replace_42(env, &rec,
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

    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    memset(&dbt, 0, sizeof(dbt));
    modified = 0;

    /*
     * Before we know the direction of the transformation we will
     * determine the size differential; then once we know if we are
     * redoing or undoing, we'll adjust the sign (is_plus) appropriately.
     */
    if (argp->newitem.size > argp->olditem.size) {
        change = argp->newitem.size - argp->olditem.size;
        is_plus = 1;
    } else {
        change = argp->olditem.size - argp->newitem.size;
        is_plus = 0;
    }
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Reapply the change as specified. */
        dbt.data = argp->newitem.data;
        dbt.size = argp->newitem.size;
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_lsn(pagep, *lsnp);
        /*
         * The is_plus flag is set properly to reflect
         * newitem.size - olditem.size.
         */
        modified = 1;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Undo the already applied change. */
        dbt.data = argp->olditem.data;
        dbt.size = argp->olditem.size;
        /*
         * Invert is_plus to reflect sign of
         * olditem.size - newitem.size.
         */
        is_plus = !is_plus;
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_lsn(pagep, argp->pagelsn);
        modified = 1;
    }

    if (modified) {
        __ham_onpage_replace(file_dbp, pagep, argp->ndx, argp->off, change, is_plus, &dbt);
        if (argp->makedup) {
            hk = p_entry(file_dbp, pagep, argp->ndx);
            if (DB_REDO(op))
                HPAGE_PTYPE(hk) = H_DUPLICATE;
            else
                HPAGE_PTYPE(hk) = H_KEYDATA;
        }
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

int __ham_splitdata_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_splitdata_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__ham_splitdata_print);
    int ret = rec_read_ham_splitdata(env, &rec,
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
        if (DB_UNDO(op)) {
            if (ret == DB_PAGE_NOTFOUND)
                goto done;
            else {
                ret = __db_pgerr(file_dbp, argp->pgno, ret);
                goto out;
            }
        }
        /* If the page is not here then it was later truncated. */
        if (!lsn_is_zero(argp->pagelsn))
            goto done;
        /*
         * This page was created by a group allocation and
         * the file may not have been extend yet.
         * Create the page if necessary.
         */
        if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        }
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    /*
     * There are three types of log messages here. Two are related
     * to an actual page split operation, one for the old page
     * and one for the new pages created.  The original image in the
     * SPLITOLD record is used for undo.  The image in the SPLITNEW
     * is used for redo.  We should never have a case where there is
     * a redo operation and the SPLITOLD record is on disk, but not
     * the SPLITNEW record.  Therefore, we only have work to do when
     * redo NEW messages and undo OLD messages, but we have to update
     * LSNs in both cases.
     *
     * The third message is generated when a page is sorted (SORTPAGE). In
     * an undo the original image in the SORTPAGE is used. In a redo we
     * recreate the sort operation by calling __ham_sort_page.
     */
    if (cmp_p == 0 && DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        if (argp->opcode == SPLITNEW)
            /* Need to redo the split described. */
            memcpy(pagep, argp->pageimage.data, argp->pageimage.size);
        else if (argp->opcode == SORTPAGE) {
            if ((ret = __ham_sort_page(rec.dbc, NULL, pagep)) != 0)
                goto out;
        }
        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        if (argp->opcode == SPLITOLD || argp->opcode == SORTPAGE) {
            /* Put back the old image. */
            memcpy(pagep, argp->pageimage.data, argp->pageimage.size);
        } else
            page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
        page_set_lsn(pagep, argp->pagelsn);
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
 *	Recovery function for copypage.
 */
int __ham_copypage_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_copypage_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__ham_copypage_print);
    int ret = rec_read_ham_copypage(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /* This is the bucket page. */
    REC_FGET(rec.mpf, ip, argp->pgno, &pagep, donext);

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);

    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        memcpy(pagep, argp->page.data, argp->page.size);
        page_set_pgno(pagep, argp->pgno);
        page_set_prev_pgno(pagep, PGNO_INVALID);
        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, argp->pgno, PGNO_INVALID, argp->next_pgno, 0, P_HASH);
        page_set_lsn(pagep, argp->pagelsn);
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

donext: /* Now fix up the "next" page. */
    REC_FGET(rec.mpf, ip, argp->next_pgno, &pagep, do_nn);

    /* For REDO just update the LSN. For UNDO copy page back. */
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->nextlsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->nextlsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        memcpy(pagep, argp->page.data, argp->page.size);
    }
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

    /* Now fix up the next's next page. */
do_nn:
    if (argp->nnext_pgno == PGNO_INVALID)
        goto done;

    REC_FGET(rec.mpf, ip, argp->nnext_pgno, &pagep, done);

    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->nnextlsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->nnextlsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);

    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_prev_pgno(pagep, argp->pgno);
        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        page_set_prev_pgno(pagep, argp->next_pgno);
        page_set_lsn(pagep, argp->nnextlsn);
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
 *	Recovery function for metagroup.
 */
int __ham_metagroup_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_metagroup_args *argp;
    HASH_CURSOR *hcp;
    struct rec_state rec;
    db_pgno_t pgno;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    DBMETA *mmeta = NULL;
    int did_alloc = 0;
    REC_PRINT(__ham_metagroup_print);
    int ret = rec_read_ham_metagroup(env, &rec,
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

    /*
     * This logs the virtual create of pages pgno to pgno + bucket.
     * The log record contains:
     * bucket: old maximum bucket
     * pgno: page number of the new bucket.
     * We round up on log calculations, so we can figure out if we are
     * about to double the hash table if argp->bucket+1 is a power of 2.
     * If it is, then we are allocating an entire doubling of pages,
     * otherwise, we are simply allocated one new page.
     */
    int groupgrow = (uint32_t)(1 << __db_log2(argp->bucket + 1)) == argp->bucket + 1;
    pgno = argp->pgno;
    if (argp->newalloc)
        pgno += argp->bucket;

    PAGE *pagep = NULL;
    ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &pagep);

    /* If we are undoing, then we don't want to create the page. */
    if (ret != 0 && DB_REDO(op))
        ret = __memp_fget(rec.mpf, &pgno, ip, NULL, DB_MPOOL_CREATE, &pagep);
    else if (ret == DB_PAGE_NOTFOUND)
        goto do_meta;
    if (ret != 0) {
        if (ret != ENOSPC)
            goto out;
        pgno = 0;
        goto do_meta;
    }

    /*
     * When we get here then either we did not grow the file
     * (groupgrow == 0) or we did grow the file and the allocation
     * of those new pages succeeded.
     */
    did_alloc = groupgrow;

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);

    if (cmp_p == 0 && DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* If this record allocated the pages give them back. */
        if (argp->newalloc) {
            if (pagep != NULL && (ret = __memp_fput(rec.mpf, ip, pagep, DB_PRIORITY_VERY_LOW)) != 0)
                goto out;
            pagep = NULL;
            if ((ret = __memp_ftruncate(rec.mpf, NULL, ip, argp->pgno, 0)) != 0)
                goto out;
        } else {
            /*
             * Otherwise just roll the page back to its
             * previous state.
             */
            REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
            pagep->lsn = argp->pagelsn;
        }
    }
    if (pagep != NULL && (ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority)) != 0)
        goto out;

    /*
     * If a earlier aborted allocation used one of our pages it may
     * be in the wrong state, read all the pages in the group and init
     * them to be empty.
     */
    if (DB_REDO(op) && argp->newalloc) {
        for (pgno = argp->pgno; pgno < argp->pgno + argp->bucket; pgno++) {
            if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0)
                goto out;

            if (lsn_is_zero(page_get_lsn(pagep))) {
                REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
                page_init(pagep, file_dbp->pgsize, PGNO_INVALID, PGNO_INVALID, PGNO_INVALID, 0,
                       P_HASH);
            }
            ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
            if (ret != 0)
                goto out;
        }
    }

do_meta:
    /* Now we have to update the meta-data page. */
    hcp = (HASH_CURSOR *)rec.dbc->internal;
    ret = __ham_get_meta(rec.dbc);
    if (ret != 0)
        goto out;
    cmp_n = log_compare(lsnp, &hcp->hdr->dbmeta.lsn);
    cmp_p = log_compare(&hcp->hdr->dbmeta.lsn, &argp->metalsn);
    CHECK_LSN(env, op, cmp_p, &hcp->hdr->dbmeta.lsn, &argp->metalsn);
    CHECK_ABORT(env, op, cmp_n, &hcp->hdr->dbmeta.lsn, lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Redo the actual updating of bucket counts. */
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        ++hcp->hdr->max_bucket;
        if (groupgrow) {
            hcp->hdr->low_mask = hcp->hdr->high_mask;
            hcp->hdr->high_mask = (argp->bucket + 1) | hcp->hdr->low_mask;
        }
        hcp->hdr->dbmeta.lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Undo the actual updating of bucket counts. */
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        hcp->hdr->max_bucket = argp->bucket;
        if (groupgrow) {
            hcp->hdr->high_mask = argp->bucket;
            hcp->hdr->low_mask = hcp->hdr->high_mask >> 1;
        }
        hcp->hdr->dbmeta.lsn = argp->metalsn;
    }

    /*
     * Now we need to fix up the spares array.  Each entry in the
     * spares array indicates the beginning page number for the
     * indicated doubling.
     */
    if (cmp_p == 0 && did_alloc && !DB_UNDO(op)) {
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        hcp->hdr->spares[__db_log2(argp->bucket + 1) + 1] = (argp->pgno - argp->bucket) - 1;
    }
    if (cmp_n == 0 && groupgrow && DB_UNDO(op)) {
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        hcp->hdr->spares[__db_log2(argp->bucket + 1) + 1] = PGNO_INVALID;
    }

    /*
     * Finally, we need to potentially fix up the last_pgno field
     * in the master meta-data page (which may or may not be the
     * same as the hash header page).
     */
    if (argp->mmpgno != argp->mpgno) {
        if ((ret = __memp_fget(rec.mpf, &argp->mmpgno, ip, NULL, DB_MPOOL_EDIT, &mmeta)) != 0) {
            if (DB_UNDO(op) && ret == DB_PAGE_NOTFOUND)
                ret = 0;
            goto out;
        }
        cmp_n = log_compare(lsnp, &mmeta->lsn);
        cmp_p = log_compare(&mmeta->lsn, &argp->mmetalsn);
        if (cmp_p == 0 && DB_REDO(op)) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            mmeta->lsn = *lsnp;
        } else if (cmp_n == 0 && DB_UNDO(op)) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            mmeta->lsn = argp->mmetalsn;
        }
    } else {
        mmeta = (DBMETA *)hcp->hdr;
        if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
            goto out;
        }
    }

    if (cmp_n == 0 && DB_UNDO(op))
        mmeta->last_pgno = argp->last_pgno;
    else if (cmp_p == 0 && DB_REDO(op) && mmeta->last_pgno < pgno)
        mmeta->last_pgno = pgno;

    if (argp->mmpgno != argp->mpgno && (ret = __memp_fput(rec.mpf, ip, mmeta, rec.dbc->priority)) != 0)
        goto out;
    mmeta = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (mmeta != NULL)
        (void)__memp_fput(rec.mpf, ip, mmeta, rec.dbc->priority);
    if (rec.dbc != NULL)
        (void)__ham_release_meta(rec.dbc);

    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for contracting a hash table
 */
int __ham_contract_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_contract_args *argp;
    struct rec_state rec;
    int cmp_n, cmp_p, ret, t_ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__ham_contract_print);
    ret = rec_read_ham_contract(env, &rec,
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

    HASH_CURSOR *hcp = (HASH_CURSOR *)rec.dbc->internal;
    ret = __ham_get_meta(rec.dbc);
    if (ret != 0)
        goto done;
    HMETA *meta = hcp->hdr;
    cmp_n = log_compare(lsnp, &meta->dbmeta.lsn);
    cmp_p = log_compare(&meta->dbmeta.lsn, &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, &meta->dbmeta.lsn, &argp->meta_lsn);
    if (cmp_p == 0 && DB_REDO(op)) {
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        meta = hcp->hdr;
        meta->max_bucket = argp->bucket - 1;
        if (argp->bucket == meta->low_mask + 1) {
            meta->spares[__db_log2(argp->bucket) + 1] = PGNO_INVALID;
            meta->high_mask = meta->low_mask;
            meta->low_mask >>= 1;
        }
        meta->dbmeta.lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        meta = hcp->hdr;
        meta->max_bucket = argp->bucket;
        if (argp->bucket == meta->high_mask + 1) {
            meta->spares[__db_log2(argp->bucket) + 1] = argp->pgno - argp->bucket;
            meta->low_mask = meta->high_mask;
            meta->high_mask = meta->max_bucket | meta->low_mask;
        }
        meta->dbmeta.lsn = argp->meta_lsn;
    }
    *lsnp = argp->prev_lsn;

out:
    if ((t_ret = __ham_release_meta(rec.dbc)) != 0 && ret == 0)
        ret = t_ret;
done:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recover the batch creation of a set of pages for a new database.
 */
int __ham_groupalloc_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_groupalloc_args *argp;
    struct rec_state rec;
    PAGE *pagep;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    DBMETA *mmeta = NULL;
    REC_PRINT(__ham_groupalloc_print);
    int ret = rec_read_ham_groupalloc(env, &rec,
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

    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &mmeta)) != 0) {
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, pgno, ret);
            goto out;
        } else
            goto done;
    }

    int cmp_n = log_compare(lsnp, dbmeta_lsn_ref(mmeta));
    int cmp_p = log_compare(dbmeta_lsn_ref(mmeta), &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, dbmeta_lsn_ref(mmeta), &argp->meta_lsn);
    CHECK_ABORT(env, op, cmp_n, dbmeta_lsn_ref(mmeta), lsnp);

    /*
     * Basically, we used mpool to allocate a chunk of pages.
     * We need to either add those to a free list (in the undo
     * case) or initialize them (in the redo case).
     *
     * If we are redoing and this is a hash subdatabase, it's possible
     * that the pages were never allocated, so we'd better check for
     * that and handle it here.
     */
    pgno = argp->start_pgno + argp->num - 1;
    if (DB_REDO(op)) {
        ret = __ham_alloc_pages(rec.dbc, argp, lsnp);
        if (ret != 0)
            goto out;
        if (cmp_p == 0) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            dbmeta_set_lsn(mmeta, *lsnp);
        }
    } else if (DB_UNDO(op)) {
        /*
         * Fetch the last page and determine if it is in
         * the post allocation state.
         */
        pagep = NULL;
        if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, DB_MPOOL_EDIT, &pagep)) == 0) {
            if (log_compare(&pagep->lsn, lsnp) != 0) {
                ret = __memp_fput(rec.mpf, ip, pagep, DB_PRIORITY_VERY_LOW);
                if (ret != 0)
                    goto out;
                pagep = NULL;
            }
        } else if (ret != DB_PAGE_NOTFOUND)
            goto out;
        /*
         * If the last page was allocated then truncate back
         * to the first page.
         */
        if (pagep != NULL) {
            ret = __memp_fput(rec.mpf, ip, pagep, DB_PRIORITY_VERY_LOW);
            if (ret != 0)
                goto out;
            if ((ret = __memp_ftruncate(rec.mpf, NULL, ip, argp->start_pgno, 0)) != 0)
                goto out;
        }

        /*
         * If we are rolling back the metapage, then make
         * sure it reflects the the correct last_pgno.
         */
        if (cmp_n == 0) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            mmeta->last_pgno = argp->last_pgno;
        }
        pgno = 0;
        if (cmp_n == 0) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            dbmeta_set_lsn(mmeta, argp->meta_lsn);
        }
    }

    /*
     * Set the last page number to the current value.
     */
    if (pgno > mmeta->last_pgno) {
        if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
            goto out;
        }
        mmeta->last_pgno = pgno;
    }

done:
    if (ret == 0)
        *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (mmeta != NULL)
        (void)__memp_fput(rec.mpf, ip, mmeta, file_dbp->priority);

    return rec_close(rec.args, rec.dbc, ret);
}

/*
 * Called during redo of a file create.  We create new pages in the file
 * using the MPOOL_NEW_GROUP flag.  We then log the meta-data page with a
 * __crdel_metasub message.  If we manage to crash without the newly written
 * pages getting to disk (I'm not sure this can happen anywhere except our
 * test suite?!), then we need to go through a recreate the final pages.
 * Hash normally has holes in its files and handles them appropriately.
 */
static int __ham_alloc_pages(DBC *dbc, __ham_groupalloc_args *argp, struct db_lsn *lsnp)
{
    PAGE *pagep;
    int ret;

    struct db *file_dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = file_dbp->mpf;
    DB_THREAD_INFO *ip = dbc->thread_info;

    /* Read the last page of the allocation. */
    db_pgno_t pgno = argp->start_pgno + argp->num - 1;

    /* If the page exists, and it has been initialized, then we're done. */
    if ((ret = __memp_fget(mpf, &pgno, ip, NULL, 0, &pagep)) == 0) {
        if (page_get_entries(pagep) == 0 && lsn_is_zero(pagep->lsn))
            goto reinit_page;
        return (__memp_fput(mpf, ip, pagep, dbc->priority));
    }

    /* Had to create the page. */
    if ((ret = __memp_fget(mpf, &pgno, ip, NULL, DB_MPOOL_CREATE, &pagep)) != 0)
        return (__db_pgerr(dbc->dbp, pgno, ret));

reinit_page:
    /* Initialize the newly allocated page. */
    REC_DIRTY(mpf, ip, dbc->priority, &pagep);
    page_init(pagep, dbc->dbp->pgsize, pgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
    pagep->lsn = *lsnp;

out:
    return (__memp_fput(mpf, ip, pagep, dbc->priority));
}

/*
 *	Recovery function for changeslot.
 * When we compact a hash database we may change one of the spares slots
 * to point at a new block of pages.
 */
int __ham_changeslot_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_changeslot_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;

    REC_PRINT(__ham_changeslot_print);
    int ret = rec_read_ham_changeslot(env, &rec,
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

    HASH_CURSOR *hcp = (HASH_CURSOR *)rec.dbc->internal;
    ret = __ham_get_meta(rec.dbc);
    if (ret != 0)
        goto out;
    HMETA *meta = hcp->hdr;
    int cmp_n = log_compare(lsnp, dbmeta_lsn_ref(&meta->dbmeta));
    int cmp_p = log_compare(dbmeta_lsn_ref(&meta->dbmeta), &argp->meta_lsn);

    uint32_t bucket = argp->slot == 0 ? 0 : 1 << (argp->slot - 1);
    if (cmp_p == 0 && DB_REDO(op)) {
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        meta = hcp->hdr;
        meta->spares[argp->slot] = argp->new - bucket;
        dbmeta_set_lsn(&meta->dbmeta, *lsnp);
    } else if (cmp_n == 0 && !DB_REDO(op)) {
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        meta = hcp->hdr;
        meta->spares[argp->slot] = argp->old - bucket;
        dbmeta_set_lsn(&meta->dbmeta, argp->meta_lsn);
    }
    *lsnp = argp->prev_lsn;
    ret = __ham_release_meta(rec.dbc);

done:
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Undo cursor adjustments if a subtransaction fails.
 */
int __ham_curadj_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_curadj_args *argp;
    db_ham_curadj mode, hamc_mode;
    struct rec_state rec;
    HASH_CURSOR *hcp;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__ham_curadj_print);
    int ret = rec_read_ham_curadj(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;
    ret = rec_open_cursor(&rec, ip);
    if (ret != 0)
        goto out;

    if (op != DB_TXN_ABORT)
        goto done;

    mode = (db_ham_curadj)argp->add;

    /*
     * Reverse the logged operation, so that the consequences are reversed
     * by the __hamc_update code.
     */
    switch (mode) {
    case DB_HAM_CURADJ_DEL:
        hamc_mode = DB_HAM_CURADJ_ADD;
        break;
    case DB_HAM_CURADJ_ADD:
        hamc_mode = DB_HAM_CURADJ_DEL;
        break;
    case DB_HAM_CURADJ_ADDMOD:
        hamc_mode = DB_HAM_CURADJ_DELMOD;
        break;
    case DB_HAM_CURADJ_DELMOD:
        hamc_mode = DB_HAM_CURADJ_ADDMOD;
        break;
    default:
        __db_errx(env, DB_STR("1122", "Invalid flag in __ham_curadj_recover"));
        ret = EINVAL;
        goto out;
    }

    /*
     * Undo the adjustment by reinitializing the the cursor to look like
     * the one that was used to do the adjustment, then we invert the
     * add so that undo the adjustment.
     */
    hcp = (HASH_CURSOR *)rec.dbc->internal;
    hcp->common.pgno = argp->pgno;
    hcp->common.indx = argp->indx;
    hcp->dup_off = argp->dup_off;
    hcp->order = argp->order;
    if (mode == DB_HAM_CURADJ_DEL)
        f_set(&hcp->flags, H_DELETED);
    (void)__hamc_update(rec.dbc, argp->len, hamc_mode, argp->is_dup);

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

static int __ham_chgpg_recover_func(DBC *cp, DBC *my_dbc __attribute__((unused)),
    uint32_t *countp __attribute__((unused)), db_pgno_t pgno __attribute__((unused)),
    uint32_t indx, void *vargs)
{
    BTREE_CURSOR *opdcp;
    int ret;
    struct __cq_part *cqp;

    HASH_CURSOR *lcp = (HASH_CURSOR *)cp->internal;
    __ham_chgpg_args *argp = vargs;

    /* Overloaded field for DB_HAM_DEL*PG */
    uint32_t order = argp->new_indx;

    switch (argp->mode) {
    case DB_HAM_DELFIRSTPG:
        if (lcp->common.pgno != argp->new_pgno || MVCC_SKIP_CURADJ(cp, lcp->common.pgno))
            break;
        if (lcp->common.indx != indx || !f_isset(lcp->flags, H_DELETED) || lcp->order >= order) {
            lcp->common.pgno = argp->old_pgno;
            if (lcp->common.indx == indx)
                lcp->order -= order;
        }
        break;
    case DB_HAM_DELMIDPG:
    case DB_HAM_DELLASTPG:
        if (lcp->common.pgno == argp->new_pgno && lcp->common.indx == indx && f_isset(lcp->flags, H_DELETED) &&
            lcp->order >= order && !MVCC_SKIP_CURADJ(cp, lcp->common.pgno)) {
            lcp->common.pgno = argp->old_pgno;
            lcp->order -= order;
            lcp->common.indx = 0;
        }
        break;
    case DB_HAM_CHGPG:
        /*
         * If we're doing a CHGPG, we're undoing
         * the move of a non-deleted item to a
         * new page.  Any cursors with the deleted
         * flag set do not belong to this item;
         * don't touch them.
         */
        if (f_isset(lcp->flags, H_DELETED))
            break;
        /* FALLTHROUGH */
    case DB_HAM_SPLIT:
        if (lcp->common.pgno == argp->new_pgno && lcp->common.indx == argp->new_indx &&
            !MVCC_SKIP_CURADJ(cp, lcp->common.pgno)) {
            lcp->common.indx = argp->old_indx;
            lcp->common.pgno = argp->old_pgno;
        }
        break;
    case DB_HAM_DUP:
        if (lcp->common.opd == NULL)
            break;
        opdcp = (BTREE_CURSOR *)lcp->common.opd->internal;
        if (opdcp->common.pgno != argp->new_pgno || opdcp->common.indx != argp->new_indx ||
            MVCC_SKIP_CURADJ(lcp->common.opd, opdcp->common.pgno))
            break;

        if (f_isset(opdcp->flags, C_DELETED))
            f_set(&lcp->flags, H_DELETED);
        /*
         * We can't close a cursor while we hold the cursor-queue
         * partition mutex, since __dbc_close reacquires it.  Drop the
         * partition mutex __db_walk_cursors holds -- the one this
         * cursor lives in -- and tell the caller to rescan.  It should
         * be safe to drop it here, since newly opened cursors are put
         * only at the end of the tailq and the cursor we're adjusting
         * can't be closed under us.
         */
        cqp = DB_CURSOR_PART(cp);
        CQ_UNLOCK(cp->dbp->env, cqp);
        ret = __dbc_close(lcp->common.opd);
        CQ_LOCK(cp->dbp->env, cqp);
        if (ret != 0)
            return ret;
        lcp->common.opd = NULL;
        break;
    }
    return 0;
}
/*
 *	Undo cursor adjustments if a subtransaction fails.
 */
int __ham_chgpg_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_chgpg_args *argp;
    struct rec_state rec;
    uint32_t count;

    REC_PRINT(__ham_chgpg_print);
    int ret = rec_read_ham_chgpg(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    if (op != DB_TXN_ABORT)
        goto done;

    ret =
        __db_walk_cursors(file_dbp, rec.dbc, __ham_chgpg_recover_func, &count, 0, argp->old_indx, argp);

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for metagroup.
 */
int __ham_metagroup_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_metagroup_42_args *argp;
    HASH_CURSOR *hcp;
    struct rec_state rec;
    db_pgno_t pgno;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    DBMETA *mmeta = NULL;
    int did_alloc = 0;
    REC_PRINT(__ham_metagroup_42_print);
    int ret = rec_read_ham_metagroup_42(env, &rec,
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

    /*
     * This logs the virtual create of pages pgno to pgno + bucket
     * If HAVE_FTRUNCATE is not supported the mpool page-allocation is not
     * transaction protected, we can never undo it.  Even in an abort,
     * we have to allocate these pages to the hash table if they
     * were actually created.  In particular, during disaster
     * recovery the metapage may be before this point if we
     * are rolling backward.  If the file has not been extended
     * then the metapage could not have been updated.
     * The log record contains:
     * bucket: old maximum bucket
     * pgno: page number of the new bucket.
     * We round up on log calculations, so we can figure out if we are
     * about to double the hash table if argp->bucket+1 is a power of 2.
     * If it is, then we are allocating an entire doubling of pages,
     * otherwise, we are simply allocated one new page.
     */
    int groupgrow = (uint32_t)(1 << __db_log2(argp->bucket + 1)) == argp->bucket + 1;
    pgno = argp->pgno;
    if (argp->newalloc)
        pgno += argp->bucket;

    uint32_t flags = 0;
    PAGE *pagep = NULL;
    flags_set(&flags, DB_MPOOL_CREATE);
    ret = __memp_fget(rec.mpf, &pgno, ip, NULL, flags, &pagep);

    if (ret != 0) {
        if (ret != ENOSPC)
            goto out;
        pgno = 0;
        goto do_meta;
    }

    /*
     * When we get here then either we did not grow the file
     * (groupgrow == 0) or we did grow the file and the allocation
     * of those new pages succeeded.
     */
    did_alloc = groupgrow;

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->pagelsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->pagelsn);

    if (cmp_p == 0 && DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /*
         * Otherwise just roll the page back to its
         * previous state.
         */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        pagep->lsn = argp->pagelsn;
    }
    if (pagep != NULL && (ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority)) != 0)
        goto out;

do_meta:
    /* Now we have to update the meta-data page. */
    hcp = (HASH_CURSOR *)rec.dbc->internal;
    ret = __ham_get_meta(rec.dbc);
    if (ret != 0)
        goto out;
    cmp_n = log_compare(lsnp, &hcp->hdr->dbmeta.lsn);
    cmp_p = log_compare(&hcp->hdr->dbmeta.lsn, &argp->metalsn);
    CHECK_LSN(env, op, cmp_p, &hcp->hdr->dbmeta.lsn, &argp->metalsn);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Redo the actual updating of bucket counts. */
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        ++hcp->hdr->max_bucket;
        if (groupgrow) {
            hcp->hdr->low_mask = hcp->hdr->high_mask;
            hcp->hdr->high_mask = (argp->bucket + 1) | hcp->hdr->low_mask;
        }
        hcp->hdr->dbmeta.lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Undo the actual updating of bucket counts. */
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        hcp->hdr->max_bucket = argp->bucket;
        if (groupgrow) {
            hcp->hdr->high_mask = argp->bucket;
            hcp->hdr->low_mask = hcp->hdr->high_mask >> 1;
        }
        hcp->hdr->dbmeta.lsn = argp->metalsn;
    }

    /*
     * Now we need to fix up the spares array.  Each entry in the
     * spares array indicates the beginning page number for the
     * indicated doubling.  We need to fill this in whenever the
     * spares array is invalid, if we never reclaim pages then
     * we have to allocate the pages to the spares array in both
     * the redo and undo cases.
     */
    if (did_alloc && hcp->hdr->spares[__db_log2(argp->bucket + 1) + 1] == PGNO_INVALID) {
        if ((ret = __memp_dirty(rec.mpf, &hcp->hdr, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&hcp->hdr->dbmeta), ret);
            goto out;
        }
        hcp->hdr->spares[__db_log2(argp->bucket + 1) + 1] = (argp->pgno - argp->bucket) - 1;
    }

    /*
     * Finally, we need to potentially fix up the last_pgno field
     * in the master meta-data page (which may or may not be the
     * same as the hash header page).
     */
    if (argp->mmpgno != argp->mpgno) {
        if ((ret = __memp_fget(rec.mpf, &argp->mmpgno, ip, NULL, DB_MPOOL_EDIT, &mmeta)) != 0) {
            if (DB_UNDO(op) && ret == DB_PAGE_NOTFOUND)
                ret = 0;
            goto out;
        }
        cmp_n = log_compare(lsnp, &mmeta->lsn);
        cmp_p = log_compare(&mmeta->lsn, &argp->mmetalsn);
        if (cmp_p == 0 && DB_REDO(op)) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            mmeta->lsn = *lsnp;
        } else if (cmp_n == 0 && DB_UNDO(op)) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            mmeta->lsn = argp->mmetalsn;
        }
    } else {
        mmeta = (DBMETA *)hcp->hdr;
        if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
            goto out;
        }
    }

    if (mmeta->last_pgno < pgno)
        mmeta->last_pgno = pgno;

    if (argp->mmpgno != argp->mpgno && (ret = __memp_fput(rec.mpf, ip, mmeta, rec.dbc->priority)) != 0)
        goto out;
    mmeta = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (mmeta != NULL)
        (void)__memp_fput(rec.mpf, ip, mmeta, rec.dbc->priority);
    if (rec.dbc != NULL)
        (void)__ham_release_meta(rec.dbc);

    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recover the batch creation of a set of pages for a new database.
 */
int __ham_groupalloc_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __ham_groupalloc_42_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    DBMETA *mmeta = NULL;
    REC_PRINT(__ham_groupalloc_42_print);
    int ret = rec_read_ham_groupalloc_42(env, &rec,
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

    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &mmeta)) != 0) {
        if (DB_REDO(op)) {
            ret = __db_pgerr(file_dbp, pgno, ret);
            goto out;
        } else
            goto done;
    }

    int cmp_p = log_compare(dbmeta_lsn_ref(mmeta), &argp->meta_lsn);
    CHECK_LSN(env, op, cmp_p, dbmeta_lsn_ref(mmeta), &argp->meta_lsn);

    /*
     * Basically, we used mpool to allocate a chunk of pages.
     * We need to either add those to a free list (in the undo
     * case) or initialize them (in the redo case).
     *
     * If we are redoing and this is a hash subdatabase, it's possible
     * that the pages were never allocated, so we'd better check for
     * that and handle it here.
     */
    pgno = argp->start_pgno + argp->num - 1;
    if (DB_REDO(op)) {
        ret = __ham_alloc_pages_42(rec.dbc, argp, lsnp);
        if (ret != 0)
            goto out;
        if (cmp_p == 0) {
            if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
                goto out;
            }
            dbmeta_set_lsn(mmeta, *lsnp);
        }
    } else if (DB_UNDO(op)) {
        /*
         * We cannot roll back 4.2 style allocations.
         */
        __db_errx(
            env, DB_STR("1123",
                        "Cannot replicate prepared transactions from master running release 4.2."));
        ret = __env_panic(env, EINVAL);
        goto out;
    }

    /*
     * In both REDO and UNDO, we have grown the file and need to make
     * sure that last_pgno is correct.  If we HAVE_FTRUNCATE pgno
     * will only be valid on REDO.
     */
    if (pgno > mmeta->last_pgno) {
        if ((ret = __memp_dirty(rec.mpf, &mmeta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(mmeta), ret);
            goto out;
        }
        mmeta->last_pgno = pgno;
    }

done:
    if (ret == 0)
        *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (mmeta != NULL)
        (void)__memp_fput(rec.mpf, ip, mmeta, rec.dbc->priority);

    return rec_close(rec.args, rec.dbc, ret);
}

/*
 * Called during redo of a file create.  We create new pages in the file
 * using the MPOOL_NEW_GROUP flag.  We then log the meta-data page with a
 * __crdel_metasub message.  If we manage to crash without the newly written
 * pages getting to disk (I'm not sure this can happen anywhere except our
 * test suite?!), then we need to go through a recreate the final pages.
 * Hash normally has holes in its files and handles them appropriately.
 */
static int __ham_alloc_pages_42(DBC *dbc, __ham_groupalloc_42_args *argp, struct db_lsn *lsnp)
{
    PAGE *pagep;
    int ret;

    DB_MPOOLFILE *mpf = dbc->dbp->mpf;
    DB_THREAD_INFO *ip = dbc->thread_info;

    /* Read the last page of the allocation. */
    db_pgno_t pgno = argp->start_pgno + argp->num - 1;

    /* If the page exists, and it has been initialized, then we're done. */
    if ((ret = __memp_fget(mpf, &pgno, ip, NULL, 0, &pagep)) == 0) {
        if (page_get_entries(pagep) == 0 && lsn_is_zero(pagep->lsn))
            goto reinit_page;
        ret = __memp_fput(mpf, ip, pagep, dbc->priority);
        if (ret != 0)
            return ret;
        return 0;
    }

    /* Had to create the page. */
    if ((ret = __memp_fget(mpf, &pgno, ip, NULL, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &pagep)) != 0)
        return (__db_pgerr(dbc->dbp, pgno, ret));

reinit_page:
    /* Initialize the newly allocated page. */
    page_init(pagep, dbc->dbp->pgsize, pgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
    pagep->lsn = *lsnp;

    ret = __memp_fput(mpf, ip, pagep, dbc->priority);
    if (ret != 0)
        return ret;

    return 0;
}
