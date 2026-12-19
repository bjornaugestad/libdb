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

static int __db_build_bi(struct __db *, DB_FH *, PAGE *, PAGE *, uint32_t, int *);
static int __db_build_ri(struct __db *, PAGE *, PAGE *, uint32_t, int *);
static int __db_up_ovref(struct __db *, DB_FH *, db_pgno_t);

#define GET_PAGE(dbp, fhp, pgno, page)                                                             \
    {                                                                                              \
        if ((ret = __os_seek(dbp->env, fhp, pgno, (dbp)->pgsize, 0)) != 0)                         \
            goto err;                                                                              \
        if ((ret = __os_read(dbp->env, fhp, page, (dbp)->pgsize, &n)) != 0)                        \
            goto err;                                                                              \
    }
#define PUT_PAGE(dbp, fhp, pgno, page)                                                             \
    {                                                                                              \
        if ((ret = __os_seek(dbp->env, fhp, pgno, (dbp)->pgsize, 0)) != 0)                         \
            goto err;                                                                              \
        if ((ret = __os_write(dbp->env, fhp, page, (dbp)->pgsize, &n)) != 0)                       \
            goto err;                                                                              \
    }

/*
 *	Convert 3.0 off-page duplicates to 3.1 off-page duplicates.
 *
 *	This code and its descendants should be removed when support for
 *	upgrading from a 3.0 database format is removed.
 */
int __db_31_offdup(struct __db *dbp, char *real_name, DB_FH *fhp, int sorted, db_pgno_t *pgnop)
{
    PAGE *ipage, *page;
    db_indx_t indx;
    db_pgno_t cur_cnt, i, next_cnt, pgno, *pgno_cur, pgno_last;
    db_pgno_t *pgno_next, pgno_max, *tmp;
    db_recno_t nrecs;
    size_t n;
    int level, nomem, ret;

    ipage = page = NULL;
    pgno_cur = pgno_next = NULL;

    /* Allocate room to hold a page. */
    ret = __os_malloc(dbp->env, dbp->pgsize, &page);
    if (ret != 0)
        goto err;

    /*
     * Walk the chain of 3.0 off-page duplicates.  Each one is converted
     * in place to a 3.1 off-page duplicate page.  If the duplicates are
     * sorted, they are converted to a Btree leaf page, otherwise to a
     * Recno leaf page.
     */
    for (nrecs = 0, cur_cnt = pgno_max = 0, pgno = *pgnop; pgno != PGNO_INVALID;) {
        if (pgno_max == cur_cnt) {
            pgno_max += 20;
            ret = __os_realloc(dbp->env, pgno_max * sizeof(db_pgno_t), &pgno_cur);
            if (ret != 0)
                goto err;
        }
        pgno_cur[cur_cnt++] = pgno;

        GET_PAGE(dbp, fhp, pgno, page);
        nrecs += page_get_entries(page);
        page_set_level(page, LEAFLEVEL);
        page_set_type(page, sorted ? P_LDUP : P_LRECNO);
        /*
         * !!!
         * struct __db didn't zero the LSNs on off-page duplicates pages.
         */
        lsn_set_zero(page_lsn_ref(page));
        PUT_PAGE(dbp, fhp, pgno, page);

        pgno = page_get_next_pgno(page);
    }

    /* If we only have a single page, it's easy. */
    if (cur_cnt <= 1)
        goto done;

    /*
     * pgno_cur is the list of pages we just converted.  We're
     * going to walk that list, but we'll need to create a new
     * list while we do so.
     */
    ret = __os_malloc(dbp->env, cur_cnt * sizeof(db_pgno_t), &pgno_next);
    if (ret != 0)
        goto err;

    /* Figure out where we can start allocating new pages. */
    ret = __db_lastpgno(dbp, real_name, fhp, &pgno_last);
    if (ret != 0)
        goto err;

    /* Allocate room for an internal page. */
    ret = __os_malloc(dbp->env, dbp->pgsize, &ipage);
    if (ret != 0)
        goto err;
    page_set_pgno(ipage, PGNO_INVALID);

    /*
     * Repeatedly walk the list of pages, building internal pages, until
     * there's only one page at a level.
     */
    for (level = LEAFLEVEL + 1; cur_cnt > 1; ++level) {
        for (indx = 0, i = next_cnt = 0; i < cur_cnt;) {
            if (indx == 0) {
                page_init(ipage, dbp->pgsize, pgno_last, PGNO_INVALID, PGNO_INVALID, level,
                       sorted ? P_IBTREE : P_IRECNO);
                lsn_set_zero(page_lsn_ref(ipage));

                pgno_next[next_cnt++] = pgno_last++;
            }

            GET_PAGE(dbp, fhp, pgno_cur[i], page);

            /*
             * If the duplicates are sorted, put the first item on
             * the lower-level page onto a Btree internal page. If
             * the duplicates are not sorted, create an internal
             * Recno structure on the page.  If either case doesn't
             * fit, push out the current page and start a new one.
             */
            nomem = 0;
            if (sorted) {
                ret = __db_build_bi(dbp, fhp, ipage, page, indx, &nomem);
                if (ret != 0)
                    goto err;
            } else if ((ret = __db_build_ri(dbp, ipage, page, indx, &nomem)) != 0)
                goto err;
            if (nomem) {
                indx = 0;
                PUT_PAGE(dbp, fhp, (*page_pgno_ref(ipage)), ipage);
            } else {
                ++indx;
                page_inc_entries(ipage);
                ++i;
            }
        }

        /*
         * Push out the last internal page.  Set the top-level record
         * count if we've reached the top.
         */
        if (next_cnt == 1)
            re_nrec_set(ipage, nrecs);
        PUT_PAGE(dbp, fhp, (*page_pgno_ref(ipage)), ipage);

        /* Swap the current and next page number arrays. */
        cur_cnt = next_cnt;
        tmp = pgno_cur;
        pgno_cur = pgno_next;
        pgno_next = tmp;
    }

done:
    *pgnop = pgno_cur[0];

err:
    if (pgno_cur != NULL)
        free(pgno_cur);
    if (pgno_next != NULL)
        free(pgno_next);
    if (ipage != NULL)
        free(ipage);
    if (page != NULL)
        free(page);

    return ret;
}

