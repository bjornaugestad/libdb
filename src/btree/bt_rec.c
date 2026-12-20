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
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

static inline int rec_read_bam_split(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_split_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_split_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_split_48(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_split_48_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_split_48_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_split_42(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_split_42_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_split_42_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_rsplit(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_rsplit_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_rsplit_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_cadjust(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_cadjust_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_cadjust_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_cdel(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_cdel_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_cdel_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_repl(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_repl_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_repl_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_irep(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_irep_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_irep_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_root(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_root_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_root_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_curadj(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_curadj_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_curadj_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_rcuradj(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_rcuradj_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_rcuradj_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_merge_44(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_merge_44_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_merge_44_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_bam_relink_43(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_relink_43_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_relink_43_desc, sizeof(**args));
    *args = s->args;
    return ret;
}


#define IS_BTREE_PAGE(pagep)                                                                       \
    (page_get_type(pagep) == P_IBTREE || page_get_type(pagep) == P_LBTREE || page_get_type(pagep) == P_LDUP)

/*
 *	Recovery function for split.
 */
int __bam_split_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_split_args *argp;
    struct rec_state rec;
    struct db_lsn *plsnp;
    PAGE *_lp, *lp, *np, *pp, *_rp, *rp, *sp;
    uint32_t opflags, size;
    int cmp, l_update, p_update, r_update, ret, rootsplit, t_ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__bam_split_print);

    _lp = lp = np = pp = _rp = rp = NULL;
    sp = NULL;

    ret = rec_read_bam_split(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    opflags = OP_MODE_GET(argp->opflags);
    if ((ret = __db_cursor_int(file_dbp, ip, NULL, (opflags & SPL_RECNO) ? DB_RECNO : DB_BTREE,
                               PGNO_INVALID, DB_RECOVER, NULL, &rec.dbc)) != 0)
        goto out;
    if (opflags & SPL_NRECS)
        f_set(&((BTREE_CURSOR *)rec.dbc->internal)->flags, C_RECNUM);

    /*
     * There are two kinds of splits that we have to recover from.  The
     * first is a root-page split, where the root page is split from a
     * leaf page into an internal page and two new leaf pages are created.
     * The second is where a page is split into two pages, and a new key
     * is inserted into the parent page.
     *
     * DBTs are not aligned in log records, so we need to copy the page
     * so that we can access fields within it throughout this routine.
     * Although we could hardcode the unaligned copies in this routine,
     * we will be calling into regular btree functions with this page,
     * so it's got to be aligned.  Copying it into allocated memory is
     * the only way to guarantee this.
     */
    sp = malloc(argp->pg.size);
    ret = sp == NULL ? ENOMEM : 0;
    if (ret != 0)
        goto out;
    memcpy(sp, argp->pg.data, argp->pg.size);

    db_pgno_t pgno = page_get_pgno(sp);
    db_pgno_t parent_pgno = argp->ppgno;
    rootsplit = parent_pgno == pgno;

    /* Get the pages going down the tree. */
    REC_FGET(rec.mpf, ip, parent_pgno, &pp, left);
left:
    REC_FGET(rec.mpf, ip, argp->left, &lp, right);
right:
    REC_FGET(rec.mpf, ip, argp->right, &rp, redo);

redo:
    if (DB_REDO(op)) {
        l_update = r_update = p_update = 0;
        /*
         * Decide if we need to resplit the page.
         *
         * If this is a root split, then the root has to exist unless
         * we have truncated it due to a future deallocation.
         */
        if (pp != NULL) {
            if (rootsplit)
                plsnp = page_lsn_ref(argp->pg.data);
            else
                plsnp = &argp->plsn;
            cmp = log_compare(page_lsn_ref(pp), plsnp);
            CHECK_LSN(env, op, cmp, page_lsn_ref(pp), plsnp);
            if (cmp == 0)
                p_update = 1;
        }

        if (lp != NULL) {
            cmp = log_compare(page_lsn_ref(lp), &argp->llsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(lp), &argp->llsn);
            if (cmp == 0)
                l_update = 1;
        }

        if (rp != NULL) {
            cmp = log_compare(page_lsn_ref(rp), &argp->rlsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(rp), &argp->rlsn);
            if (cmp == 0)
                r_update = 1;
        }

        if (!p_update && !l_update && !r_update)
            goto check_next;

        /* Allocate and initialize new left/right child pages. */
        if ((_lp = malloc(file_dbp->pgsize)) == NULL ||
            (_rp = malloc(file_dbp->pgsize)) == NULL) {
            ret = ENOMEM;
            goto out;
        }
        ret = 0;
        if (rootsplit) {
            page_init(_lp, file_dbp->pgsize, argp->left, PGNO_INVALID,
                   ISINTERNAL(sp) ? PGNO_INVALID : argp->right, page_get_level(sp), page_get_type(sp));
            page_init(_rp, file_dbp->pgsize, argp->right, ISINTERNAL(sp) ? PGNO_INVALID : argp->left,
                   PGNO_INVALID, page_get_level(sp), page_get_type(sp));
        } else {
            page_init(_lp, file_dbp->pgsize, page_get_pgno(sp), ISINTERNAL(sp) ? PGNO_INVALID : page_get_prev_pgno(sp),
                   ISINTERNAL(sp) ? PGNO_INVALID : argp->right, page_get_level(sp), page_get_type(sp));
            page_init(_rp, file_dbp->pgsize, argp->right, ISINTERNAL(sp) ? PGNO_INVALID : sp->pgno,
                   ISINTERNAL(sp) ? PGNO_INVALID : page_get_next_pgno(sp), page_get_level(sp), page_get_type(sp));
        }

        /* Split the page. */
        if ((ret = __bam_copy(file_dbp, sp, _lp, 0, argp->indx)) != 0 ||
            (ret = __bam_copy(file_dbp, sp, _rp, argp->indx, page_get_entries(sp))) != 0)
            goto out;

        if (l_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
            memcpy(lp, _lp, file_dbp->pgsize);
            lp->lsn = *lsnp;
        }

        if (r_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &rp);
            memcpy(rp, _rp, file_dbp->pgsize);
            rp->lsn = *lsnp;
        }

        /*
         * Drop the latches on the lower level pages before
         * getting an exclusive latch on the higher level page.
         */
        if (lp != NULL && (ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)) && ret == 0)
            goto out;
        lp = NULL;
        if (rp != NULL && (ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority)) && ret == 0)
            goto out;
        rp = NULL;
        /*
         * If the parent page is wrong, update it.
         * For recno the insert into an existing parent
         * was logged separately.
         * If it is a root page update initialize the page and
         * update the record counts if needed.
         * Then insert the record for the right hand child page.
         */
        if (p_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pp);

            if (rootsplit) {
                page_init(pp, file_dbp->pgsize, pgno, PGNO_INVALID, PGNO_INVALID, _lp->level + 1,
                       (opflags & SPL_RECNO) ? P_IRECNO : P_IBTREE);
                if (opflags & SPL_NRECS) {
                    re_nrec_set(pp, __bam_total(file_dbp, _lp) + __bam_total(file_dbp, _rp));
                }
                if ((ret = __db_pitem_nolog(rec.dbc, pp, argp->pindx, argp->pentry.size, &argp->pentry,
                                            NULL)) != 0)
                    goto out;

            } else if (opflags & SPL_NRECS)
                goto recno;
            if ((ret = __db_pitem_nolog(rec.dbc, pp, argp->pindx + 1, argp->rentry.size, &argp->rentry,
                                        NULL)) != 0)
                goto out;
recno:
            pp->lsn = *lsnp;
        }

check_next: /*
         * Finally, redo the next-page link if necessary.  This is of
         * interest only if it wasn't a root split -- inserting a new
         * page in the tree requires that any following page have its
         * previous-page pointer updated to our new page.  The next
         * page must exist because we're redoing the operation.
         */
        if (!rootsplit && argp->npgno != PGNO_INVALID) {
            REC_FGET(rec.mpf, ip, argp->npgno, &np, done);
            cmp = log_compare(page_lsn_ref(np), &argp->nlsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(np), &argp->nlsn);
            if (cmp == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &np);
                page_set_prev_pgno(np, argp->right);
                np->lsn = *lsnp;
            }
        }
    } else {
        /*
         * If it's a root split and the left child ever existed, update
         * its LSN.   Otherwise its the split page. If
         * right child ever existed, root split or not, update its LSN.
         * The undo of the page allocation(s) will restore them to the
         * free list.
         */
        if (rootsplit && lp != NULL && log_compare(lsnp, page_lsn_ref(lp)) == 0) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
            lp->lsn = argp->llsn;
        }
        if (rp != NULL && log_compare(lsnp, page_lsn_ref(rp)) == 0) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &rp);
            rp->lsn = argp->rlsn;
        }
        /*
         * Drop the lower level pages before getting an exclusive
         * latch on  the parent.
         */
        if (rp != NULL && (ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority)))
            goto out;
        rp = NULL;

        /*
         * Check the state of the split page.  If its a rootsplit
         * then that's the rootpage otherwise its the left page.
         */
        if (rootsplit) {
            DB_ASSERT(env, pgno == argp->ppgno);
            if (lp != NULL && (ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)) != 0)
                goto out;
            lp = pp;
            pp = NULL;
        }
        if (lp != NULL) {
            cmp = log_compare(lsnp, page_lsn_ref(lp));
            CHECK_ABORT(env, op, cmp, page_lsn_ref(lp), lsnp);
            if (cmp == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
                memcpy(lp, argp->pg.data, argp->pg.size);
                if ((ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)))
                    goto out;
                lp = NULL;
            }
        }

        /*
         * Next we can update the parent removing the new index.
         * If this has record numbers, then we log this separately.
         */
        if (pp != NULL) {
            DB_ASSERT(env, !rootsplit);
            cmp = log_compare(lsnp, page_lsn_ref(pp));
            CHECK_ABORT(env, op, cmp, page_lsn_ref(pp), lsnp);
            if (cmp == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pp);
                if ((opflags & SPL_NRECS) == 0) {
                    size = binternal_size(get_binternal(file_dbp, pp, argp->pindx + 1)->len);

                    ret = __db_ditem(rec.dbc, pp, argp->pindx + 1, size);
                    if (ret != 0)
                        goto out;
                }
                pp->lsn = argp->plsn;
            }
        }

        /*
         * Finally, undo the next-page link if necessary.  This is of
         * interest only if it wasn't a root split -- inserting a new
         * page in the tree requires that any following page have its
         * previous-page pointer updated to our new page.  Since it's
         * possible that the next-page never existed, we ignore it as
         * if there's nothing to undo.
         */
        if (!rootsplit && argp->npgno != PGNO_INVALID) {
            if ((ret = __memp_fget(rec.mpf, &argp->npgno, ip, NULL, DB_MPOOL_EDIT, &np)) != 0) {
                np = NULL;
                goto done;
            }
            if (log_compare(lsnp, page_lsn_ref(np)) == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &np);
                page_set_prev_pgno(np, argp->left);
                np->lsn = argp->nlsn;
            }
        }
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out: /* Free any pages that are left. */
    if (lp != NULL && (t_ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (np != NULL && (t_ret = __memp_fput(rec.mpf, ip, np, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (rp != NULL && (t_ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (pp != NULL && (t_ret = __memp_fput(rec.mpf, ip, pp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;

    /* Free any allocated space. */
    if (_lp != NULL)
        free(_lp);
    if (_rp != NULL)
        free(_rp);
    if (sp != NULL)
        free(sp);

    return rec_close(rec.args, rec.dbc, ret);
}
/*
 *	Recovery function for split.
 */
int __bam_split_48_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_split_48_args *argp;
    struct rec_state rec;
    struct db_lsn *plsnp;
    PAGE *_lp, *lp, *np, *pp, *_rp, *rp, *sp;
    uint32_t ptype, size;
    int cmp, l_update, p_update, r_update, ret, rootsplit, t_ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__bam_split_print);

    _lp = lp = np = pp = _rp = rp = NULL;
    sp = NULL;

    ret = rec_read_bam_split_48(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    if ((ret =
             __db_cursor_int(file_dbp, ip, NULL, (argp->opflags & SPL_RECNO) ? DB_RECNO : DB_BTREE,
                             PGNO_INVALID, DB_RECOVER, NULL, &rec.dbc)) != 0)
        goto out;
    if (argp->opflags & SPL_NRECS)
        f_set(&((BTREE_CURSOR *)rec.dbc->internal)->flags, C_RECNUM);

    /*
     * There are two kinds of splits that we have to recover from.  The
     * first is a root-page split, where the root page is split from a
     * leaf page into an internal page and two new leaf pages are created.
     * The second is where a page is split into two pages, and a new key
     * is inserted into the parent page.
     *
     * DBTs are not aligned in log records, so we need to copy the page
     * so that we can access fields within it throughout this routine.
     * Although we could hardcode the unaligned copies in this routine,
     * we will be calling into regular btree functions with this page,
     * so it's got to be aligned.  Copying it into allocated memory is
     * the only way to guarantee this.
     */
    sp = malloc(argp->pg.size);
    ret = sp == NULL ? ENOMEM : 0;
    if (ret != 0)
        goto out;
    memcpy(sp, argp->pg.data, argp->pg.size);

    db_pgno_t pgno = page_get_pgno(sp);
    db_pgno_t parent_pgno = argp->ppgno;
    rootsplit = parent_pgno == pgno;

    /* Get the pages going down the tree. */
    REC_FGET(rec.mpf, ip, parent_pgno, &pp, left);
left:
    REC_FGET(rec.mpf, ip, argp->left, &lp, right);
right:
    REC_FGET(rec.mpf, ip, argp->right, &rp, redo);

redo:
    if (DB_REDO(op)) {
        l_update = r_update = p_update = 0;
        /*
         * Decide if we need to resplit the page.
         *
         * If this is a root split, then the root has to exist unless
         * we have truncated it due to a future deallocation.
         */
        if (pp != NULL) {
            if (rootsplit)
                plsnp = page_lsn_ref(argp->pg.data);
            else
                plsnp = &argp->plsn;
            cmp = log_compare(page_lsn_ref(pp), plsnp);
            CHECK_LSN(env, op, cmp, page_lsn_ref(pp), plsnp);
            if (cmp == 0)
                p_update = 1;
        }

        if (lp != NULL) {
            cmp = log_compare(page_lsn_ref(lp), &argp->llsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(lp), &argp->llsn);
            if (cmp == 0)
                l_update = 1;
        }

        if (rp != NULL) {
            cmp = log_compare(page_lsn_ref(rp), &argp->rlsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(rp), &argp->rlsn);
            if (cmp == 0)
                r_update = 1;
        }

        if (!p_update && !l_update && !r_update)
            goto check_next;

        /* Allocate and initialize new left/right child pages. */
        if ((_lp = malloc(file_dbp->pgsize)) == NULL ||
            (_rp = malloc(file_dbp->pgsize)) == NULL) {
            ret = ENOMEM;
            goto out;
        }
        ret = 0;
        if (rootsplit) {
            page_init(_lp, file_dbp->pgsize, argp->left, PGNO_INVALID,
                   ISINTERNAL(sp) ? PGNO_INVALID : argp->right, page_get_level(sp), page_get_type(sp));
            page_init(_rp, file_dbp->pgsize, argp->right, ISINTERNAL(sp) ? PGNO_INVALID : argp->left,
                   PGNO_INVALID, page_get_level(sp), page_get_type(sp));
        } else {
            page_init(_lp, file_dbp->pgsize, page_get_pgno(sp), ISINTERNAL(sp) ? PGNO_INVALID : page_get_prev_pgno(sp),
                   ISINTERNAL(sp) ? PGNO_INVALID : argp->right, page_get_level(sp), page_get_type(sp));
            page_init(_rp, file_dbp->pgsize, argp->right, ISINTERNAL(sp) ? PGNO_INVALID : sp->pgno,
                   ISINTERNAL(sp) ? PGNO_INVALID : page_get_next_pgno(sp), page_get_level(sp), page_get_type(sp));
        }

        /* Split the page. */
        if ((ret = __bam_copy(file_dbp, sp, _lp, 0, argp->indx)) != 0 ||
            (ret = __bam_copy(file_dbp, sp, _rp, argp->indx, page_get_entries(sp))) != 0)
            goto out;

        if (l_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
            memcpy(lp, _lp, file_dbp->pgsize);
            lp->lsn = *lsnp;
        }

        if (r_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &rp);
            memcpy(rp, _rp, file_dbp->pgsize);
            rp->lsn = *lsnp;
        }

        /*
         * Drop the latches on the lower level pages before
         * getting an exclusive latch on the higher level page.
         */
        if (lp != NULL && (ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)) && ret == 0)
            goto out;
        lp = NULL;
        if (rp != NULL && (ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority)) && ret == 0)
            goto out;
        rp = NULL;
        /*
         * If the parent page is wrong, update it.
         * Initialize the page.  If it is a root page update
         * the record counts if needed and put the first record in.
         * Then insert the record for the right hand child page.
         */
        if (p_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pp);
            if (argp->opflags & SPL_RECNO)
                ptype = P_IRECNO;
            else
                ptype = P_IBTREE;

            if (rootsplit) {
                page_init(pp, file_dbp->pgsize, pgno, PGNO_INVALID, PGNO_INVALID, _lp->level + 1,
                       ptype);
                if (argp->opflags & SPL_NRECS) {
                    re_nrec_set(pp, __bam_total(file_dbp, _lp) + __bam_total(file_dbp, _rp));
                }
                if ((ret = __db_pitem_nolog(rec.dbc, pp, argp->pindx, argp->pentry.size, &argp->pentry,
                                            NULL)) != 0)
                    goto out;
            }
            if ((ret = __db_pitem_nolog(rec.dbc, pp, argp->pindx + 1, argp->rentry.size, &argp->rentry,
                                        NULL)) != 0)
                goto out;
            pp->lsn = *lsnp;
        }

check_next: /*
         * Finally, redo the next-page link if necessary.  This is of
         * interest only if it wasn't a root split -- inserting a new
         * page in the tree requires that any following page have its
         * previous-page pointer updated to our new page.  The next
         * page must exist because we're redoing the operation.
         */
        if (!rootsplit && argp->npgno != PGNO_INVALID) {
            REC_FGET(rec.mpf, ip, argp->npgno, &np, done);
            cmp = log_compare(page_lsn_ref(np), &argp->nlsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(np), &argp->nlsn);
            if (cmp == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &np);
                page_set_prev_pgno(np, argp->right);
                np->lsn = *lsnp;
            }
        }
    } else {
        /*
         * If it's a root split and the left child ever existed, update
         * its LSN.   Otherwise its the split page. If
         * right child ever existed, root split or not, update its LSN.
         * The undo of the page allocation(s) will restore them to the
         * free list.
         */
        if (rootsplit && lp != NULL && log_compare(lsnp, page_lsn_ref(lp)) == 0) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
            lp->lsn = argp->llsn;
        }
        if (rp != NULL && log_compare(lsnp, page_lsn_ref(rp)) == 0) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &rp);
            rp->lsn = argp->rlsn;
        }
        /*
         * Drop the lower level pages before getting an exclusive
         * latch on  the parent.
         */
        if (rp != NULL && (ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority)))
            goto out;
        rp = NULL;

        /*
         * Check the state of the split page.  If its a rootsplit
         * then that's the rootpage otherwise its the left page.
         */
        if (rootsplit) {
            DB_ASSERT(env, pgno == argp->ppgno);
            if (lp != NULL && (ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)) != 0)
                goto out;
            lp = pp;
            pp = NULL;
        }
        if (lp != NULL) {
            cmp = log_compare(lsnp, page_lsn_ref(lp));
            CHECK_ABORT(env, op, cmp, page_lsn_ref(lp), lsnp);
            if (cmp == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
                memcpy(lp, argp->pg.data, argp->pg.size);
                if ((ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)))
                    goto out;
                lp = NULL;
            }
        }

        /*
         * Next we can update the parent removing the new index.
         */
        if (pp != NULL) {
            DB_ASSERT(env, !rootsplit);
            cmp = log_compare(lsnp, page_lsn_ref(pp));
            CHECK_ABORT(env, op, cmp, page_lsn_ref(pp), lsnp);
            if (cmp == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pp);
                if (argp->opflags & SPL_RECNO)
                    size = RINTERNAL_SIZE;
                else
                    size = binternal_size(get_binternal(file_dbp, pp, argp->pindx + 1)->len);

                ret = __db_ditem(rec.dbc, pp, argp->pindx + 1, size);
                if (ret != 0)
                    goto out;
                pp->lsn = argp->plsn;
            }
        }

        /*
         * Finally, undo the next-page link if necessary.  This is of
         * interest only if it wasn't a root split -- inserting a new
         * page in the tree requires that any following page have its
         * previous-page pointer updated to our new page.  Since it's
         * possible that the next-page never existed, we ignore it as
         * if there's nothing to undo.
         */
        if (!rootsplit && argp->npgno != PGNO_INVALID) {
            if ((ret = __memp_fget(rec.mpf, &argp->npgno, ip, NULL, DB_MPOOL_EDIT, &np)) != 0) {
                np = NULL;
                goto done;
            }
            if (log_compare(lsnp, page_lsn_ref(np)) == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &np);
                page_set_prev_pgno(np, argp->left);
                np->lsn = argp->nlsn;
            }
        }
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out: /* Free any pages that are left. */
    if (lp != NULL && (t_ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (np != NULL && (t_ret = __memp_fput(rec.mpf, ip, np, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (rp != NULL && (t_ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (pp != NULL && (t_ret = __memp_fput(rec.mpf, ip, pp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;

    /* Free any allocated space. */
    if (_lp != NULL)
        free(_lp);
    if (_rp != NULL)
        free(_rp);
    if (sp != NULL)
        free(sp);

    return rec_close(rec.args, rec.dbc, ret);
}
/*
 *	Recovery function for split.
 */
int __bam_split_42_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_split_42_args *argp;
    struct rec_state rec;
    PAGE *_lp, *lp, *np, *pp, *_rp, *rp, *sp;
    uint32_t ptype;
    int cmp, l_update, p_update, r_update, rc, ret, rootsplit, t_ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__bam_split_print);

    _lp = lp = np = pp = _rp = rp = NULL;
    sp = NULL;

    ret = rec_read_bam_split_42(env, &rec,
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
     * There are two kinds of splits that we have to recover from.  The
     * first is a root-page split, where the root page is split from a
     * leaf page into an internal page and two new leaf pages are created.
     * The second is where a page is split into two pages, and a new key
     * is inserted into the parent page.
     *
     * DBTs are not aligned in log records, so we need to copy the page
     * so that we can access fields within it throughout this routine.
     * Although we could hardcode the unaligned copies in this routine,
     * we will be calling into regular btree functions with this page,
     * so it's got to be aligned.  Copying it into allocated memory is
     * the only way to guarantee this.
     */
    sp = malloc(argp->pg.size);
    ret = sp == NULL ? ENOMEM : 0;
    if (ret != 0)
        goto out;
    memcpy(sp, argp->pg.data, argp->pg.size);

    db_pgno_t pgno = page_get_pgno(sp);
    db_pgno_t root_pgno = argp->root_pgno;
    rootsplit = root_pgno != PGNO_INVALID;
    REC_FGET(rec.mpf, ip, argp->left, &lp, right);
right:
    REC_FGET(rec.mpf, ip, argp->right, &rp, redo);

redo:
    if (DB_REDO(op)) {
        l_update = r_update = p_update = 0;
        /*
         * Decide if we need to resplit the page.
         *
         * If this is a root split, then the root has to exist unless
         * we have truncated it due to a future deallocation.
         */
        if (rootsplit) {
            REC_FGET(rec.mpf, ip, root_pgno, &pp, do_left);
            cmp = log_compare(page_lsn_ref(pp), page_lsn_ref(argp->pg.data));
            CHECK_LSN(env, op, cmp, page_lsn_ref(pp), page_lsn_ref(argp->pg.data));
            p_update = cmp == 0;
        }

do_left:
        if (lp != NULL) {
            cmp = log_compare(page_lsn_ref(lp), &argp->llsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(lp), &argp->llsn);
            if (cmp == 0)
                l_update = 1;
        }

        if (rp != NULL) {
            cmp = log_compare(page_lsn_ref(rp), &argp->rlsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(rp), &argp->rlsn);
            if (cmp == 0)
                r_update = 1;
        }

        if (!p_update && !l_update && !r_update)
            goto check_next;

        /* Allocate and initialize new left/right child pages. */
        if ((_lp = malloc(file_dbp->pgsize)) == NULL ||
            (_rp = malloc(file_dbp->pgsize)) == NULL) {
            ret = ENOMEM;
            goto out;
        }
        ret = 0;
        if (rootsplit) {
            page_init(_lp, file_dbp->pgsize, argp->left, PGNO_INVALID,
                   ISINTERNAL(sp) ? PGNO_INVALID : argp->right, page_get_level(sp), page_get_type(sp));
            page_init(_rp, file_dbp->pgsize, argp->right, ISINTERNAL(sp) ? PGNO_INVALID : argp->left,
                   PGNO_INVALID, page_get_level(sp), page_get_type(sp));
        } else {
            page_init(_lp, file_dbp->pgsize, page_get_pgno(sp), ISINTERNAL(sp) ? PGNO_INVALID : page_get_prev_pgno(sp),
                   ISINTERNAL(sp) ? PGNO_INVALID : argp->right, page_get_level(sp), page_get_type(sp));
            page_init(_rp, file_dbp->pgsize, argp->right, ISINTERNAL(sp) ? PGNO_INVALID : sp->pgno,
                   ISINTERNAL(sp) ? PGNO_INVALID : page_get_next_pgno(sp), page_get_level(sp), page_get_type(sp));
        }

        /* Split the page. */
        if ((ret = __bam_copy(file_dbp, sp, _lp, 0, argp->indx)) != 0 ||
            (ret = __bam_copy(file_dbp, sp, _rp, argp->indx, page_get_entries(sp))) != 0)
            goto out;

        if (l_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
            memcpy(lp, _lp, file_dbp->pgsize);
            lp->lsn = *lsnp;
            ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority);
            if (ret != 0)
                goto out;
            lp = NULL;
        }

        if (r_update) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &rp);
            memcpy(rp, _rp, file_dbp->pgsize);
            rp->lsn = *lsnp;
            ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority);
            if (ret != 0)
                goto out;
            rp = NULL;
        }

        /*
         * If the parent page is wrong, update it.  This is of interest
         * only if it was a root split, since root splits create parent
         * pages.  All other splits modify a parent page, but those are
         * separately logged and recovered.
         */
        if (rootsplit && p_update) {
            if (IS_BTREE_PAGE(sp)) {
                ptype = P_IBTREE;
                rc = argp->opflags & SPL_NRECS ? 1 : 0;
            } else {
                ptype = P_IRECNO;
                rc = 1;
            }

            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pp);
            page_init(pp, file_dbp->pgsize, root_pgno, PGNO_INVALID, PGNO_INVALID, _lp->level + 1,
                   ptype);
            re_nrec_set(pp, rc ? __bam_total(file_dbp, _lp) + __bam_total(file_dbp, _rp) : 0);

            pp->lsn = *lsnp;
            ret = __memp_fput(rec.mpf, ip, pp, file_dbp->priority);
            if (ret != 0)
                goto out;
            pp = NULL;
        }

check_next: /*
         * Finally, redo the next-page link if necessary.  This is of
         * interest only if it wasn't a root split -- inserting a new
         * page in the tree requires that any following page have its
         * previous-page pointer updated to our new page.  The next
         * page must exist because we're redoing the operation.
         */
        if (!rootsplit && argp->npgno != PGNO_INVALID) {
            if ((ret = __memp_fget(rec.mpf, &argp->npgno, ip, NULL, 0, &np)) != 0) {
                if (ret != DB_PAGE_NOTFOUND) {
                    ret = __db_pgerr(file_dbp, argp->npgno, ret);
                    goto out;
                } else
                    goto done;
            }
            cmp = log_compare(page_lsn_ref(np), &argp->nlsn);
            CHECK_LSN(env, op, cmp, page_lsn_ref(np), &argp->nlsn);
            if (cmp == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &np);
                page_set_prev_pgno(np, argp->right);
                np->lsn = *lsnp;
                ret = __memp_fput(rec.mpf, ip, np, file_dbp->priority);
                if (ret != 0)
                    goto out;
                np = NULL;
            }
        }
    } else {
        /*
         * If the split page is wrong, replace its contents with the
         * logged page contents.  If the page doesn't exist, it means
         * that the create of the page never happened, nor did any of
         * the adds onto the page that caused the split, and there's
         * really no undo-ing to be done.
         */
        if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, DB_MPOOL_EDIT, &pp)) != 0) {
            pp = NULL;
            goto lrundo;
        }
        if (log_compare(lsnp, page_lsn_ref(pp)) == 0) {
            REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pp);
            memcpy(pp, argp->pg.data, argp->pg.size);
            ret = __memp_fput(rec.mpf, ip, pp, file_dbp->priority);
            if (ret != 0)
                goto out;
            pp = NULL;
        }

        /*
         * If it's a root split and the left child ever existed, update
         * its LSN.  (If it's not a root split, we've updated the left
         * page already -- it's the same as the split page.) If the
         * right child ever existed, root split or not, update its LSN.
         * The undo of the page allocation(s) will restore them to the
         * free list.
         */
