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
 * Copyright (c) 1990, 1993, 1994, 1995, 1996
 *	Keith Bostic.  All rights reserved.
 */
/*
 * Copyright (c) 1990, 1993, 1994, 1995
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Mike Olson.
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
#include "dbinc/db_lock.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

/*
 *	Delete one or more entries from a page.
 */
int __bam_ditem(DBC *dbc, PAGE *h, uint32_t indx)
{
    BINTERNAL *bi;
    BKEYDATA *bk;
    uint32_t nbytes;
    int ret;

    struct db *dbp = dbc->dbp;
    db_indx_t *inp = p_inp(dbp, h);

    /* The page should already have been dirtied by our caller. */
    DB_ASSERT(dbp->env, IS_DIRTY(h));

    switch (page_get_type(h)) {
    case P_IBTREE:
        bi = get_binternal(dbp, h, indx);
        switch (b_type(bi->type)) {
        case B_DUPLICATE:
        case B_KEYDATA:
            nbytes = binternal_size(bi->len);
            break;
        case B_OVERFLOW:
            nbytes = binternal_size(bi->len);
            ret = __db_doff(dbc, ((BOVERFLOW *)bi->data)->pgno);
            if (ret != 0)
                return ret;
            break;
        default:
            return (__db_pgfmt(dbp->env, page_get_pgno(h)));
        }
        break;
    case P_IRECNO:
        nbytes = RINTERNAL_SIZE;
        break;
    case P_LBTREE:
        /*
         * If it's a duplicate key, discard the index and don't touch
         * the actual page item.
         *
         * !!!
         * This works because no data item can have an index matching
         * any other index so even if the data item is in a key "slot",
         * it won't match any other index.
         */
        if ((indx % 2) == 0) {
            /*
             * Check for a duplicate after us on the page.  NOTE:
             * we have to delete the key item before deleting the
             * data item, otherwise the "indx + P_INDX" calculation
             * won't work!
             */
            if (indx + P_INDX < (uint32_t)page_get_entries(h) && inp[indx] == inp[indx + P_INDX])
                return (__bam_adjindx(dbc, h, indx, indx + O_INDX, 0));
            /*
             * Check for a duplicate before us on the page.  It
             * doesn't matter if we delete the key item before or
             * after the data item for the purposes of this one.
             */
            if (indx > 0 && inp[indx] == inp[indx - P_INDX])
                return (__bam_adjindx(dbc, h, indx, indx - P_INDX, 0));
        }
        /* FALLTHROUGH */
    case P_LDUP:
    case P_LRECNO:
        bk = get_bkeydata(dbp, h, indx);
        switch (b_type(bk->type)) {
        case B_DUPLICATE:
            nbytes = BOVERFLOW_SIZE;
            break;
        case B_OVERFLOW:
            nbytes = BOVERFLOW_SIZE;
            ret = __db_doff(dbc, (get_boverflow(dbp, h, indx))->pgno);
            if (ret != 0)
                return ret;
            break;
        case B_KEYDATA:
            nbytes = bkeydata_size(bk->len);
            break;
        default:
            return (__db_pgfmt(dbp->env, page_get_pgno(h)));
        }
        break;
    default:
        return (__db_pgfmt(dbp->env, page_get_pgno(h)));
    }

    /* Delete the item and mark the page dirty. */
    ret = __db_ditem(dbc, h, indx, nbytes);
    if (ret != 0)
        return ret;

    return 0;
}

/*
 *	Adjust an index on the page.
 */