/*
 *	Build a BINTERNAL entry for a parent page.
 */
static int __db_build_bi(struct __db *dbp, DB_FH *fhp, PAGE *ipage, PAGE *page, uint32_t indx, int *nomemp)
{
    BINTERNAL bi, *child_bi;
    BKEYDATA *child_bk;
    uint8_t *p;
    int ret;

    db_indx_t *inp = p_inp(dbp, ipage);
    switch (page_get_type(page)) {
    case P_IBTREE:
        child_bi = get_binternal(dbp, page, 0);
        if (p_freespace(dbp, ipage) < binternal_psize(child_bi->len)) {
            *nomemp = 1;
            return 0;
        }
        inp[indx] = page_sub_hf_offset(ipage, binternal_size(child_bi->len));
        p = p_entry(dbp, ipage, indx);

        bi.len = child_bi->len;
        b_tset(&(bi.type), child_bi->type);
        bi.pgno = page_get_pgno(page);
        bi.nrecs = __bam_total(dbp, page);
        memcpy(p, &bi, SSZA(BINTERNAL, data));
        p += SSZA(BINTERNAL, data);
        memcpy(p, child_bi->data, child_bi->len);

        /* Increment the overflow ref count. */
        if (b_type(child_bi->type) == B_OVERFLOW)
            if ((ret = __db_up_ovref(dbp, fhp, ((BOVERFLOW *)(child_bi->data))->pgno)) != 0)
                return ret;
        break;
    case P_LDUP:
        child_bk = get_bkeydata(dbp, page, 0);
        switch (b_type(child_bk->type)) {
        case B_KEYDATA:
            if (p_freespace(dbp, ipage) < binternal_psize(child_bk->len)) {
                *nomemp = 1;
                return 0;
            }
            inp[indx] = page_sub_hf_offset(ipage, binternal_size(child_bk->len));
            p = p_entry(dbp, ipage, indx);

            bi.len = child_bk->len;
            b_tset(&(bi.type), child_bk->type);
            bi.pgno = page_get_pgno(page);
            bi.nrecs = __bam_total(dbp, page);
            memcpy(p, &bi, SSZA(BINTERNAL, data));
            p += SSZA(BINTERNAL, data);
            memcpy(p, child_bk->data, child_bk->len);
            break;
        case B_OVERFLOW:
            if (p_freespace(dbp, ipage) < binternal_psize(BOVERFLOW_SIZE)) {
                *nomemp = 1;
                return 0;
            }
            inp[indx] = page_sub_hf_offset(ipage, binternal_size(BOVERFLOW_SIZE));
            p = p_entry(dbp, ipage, indx);

            bi.len = BOVERFLOW_SIZE;
            b_tset(&(bi.type), child_bk->type);
            bi.pgno = page_get_pgno(page);
            bi.nrecs = __bam_total(dbp, page);
            memcpy(p, &bi, SSZA(BINTERNAL, data));
            p += SSZA(BINTERNAL, data);
            memcpy(p, child_bk, BOVERFLOW_SIZE);

            /* Increment the overflow ref count. */
            ret = __db_up_ovref(dbp, fhp, ((BOVERFLOW *)child_bk)->pgno);
            if (ret != 0)
                return ret;
            break;
        default:
            return (__db_pgfmt(dbp->env, page_get_pgno(page)));
        }
        break;
    default:
        return (__db_pgfmt(dbp->env, page_get_pgno(page)));
    }

    return 0;
}

/*
 *	Build a RINTERNAL entry for an internal parent page.
 */
static int __db_build_ri(struct __db *dbp, PAGE *ipage, PAGE *page, uint32_t indx, int *nomemp)
{
    RINTERNAL ri;

    db_indx_t *inp = p_inp(dbp, ipage);
    if (p_freespace(dbp, ipage) < RINTERNAL_PSIZE) {
        *nomemp = 1;
        return 0;
    }

    ri.pgno = page_get_pgno(page);
    ri.nrecs = __bam_total(dbp, page);
    inp[indx] = page_sub_hf_offset(ipage, RINTERNAL_SIZE);
    memcpy(p_entry(dbp, ipage, indx), &ri, RINTERNAL_SIZE);

    return 0;
}

/*
 *	Increment the reference count on an overflow page.
 */
static int __db_up_ovref(struct __db *dbp, DB_FH *fhp, db_pgno_t pgno)
{
    PAGE *page;
    size_t n;
    int ret;

    /* Allocate room to hold a page. */
    ret = __os_malloc(dbp->env, dbp->pgsize, &page);
    if (ret != 0)
        return ret;

    GET_PAGE(dbp, fhp, pgno, page);
    ++OV_REF(page);
    PUT_PAGE(dbp, fhp, pgno, page);

err:
    free(page);

    return ret;
}