lrundo:
        if ((rootsplit && lp != NULL) || rp != NULL) {
            if (rootsplit && lp != NULL && log_compare(lsnp, page_lsn_ref(lp)) == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &lp);
                lp->lsn = argp->llsn;
                ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority);
                if (ret != 0)
                    goto out;
                lp = NULL;
            }
            if (rp != NULL && log_compare(lsnp, page_lsn_ref(rp)) == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &rp);
                rp->lsn = argp->rlsn;
                ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority);
                if (ret != 0)
                    goto out;
                rp = NULL;
            }
        }

        /*
         * Finally, undo the next-page link if necessary.  This is of
         * interest only if it wasn't a root split -- inserting a new
         * page in the tree requires that any following page have its
         * previous-page pointer updated to our new page.  Since it's
         * possible that the next-page never existed, we ignore it as
         * if there's nothing to undo.
         */
        if (!rootsplit && argp->npgno != PGNO_INVALID) {
            if ((ret = __memp_fget(rec.mpf, &argp->npgno, ip, NULL, DB_MPOOL_EDIT, &np)) != 0) {
                np = NULL;
                goto done;
            }
            if (log_compare(lsnp, page_lsn_ref(np)) == 0) {
                REC_DIRTY(rec.mpf, ip, file_dbp->priority, &np);
                page_set_prev_pgno(np, argp->left);
                np->lsn = argp->nlsn;
                if (__memp_fput(rec.mpf, ip, np, file_dbp->priority))
                    goto out;
                np = NULL;
            }
        }
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out: /* Free any pages that weren't dirtied. */
    if (pp != NULL && (t_ret = __memp_fput(rec.mpf, ip, pp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (lp != NULL && (t_ret = __memp_fput(rec.mpf, ip, lp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (np != NULL && (t_ret = __memp_fput(rec.mpf, ip, np, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (rp != NULL && (t_ret = __memp_fput(rec.mpf, ip, rp, file_dbp->priority)) != 0 && ret == 0)
        ret = t_ret;

    /* Free any allocated space. */
    if (_lp != NULL)
        free(_lp);
    if (_rp != NULL)
        free(_rp);
    if (sp != NULL)
        free(sp);

    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for a reverse split.
 */
int __bam_rsplit_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_rsplit_args *argp;
    struct rec_state rec;
    struct db_lsn copy_lsn;
    db_pgno_t pgno, root_pgno;
    db_recno_t rcnt;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__bam_rsplit_print);
    int ret = rec_read_bam_rsplit(env, &rec,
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

    /* Fix the root page. */
    pgno = root_pgno = argp->root_pgno;
    if ((ret = __memp_fget(rec.mpf, &pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, pgno, ret);
            goto out;
        } else
            goto do_page;
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->rootlsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->rootlsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /*
         * Copy the new data to the root page.  If it is not now a
         * leaf page we need to restore the record number.  We could
         * try to determine if C_RECNUM was set in the btree, but
         * that's not really necessary since the field is not used
         * otherwise.
         */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        rcnt = re_nrec(pagep);
        memcpy(pagep, argp->pgdbt.data, argp->pgdbt.size);
        if (page_get_level(pagep) > LEAFLEVEL)
            re_nrec_set(pagep, rcnt);
        pagep->pgno = root_pgno;
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        page_init(pagep, file_dbp->pgsize, root_pgno, argp->nrec, PGNO_INVALID, pagep->level + 1,
               IS_BTREE_PAGE(pagep) ? P_IBTREE : P_IRECNO);
        if ((ret = __db_pitem(rec.dbc, pagep, 0, argp->rootent.size, &argp->rootent, NULL)) != 0)
            goto out;
        pagep->lsn = argp->rootlsn;
    }
    ret = __memp_fput(rec.mpf, ip, pagep, rec.dbc->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

do_page:
    /*
     * Fix the page copied over the root page.  It's possible that the
     * page never made it to disk, or was truncated so if the page
     * doesn't exist, it's okay and there's nothing further to do.
     */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto done;
    }
    memcpy(&copy_lsn, argp->pgdbt.data, sizeof(copy_lsn));
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &copy_lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &copy_lsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        memcpy(pagep, argp->pgdbt.data, argp->pgdbt.size);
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

static inline int rec_read_bam_adj(struct __env *env, struct rec_state *s,
    void *td, void *data, __bam_adj_args **args)
{
    int ret = rec_read(env, s, td, data,
        __bam_adj_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

/*
 *	Recovery function for adj.
 */
int __bam_adj_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_adj_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__bam_adj_print);
    int ret = rec_read_bam_adj(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED)
        goto done;
    if (ret != 0)
        goto out;
    ret = rec_open_cursor(&rec, ip);
    if (ret != 0)
        goto out;

    /* Get the page; if it never existed and we're undoing, we're done. */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto done;
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        ret = __bam_adjindx(rec.dbc, pagep, argp->indx, argp->indx_copy, argp->is_insert);
        if (ret != 0)
            goto out;

        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        ret = __bam_adjindx(rec.dbc, pagep, argp->indx, argp->indx_copy, !argp->is_insert);
        if (ret != 0)
            goto out;

        page_set_lsn(pagep, argp->lsn);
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
 *	Recovery function for the adjust of a count change in an internal
 *	page.
 */
int __bam_cadjust_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_cadjust_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__bam_cadjust_print);
    int ret = rec_read_bam_cadjust(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /* Get the page; if it never existed and we're undoing, we're done. */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto done;
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        if (IS_BTREE_PAGE(pagep)) {
            get_binternal(file_dbp, pagep, argp->indx)->nrecs += argp->adjust;
            if (argp->opflags & CAD_UPDATEROOT)
                re_nrec_adj(pagep, argp->adjust);
        } else {
            get_rinternal(file_dbp, pagep, argp->indx)->nrecs += argp->adjust;
            if (argp->opflags & CAD_UPDATEROOT)
                re_nrec_adj(pagep, argp->adjust);
        }

        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        if (IS_BTREE_PAGE(pagep)) {
            get_binternal(file_dbp, pagep, argp->indx)->nrecs -= argp->adjust;
            if (argp->opflags & CAD_UPDATEROOT)
                re_nrec_adj(pagep, -(argp->adjust));
        } else {
            get_rinternal(file_dbp, pagep, argp->indx)->nrecs -= argp->adjust;
            if (argp->opflags & CAD_UPDATEROOT)
                re_nrec_adj(pagep, -(argp->adjust));
        }
        page_set_lsn(pagep, argp->lsn);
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
 *	Recovery function for the intent-to-delete of a cursor record.
 */
int __bam_cdel_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_cdel_args *argp;
    struct rec_state rec;
    uint32_t indx;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__bam_cdel_print);
    int ret = rec_read_bam_cdel(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /* Get the page; if it never existed and we're undoing, we're done. */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto done;
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Need to redo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        indx = argp->indx + (page_get_type(pagep) == P_LBTREE ? O_INDX : 0);
        b_dset(&(get_bkeydata(file_dbp, pagep, indx)->type));

        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Need to undo update described. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        indx = argp->indx + (page_get_type(pagep) == P_LBTREE ? O_INDX : 0);
        b_dclr(&(get_bkeydata(file_dbp, pagep, indx)->type));

        if ((ret = __bam_ca_delete(file_dbp, argp->pgno, argp->indx, 0, NULL)) != 0)
            goto out;

        page_set_lsn(pagep, argp->lsn);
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
 *	Recovery function for page item replacement.
 */
int __bam_repl_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_repl_args *argp;
    BKEYDATA *bk;
    struct rec_state rec;
    struct db_dbt dbt;
    uint32_t len;
    uint8_t *dp, *p;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__bam_repl_print);
    int ret = rec_read_bam_repl(env, &rec,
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

    /* Get the page; if it never existed and we're undoing, we're done. */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto done;
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        /*
         * Need to redo update described.
         *
         * Re-build the replacement item.
         */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        bk = get_bkeydata(file_dbp, pagep, argp->indx);
        dp = bk->data;
        len = bk->len;
        memset(&dbt, 0, sizeof(dbt));
        dbt.size = argp->prefix + argp->suffix + argp->repl.size;
        dbt.data = malloc(dbt.size);
        ret = dbt.data == NULL ? ENOMEM : 0;
        if (ret != 0)
            goto out;
        p = dbt.data;
        memcpy(p, dp, argp->prefix);
        p += argp->prefix;
        memcpy(p, argp->repl.data, argp->repl.size);
        p += argp->repl.size;
        memcpy(p, dp + (len - argp->suffix), argp->suffix);

        ret = __bam_ritem(rec.dbc, pagep, argp->indx, &dbt, 0);
        free(dbt.data);
        if (ret != 0)
            goto out;

        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /*
         * Need to undo update described.
         *
         * Re-build the original item.
         */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        bk = get_bkeydata(file_dbp, pagep, argp->indx);
        dp = bk->data;
        len = bk->len;
        memset(&dbt, 0, sizeof(dbt));
        dbt.size = argp->prefix + argp->suffix + argp->orig.size;
        dbt.data = malloc(dbt.size);
        ret = dbt.data == NULL ? ENOMEM : 0;
        if (ret != 0)
            goto out;
        p = dbt.data;
        memcpy(p, dp, argp->prefix);
        p += argp->prefix;
        memcpy(p, argp->orig.data, argp->orig.size);
        p += argp->orig.size;
        memcpy(p, dp + (len - argp->suffix), argp->suffix);

        ret = __bam_ritem(rec.dbc, pagep, argp->indx, &dbt, 0);
        free(dbt.data);
        if (ret != 0)
            goto out;

        /* Reset the deleted flag, if necessary. */
        if (argp->isdeleted)
            b_dset(&(get_bkeydata(file_dbp, pagep, argp->indx)->type));

        page_set_lsn(pagep, argp->lsn);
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
 *	Recovery function for internal page item replacement.
 */
int __bam_irep_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_irep_args *argp;
    BINTERNAL *bn;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__bam_irep_print);
    int ret = rec_read_bam_irep(env, &rec,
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

    /* Get the page; if it never existed and we're undoing, we're done. */
    if ((ret = __memp_fget(rec.mpf, &argp->pgno, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto done;
    }

    int cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    int cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);
    CHECK_ABORT(env, op, cmp_n, page_lsn_ref(pagep), lsnp);
    if (cmp_p == 0 && DB_REDO(op)) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        bn = (BINTERNAL *)argp->hdr.data;
        ret = __bam_ritem_nolog(rec.dbc, pagep, argp->indx, &argp->hdr, &argp->data, bn->type);
        if (ret !=
            0)
            goto out;
        page_set_lsn(pagep, *lsnp);
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        bn = (BINTERNAL *)argp->old.data;
        if ((ret = __bam_ritem_nolog(rec.dbc, pagep, argp->indx, &argp->old, NULL, bn->type)) != 0)
            goto out;
        page_set_lsn(pagep, argp->lsn);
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
 *	Recovery function for setting the root page on the meta-data page.
 */
int __bam_root_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_root_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    BTMETA *meta = NULL;
    REC_PRINT(__bam_root_print);
    int ret = rec_read_bam_root(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    if ((ret = __memp_fget(rec.mpf, &argp->meta_pgno, ip, NULL, 0, &meta)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->meta_pgno, ret);
            goto out;
        } else
            goto done;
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
        meta->root = argp->root_pgno;
        meta->dbmeta.lsn = *lsnp;
        ((BTREE *)file_dbp->bt_internal)->bt_root = meta->root;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
        /* Nothing to undo except lsn. */
        if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, file_dbp->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
            goto out;
        }
        meta->dbmeta.lsn = argp->meta_lsn;
    }
    ret = __memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    if (ret != 0)
        goto out;
    meta = NULL;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

out:
    if (meta != NULL)
        (void)__memp_fput(rec.mpf, ip, meta, file_dbp->priority);
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Transaction abort function to undo cursor adjustments.
 *	This should only be triggered by subtransaction aborts.
 */
int __bam_curadj_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_curadj_args *argp;
    struct rec_state rec;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__bam_curadj_print);
    int ret = rec_read_bam_curadj(env, &rec,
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

    ret = 0;
    if (op != DB_TXN_ABORT)
        goto done;

    switch (argp->mode) {
    case DB_CA_DI:
        if ((ret = __bam_ca_di(rec.dbc, argp->from_pgno, argp->from_indx, -(int)argp->first_indx)) != 0)
            goto out;
        break;
    case DB_CA_DUP:
        if ((ret = __bam_ca_undodup(file_dbp, argp->first_indx, argp->from_pgno, argp->from_indx,
                                    argp->to_indx)) != 0)
            goto out;
        break;

    case DB_CA_RSPLIT:
        if ((ret = __bam_ca_rsplit(rec.dbc, argp->to_pgno, argp->from_pgno)) != 0)
            goto out;
        break;

    case DB_CA_SPLIT:
        if ((ret = __bam_ca_undosplit(file_dbp, argp->from_pgno, argp->to_pgno, argp->left_pgno,
                                      argp->from_indx)) != 0)
            goto out;
        break;
    }

done:
    *lsnp = argp->prev_lsn;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Transaction abort function to undo cursor adjustments in rrecno.
 *	This should only be triggered by subtransaction aborts.
 */
int __bam_rcuradj_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_rcuradj_args *argp;
    struct rec_state rec;
    int ret, t_ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    DBC *rdbc = NULL;
    REC_PRINT(__bam_rcuradj_print);
    ret = rec_read_bam_rcuradj(env, &rec,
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

    ret = t_ret = 0;

    if (op != DB_TXN_ABORT)
        goto done;

    /*
     * We don't know whether we're in an offpage dup set, and
     * thus don't know whether the cursor we have opened is
     * of a reasonable type.  It's certainly unset, so if this is
     * an offpage dup set, we don't have an OPD cursor.  The
     * simplest solution is just to allocate a whole new cursor
     * for our use;  we're only really using it to hold pass some
     * state into __ram_ca, and this way we don't need to make
     * this function know anything about how offpage dups work.
     */
    if ((ret = __db_cursor_int(file_dbp, NULL, NULL, DB_RECNO, argp->root, DB_RECOVER, NULL,
                               &rdbc)) != 0)
        goto out;

    BTREE_CURSOR *cp = (BTREE_CURSOR *)rdbc->internal;
    f_set(&cp->flags, C_RENUMBER);
    cp->recno = argp->recno;

    switch (argp->mode) {
    case CA_DELETE:
        /*
         * The way to undo a delete is with an insert.  Since
         * we're undoing it, the delete flag must be set.
         */
        f_set(&cp->flags, C_DELETED);
        f_set(&cp->flags, C_RENUMBER); /* Just in case. */
        cp->order = argp->order;
        if ((ret = __ram_ca(rdbc, CA_ICURRENT, NULL)) != 0)
            goto out;
        break;
    case CA_IAFTER:
    case CA_IBEFORE:
    case CA_ICURRENT:
        /*
         * The way to undo an insert is with a delete.  The delete
         * flag is unset to start with.
         */
        f_clear(&cp->flags, C_DELETED);
        cp->order = INVALID_ORDER;
        if ((ret = __ram_ca(rdbc, CA_DELETE, NULL)) != 0)
            goto out;
        break;
    }

done:
    *lsnp = argp->prev_lsn;
out:
    if (rdbc != NULL && (t_ret = __dbc_close(rdbc)) != 0 && ret == 0)
        ret = t_ret;
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for merge.
 */
int __bam_merge_44_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_merge_44_args *argp;
    BKEYDATA *bk;
    struct rec_state rec;
    PAGE *pagep;
    db_indx_t indx, *ninp, *pinp;
    uint32_t size;
    uint8_t *bp;
    int cmp_n, cmp_p, i, ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__bam_merge_44_print);
    ret = rec_read_bam_merge_44(env, &rec,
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
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto next;
    }

    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn);
    CHECK_LSN(file_dbp->env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn);

    if (cmp_p == 0 && DB_REDO(op)) {
        /*
         * If the header is provided the page is empty, copy the
         * needed data.
         */
        DB_ASSERT(env, argp->hdr.size == 0 || page_get_entries(pagep) == 0);
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        if (argp->hdr.size != 0) {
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
            ninp = argp->ind.data;
            for (i = 0; i < (int)(argp->ind.size / sizeof(*ninp)); i++)
                *pinp++ = *ninp++ - (file_dbp->pgsize - page_get_hf_offset(pagep));
            page_sub_hf_offset(pagep, argp->data.size);
            page_add_entries(pagep, i);
        }
        pagep->lsn = *lsnp;
    } else if (cmp_n == 0 && !DB_REDO(op)) {
        /*
         * Since logging is logical at the page level
         * we cannot just truncate the data space.  Delete
         * the proper number of items from the logical end
         * of the page.
         */
        REC_DIRTY(rec.mpf, ip, rec.dbc->priority, &pagep);
        for (i = 0; i < (int)(argp->ind.size / sizeof(*ninp)); i++) {
            indx = page_get_entries(pagep) - 1;
            if (p_inp(file_dbp, pagep)[indx] == p_inp(file_dbp, pagep)[indx - P_INDX]) {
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

            default:
                ret = __db_pgfmt(env, page_get_pgno(pagep));
                goto out;
            }
            ret = __db_ditem(rec.dbc, pagep, indx, size);
            if (ret != 0)
                goto out;
        }
        if (argp->ind.size == 0)
            page_set_hf_offset(pagep, file_dbp->pgsize);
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

            /* Copy index table. */
            pinp = p_inp(file_dbp, pagep) + page_get_entries(pagep);
            ninp = argp->ind.data;
            for (i = 0; i < (int)(argp->ind.size / sizeof(*ninp)); i++)
                *pinp++ = *ninp++;
            page_sub_hf_offset(pagep, argp->data.size);
            page_set_entries(pagep, i);
        }
        pagep->lsn = argp->nlsn;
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
 *	Recovery function for relink.
 */
int __bam_relink_43_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __bam_relink_43_args *argp;
    struct rec_state rec;
    int cmp_n, cmp_p, modified, ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    PAGE *pagep = NULL;
    REC_PRINT(__bam_relink_43_print);
    ret = rec_read_bam_relink_43(env, &rec,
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
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->pgno, ret);
            goto out;
        } else
            goto next2;
    }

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
    ret = __memp_fput(rec.mpf, ip, pagep, file_dbp->priority);
    if (ret != 0)
        goto out;
    pagep = NULL;

next2:
    if ((ret = __memp_fget(rec.mpf, &argp->next, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->next, ret);
            goto out;
        } else
            goto prev;
    }

    modified = 0;
    cmp_n = log_compare(lsnp, page_lsn_ref(pagep));
    cmp_p = log_compare(page_lsn_ref(pagep), &argp->lsn_next);
    CHECK_LSN(env, op, cmp_p, page_lsn_ref(pagep), &argp->lsn_next);
    if (cmp_p == 0 && DB_REDO(op)) {
        /* Redo the remove or undo the add. */
        REC_DIRTY(rec.mpf, ip, file_dbp->priority, &pagep);
        pagep->prev_pgno = argp->prev;
        modified = 1;
    } else if (cmp_n == 0 && DB_UNDO(op)) {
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

prev:
    if ((ret = __memp_fget(rec.mpf, &argp->prev, ip, NULL, 0, &pagep)) != 0) {
        if (ret != DB_PAGE_NOTFOUND) {
            ret = __db_pgerr(file_dbp, argp->prev, ret);
            goto out;
        } else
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