int __bam_adjindx(DBC *dbc, PAGE *h, uint32_t indx, uint32_t indx_copy, int is_insert)
{
    db_indx_t copy, *inp;
    int ret;

    struct db *dbp = dbc->dbp;
    inp = p_inp(dbp, h);

    /* Log the change. */
    if (DBC_LOGGING(dbc)) {
        ret = __bam_adj_log(dbp, dbc->txn, page_lsn_ref(h), 0, page_get_pgno(h), page_lsn_ref(h), indx, indx_copy,
                                 (uint32_t)is_insert);
        if (ret != 0)
            return ret;
    } else
        lsn_set_not_logged(page_lsn_ref(h));

    /* Shuffle the indices and mark the page dirty. */
    if (is_insert) {
        copy = inp[indx_copy];
        if (indx != page_get_entries(h))
            memmove(&inp[indx + O_INDX], &inp[indx], sizeof(db_indx_t) * (page_get_entries(h) - indx));
        inp[indx] = copy;
        page_inc_entries(h);
    } else {
        page_dec_entries(h);
        if (indx != page_get_entries(h))
            memmove(&inp[indx], &inp[indx + O_INDX], sizeof(db_indx_t) * (page_get_entries(h) - indx));
    }

    return 0;
}

/*
 *	Delete a set of locked pages.
 */
int __bam_dpages(DBC *dbc, int use_top, int flags)
{
    struct db_dbt a, b;
    struct db_lock c_lock, p_lock;
    EPG *stack_epg;
    PAGE *child, *parent;
    db_pgno_t pgno, root_pgno;
    int done, t_ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    BTREE_CURSOR *cp = (BTREE_CURSOR *)dbc->internal;
    db_indx_t nitems = 0;
    pgno = PGNO_INVALID;

    /*
     * We have the entire stack of deletable pages locked.
     *
     * Btree calls us with the first page in the stack is to have a
     * single item deleted, and the rest of the pages are to be removed.
     *
     * Recno always has a stack to the root and __bam_merge operations
     * may have unneeded items in the stack.  We find the lowest page
     * in the stack that has more than one record in it and start there.
     */
    int ret = 0;
    if (use_top)
        stack_epg = cp->sp;
    else
        for (stack_epg = cp->csp; stack_epg > cp->sp; --stack_epg)
            if (page_get_entries(stack_epg->page) > 1)
                break;
    EPG *epg = stack_epg;

    /*
     * !!!
     * There is an interesting deadlock situation here.  We have to relink
     * the leaf page chain around the leaf page being deleted.  Consider
     * a cursor walking through the leaf pages, that has the previous page
     * read-locked and is waiting on a lock for the page we're deleting.
     * It will deadlock here.  Before we unlink the subtree, we relink the
     * leaf page chain.
     */
    if (flags_isset(flags, BTD_RELINK) && page_get_level(cp->csp->page) == 1 &&
        (ret = __db_relink(dbc, cp->csp->page, NULL, PGNO_INVALID)) != 0)
        goto discard;

    /*
     * Delete the last item that references the underlying pages that are
     * to be deleted, and adjust cursors that reference that page.  Then,
     * save that page's page number and item count and release it.  If
     * the application isn't retaining locks because it's running without
     * transactions, this lets the rest of the tree get back to business
     * immediately.
     */
    ret = __memp_dirty(mpf, &epg->page, dbc->thread_info, dbc->txn, dbc->priority, 0);
    if (ret != 0)
        goto discard;

    ret = __bam_ditem(dbc, epg->page, epg->indx);
    if (ret != 0)
        goto discard;

    ret = __bam_ca_di(dbc, page_get_pgno(epg->page), epg->indx, -1);
    if (ret != 0)
        goto discard;

    if (flags_isset(flags, BTD_UPDATE) && epg->indx == 0) {
        EPG *save_sp = cp->csp;
        cp->csp = epg;
        ret = __bam_pupdate(dbc, epg->page);
        cp->csp = save_sp;
        if (ret != 0)
            goto discard;
    }

    pgno = page_get_pgno(epg->page);
    nitems = page_get_entries(epg->page);

    ret = __memp_fput(mpf, dbc->thread_info, epg->page, dbc->priority);
    epg->page = NULL;
    if ((t_ret = __TLPUT(dbc, epg->lock)) != 0 && ret == 0)
        ret = t_ret;

    if (ret != 0)
        goto err_inc;

    /* Then, discard any pages that we don't care about. */
discard:
    for (epg = cp->sp; epg < stack_epg; ++epg) {
        if ((t_ret = __memp_fput(mpf, dbc->thread_info, epg->page, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
        epg->page = NULL;
        if ((t_ret = __TLPUT(dbc, epg->lock)) != 0 && ret == 0)
            ret = t_ret;
    }
    if (ret != 0)
        goto err;

    /* Free the rest of the pages in the stack. */
    while (++epg <= cp->csp) {
        ret = __memp_dirty(mpf, &epg->page, dbc->thread_info, dbc->txn, dbc->priority, 0);
        if (ret != 0)
            goto err;
        /*
         * Delete page entries so they will be restored as part of
         * recovery.  We don't need to do cursor adjustment here as
         * the pages are being emptied by definition and so cannot
         * be referenced by a cursor.
         */
        if (page_get_entries(epg->page) != 0) {
            DB_ASSERT(dbp->env, page_get_level(epg->page) != 1);

            ret = __bam_ditem(dbc, epg->page, epg->indx);
            if (ret != 0)
                goto err;
            /*
             * Sheer paranoia: if we find any pages that aren't
             * emptied by the delete, someone else added an item
             * while we were walking the tree, and we discontinue
             * the delete.  Shouldn't be possible, but we check
             * regardless.
             */
            if (page_get_entries(epg->page) != 0)
                goto err;
        }

        ret = __db_free(dbc, epg->page, 0);
        if (cp->common.page == epg->page)
            cp->common.page = NULL;
        epg->page = NULL;
        if ((t_ret = __TLPUT(dbc, epg->lock)) != 0 && ret == 0)
            ret = t_ret;
        if (ret != 0)
            goto err_inc;
    }

    if (0) {
err_inc:
        ++epg;
err:
        for (; epg <= cp->csp; ++epg) {
            if (epg->page != NULL) {
                (void)__memp_fput(mpf, dbc->thread_info, epg->page, dbc->priority);
                epg->page = NULL;
            }
            (void)__TLPUT(dbc, epg->lock);
        }
        BT_STK_CLR(cp);
        return ret;
    }
    BT_STK_CLR(cp);

    /*
     * If we just deleted the next-to-last item from the root page, the
     * tree can collapse one or more levels.  While there remains only a
     * single item on the root page, write lock the last page referenced
     * by the root page and copy it over the root page.
     * Note that if pgno is the root of a btree database then the root
     * cannot change as we have it locked.
     */
    if (nitems != 1)
        return 0;
    root_pgno = BAM_ROOT_PGNO(dbc);
    if (pgno != root_pgno)
        return 0;

    for (done = 0; !done;) {
        /* Initialize. */
        parent = child = NULL;
        lock_init(&p_lock);
        lock_init(&c_lock);

        /* Get the root. */
        root_pgno = cp->common.root;
        ret = __bam_get_root_page(dbc, &root_pgno, &parent, DB_MPOOL_DIRTY, DB_LOCK_WRITE,
                                  &p_lock);

        DB_ASSERT(dbp->env, parent != NULL);
        if (ret != 0 || page_get_entries(parent) != 1)
            goto stop;

        switch (page_get_type(parent)) {
        case P_IBTREE:
            /*
             * If this is overflow, then try to delete it.
             * The child may or may not still point at it.
             */
            {
            BINTERNAL *bi = get_binternal(dbp, parent, 0);
            if (b_type(bi->type) == B_OVERFLOW)
                if ((ret = __db_doff(dbc, ((BOVERFLOW *)bi->data)->pgno)) != 0)
                    goto stop;
            pgno = bi->pgno;
            }
            break;
        case P_IRECNO:
            pgno = get_rinternal(dbp, parent, 0)->pgno;
            break;
        default:
            goto stop;
        }

        /* Lock the child page. */
        ret = __db_lget(dbc, 0, pgno, DB_LOCK_WRITE, 0, &c_lock);
        if (ret != 0)
            goto stop;
        if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY, &child)) !=
            0)
            goto stop;

        /* Log the change. */
        if (DBC_LOGGING(dbc)) {
            memset(&a, 0, sizeof(a));
            a.data = child;
            a.size = dbp->pgsize;
            memset(&b, 0, sizeof(b));
            b.data = p_entry(dbp, parent, 0);
            b.size = page_get_type(parent) == P_IRECNO ? RINTERNAL_SIZE
                                              : binternal_size(((BINTERNAL *)b.data)->len);
            ret = __bam_rsplit_log(dbp, dbc->txn, &child->lsn, 0, page_get_pgno(child), &a,
                                        page_get_pgno(parent), re_nrec(parent), &b, &parent->lsn);
            if (ret != 0)
                goto stop;
        } else
            lsn_set_not_logged(&child->lsn);

        /*
         * Make the switch.
         *
         * One fixup -- internal pages below the top level do not store
         * a record count, so we have to preserve it if we're not
         * converting to a leaf page.  Note also that we are about to
         * overwrite the parent page, including its LSN.  This is OK
         * because the log message we wrote describing this update
         * stores its LSN on the child page.  When the child is copied
         * onto the parent, the correct LSN is copied into place.
         */
        db_recno_t rcnt = 0;
        if (f_isset(cp->flags, C_RECNUM) && page_get_level(child) > LEAFLEVEL)
            rcnt = re_nrec(parent);

        memcpy(parent, child, dbp->pgsize);
        page_set_pgno(parent, root_pgno);

        if (f_isset(cp->flags, C_RECNUM) && page_get_level(child) > LEAFLEVEL)
            re_nrec_set(parent, rcnt);

        /* Adjust the cursors. */
        ret = __bam_ca_rsplit(dbc, page_get_pgno(child), root_pgno);
        if (ret != 0)
            goto stop;

        /*
         * Free the page copied onto the root page and discard its
         * lock.  (The call to __db_free() discards our reference
         * to the page.)
         */
        ret = __db_free(dbc, child, 0);
        if (ret != 0) {
            child = NULL;
            goto stop;
        }
        child = NULL;

        if (0) {
stop:
            done = 1;
        }
        if ((t_ret = __TLPUT(dbc, p_lock)) != 0 && ret == 0)
            ret = t_ret;
        if (parent != NULL &&
            (t_ret = __memp_fput(mpf, dbc->thread_info, parent, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
        if ((t_ret = __TLPUT(dbc, c_lock)) != 0 && ret == 0)
            ret = t_ret;
        if (child != NULL &&
            (t_ret = __memp_fput(mpf, dbc->thread_info, child, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
    }

    return ret;
}

/*
 *	Update parent key pointers up the tree after putting a new key
 *	at the start of a leaf page.
 */
int __bam_pupdate(DBC *dbc, PAGE *lpg)
{
    const struct __env *env = dbc->env;
    BTREE_CURSOR *cp = (BTREE_CURSOR *)dbc->internal;
    int ret = 0;

    /*
     * Update the parents up the tree.  __bam_pinsert only looks at the
     * left child if is a leaf page, so we don't need to change it.  We
     * just do a delete and insert; a replace is possible but reusing
     * pinsert is better.
     */
    for (EPG *epg = &cp->csp[-1]; epg >= cp->sp; epg--) {
        ret = __memp_dirty(dbc->dbp->mpf, &epg->page, dbc->thread_info, dbc->txn, dbc->priority, 0);
        if (ret != 0)
            return ret;

        epg->indx--;
        if ((ret = __bam_pinsert(dbc, epg, 0, lpg, epg[1].page, BPI_NORECNUM | BPI_REPLACE)) != 0) {
            if (ret == DB_NEEDSPLIT) {
                /* This should not happen. */
                __db_errx(env, DB_STR_A("1020", "Not enough room in parent: %s: page %lu", "%s %lu"),
                    dbc->dbp->fname, (unsigned long)page_get_pgno(epg->page));
                ret = __env_panic(env, EINVAL);
            }

            epg->indx++;
            return ret;
        }

        epg->indx++;
    }

    return ret;
}
