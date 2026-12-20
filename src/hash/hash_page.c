#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */
/*
 * Copyright (c) 1990, 1993, 1994
 *	Margo Seltzer.  All rights reserved.
 */
/*
 * Copyright (c) 1990, 1993, 1994
 *	The Regents of the University of California.  All rights reserved.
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

/*
 * PACKAGE:  hashing
 *
 * DESCRIPTION:
 *	Page manipulation for hashing package.
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_compact.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/hash.h"
#include "dbinc/btree.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

#ifdef HAVE_DST
#include "sim_buggify.h" /* DST buggify points (--enable-dst only). */
#endif

static int __hamc_delpg(DBC *, db_pgno_t, db_pgno_t, uint32_t, db_ham_mode, uint32_t *);
static int __ham_getindex_sorted(DBC *, PAGE *, const struct db_dbt *, uint32_t, int *, db_indx_t *);
static int __ham_getindex_unsorted(DBC *, PAGE *, const struct db_dbt *, int *, db_indx_t *);

int __ham_item(DBC *dbc, db_lockmode_t mode, db_pgno_t *pgnop)
{
    db_pgno_t next_pgno;
    int ret;

    struct db *dbp = dbc->dbp;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    if (f_isset(hcp->flags, H_DELETED)) {
        __db_errx(dbp->env, DB_STR("1132", "Attempt to return a deleted item"));
        return EINVAL;
    }
    f_clear(&hcp->flags, H_OK | H_NOMORE);

    /* Check if we need to get a page for this cursor. */
    ret = __ham_get_cpage(dbc, mode);
    if (ret != 0)
        return ret;

recheck:
    /* Check if we are looking for space in which to insert an item. */
    if (hcp->seek_size != 0 && hcp->seek_found_page == PGNO_INVALID &&
        hcp->seek_size < p_freespace(dbp, hcp->common.page)) {
        hcp->seek_found_page = hcp->common.pgno;
        hcp->seek_found_indx = NDX_INVALID;
    }

    /* Check for off-page duplicates. */
    if (hcp->common.indx < page_get_entries(hcp->common.page) &&
        HPAGE_TYPE(dbp, hcp->common.page, H_DATAINDEX(hcp->common.indx)) == H_OFFDUP) {
        memcpy(pgnop, HOFFDUP_PGNO(H_PAIRDATA(dbp, hcp->common.page, hcp->common.indx)), sizeof(db_pgno_t));
        f_set(&hcp->flags, H_OK);
        return 0;
    }

    /* Check if we need to go on to the next page. */
    if (f_isset(hcp->flags, H_ISDUP))
        /*
         * ISDUP is set, and offset is at the beginning of the datum.
         * We need to grab the length of the datum, then set the datum
         * pointer to be the beginning of the datum.
         */
        memcpy(&hcp->dup_len, HKEYDATA_DATA(H_PAIRDATA(dbp, hcp->common.page, hcp->common.indx)) + hcp->dup_off,
               sizeof(db_indx_t));

    if (hcp->common.indx >= (db_indx_t)page_get_entries(hcp->common.page)) {
        /* Fetch next page. */
        if (page_get_next_pgno(hcp->common.page) == PGNO_INVALID) {
            f_set(&hcp->flags, H_NOMORE);
            return DB_NOTFOUND;
        }
        next_pgno = page_get_next_pgno(hcp->common.page);
        hcp->common.indx = 0;
        ret = __ham_next_cpage(dbc, next_pgno);
        if (ret != 0)
            return ret;
        goto recheck;
    }

    f_set(&hcp->flags, H_OK);
    return 0;
}

int __ham_item_reset(DBC *dbc)
{
    int ret, t_ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    ret = 0;
    if (hcp->common.page != NULL) {
        ret = __memp_fput(mpf, dbc->thread_info, hcp->common.page, dbc->priority);
        hcp->common.page = NULL;
    }

    if ((t_ret = __ham_item_init(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

int __ham_item_init(DBC *dbc)
{

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    /*
     * If this cursor still holds any locks, we must release them if
     * we are not running with transactions.
     */
    int ret = __TLPUT(dbc, hcp->common.lock);

    /*
     * The following fields must *not* be initialized here because they
     * may have meaning across inits.
     *	hlock, hdr, split_buf, stats
     */
    hcp->bucket = BUCKET_INVALID;
    hcp->lbucket = BUCKET_INVALID;
    lock_init(&hcp->common.lock);
    hcp->common.lock_mode = DB_LOCK_NG;
    hcp->dup_off = 0;
    hcp->dup_len = 0;
    hcp->dup_tlen = 0;
    hcp->seek_size = 0;
    hcp->seek_found_page = PGNO_INVALID;
    hcp->seek_found_indx = NDX_INVALID;
    hcp->flags = 0;

    hcp->common.pgno = PGNO_INVALID;
    hcp->common.indx = NDX_INVALID;
    hcp->common.page = NULL;

    return ret;
}

/*
 * Returns the last item in a bucket.
 */
int __ham_item_last(DBC *dbc, db_lockmode_t mode, db_pgno_t *pgnop)
{
    int ret;

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    ret = __ham_item_reset(dbc);
    if (ret != 0)
        return ret;

    hcp->bucket = hcp->hdr->max_bucket;
    hcp->common.pgno = BUCKET_TO_PAGE(hcp, hcp->bucket);
    f_set(&hcp->flags, H_OK);
    return (__ham_item_prev(dbc, mode, pgnop));
}

int __ham_item_first(DBC *dbc, db_lockmode_t mode, db_pgno_t *pgnop)
{
    int ret;

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    ret = __ham_item_reset(dbc);
    if (ret != 0)
        return ret;
    f_set(&hcp->flags, H_OK);
    hcp->bucket = 0;
    hcp->common.pgno = BUCKET_TO_PAGE(hcp, hcp->bucket);
    hcp->dup_off = 0;
    return (__ham_item_next(dbc, mode, pgnop));
}

/*
 *	Returns a pointer to key/data pair on a page.  In the case of
 *	bigkeys, just returns the page number and index of the bigkey
 *	pointer pair.
 */
int __ham_item_prev(DBC *dbc, db_lockmode_t mode, db_pgno_t *pgnop)
{
    db_pgno_t next_pgno;
    int ret;

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    struct db *dbp = dbc->dbp;

    /*
     * There are 5 cases for backing up in a hash file.
     * Case 1: In the middle of a page, no duplicates, just dec the index.
     * Case 2: In the middle of a duplicate set, back up one.
     * Case 3: At the beginning of a duplicate set, get out of set and
     *	back up to next key.
     * Case 4: At the beginning of a page; go to previous page.
     * Case 5: At the beginning of a bucket; go to prev bucket.
     */
    f_clear(&hcp->flags, H_OK | H_NOMORE | H_DELETED);

    ret = __ham_get_cpage(dbc, mode);
    if (ret != 0)
        return ret;

    /*
     * First handle the duplicates.  Either you'll get the key here
     * or you'll exit the duplicate set and drop into the code below
     * to handle backing up through keys.
     */
    if (!f_isset(hcp->flags, H_NEXT_NODUP) && f_isset(hcp->flags, H_ISDUP)) {
        if (HPAGE_TYPE(dbp, hcp->common.page, H_DATAINDEX(hcp->common.indx)) == H_OFFDUP) {
            memcpy(pgnop, HOFFDUP_PGNO(H_PAIRDATA(dbp, hcp->common.page, hcp->common.indx)), sizeof(db_pgno_t));
            f_set(&hcp->flags, H_OK);
            return 0;
        }

        /* Duplicates are on-page. */
        if (hcp->dup_off != 0) {
            memcpy(&hcp->dup_len,
                   HKEYDATA_DATA(H_PAIRDATA(dbp, hcp->common.page, hcp->common.indx)) + hcp->dup_off -
                       sizeof(db_indx_t),
                   sizeof(db_indx_t));
            hcp->dup_off -= DUP_SIZE(hcp->dup_len);
            return (__ham_item(dbc, mode, pgnop));
        }
    }

    /*
     * If we get here, we are not in a duplicate set, and just need
     * to back up the cursor.  There are still three cases:
     * midpage, beginning of page, beginning of bucket.
     */

    if (f_isset(hcp->flags, H_DUPONLY)) {
        f_clear(&hcp->flags, H_OK);
        f_set(&hcp->flags, H_NOMORE);
        return 0;
    } else
        /*
         * We are no longer in a dup set;  flag this so the dup code
         * will reinitialize should we stumble upon another one.
         */
        f_clear(&hcp->flags, H_ISDUP);

    if (hcp->common.indx == 0) { /* Beginning of page. */
        hcp->common.pgno = page_get_prev_pgno(hcp->common.page);
        if (hcp->common.pgno == PGNO_INVALID) {
            /* Beginning of bucket. */
            f_set(&hcp->flags, H_NOMORE);
            return DB_NOTFOUND;
        } else if ((ret = __ham_next_cpage(dbc, hcp->common.pgno)) != 0)
            return ret;
        else
            hcp->common.indx = page_get_entries(hcp->common.page);
    }

    /*
     * Either we've got the cursor set up to be decremented, or we
     * have to find the end of a bucket.
     */
    if (hcp->common.indx == NDX_INVALID) {
        DB_ASSERT(dbp->env, hcp->common.page != NULL);

        hcp->common.indx = page_get_entries(hcp->common.page);
        for (next_pgno = page_get_next_pgno(hcp->common.page); next_pgno != PGNO_INVALID;
             next_pgno = page_get_next_pgno(hcp->common.page)) {
            ret = __ham_next_cpage(dbc, next_pgno);
            if (ret != 0)
                return ret;
            hcp->common.indx = page_get_entries(hcp->common.page);
        }

        if (hcp->common.indx == 0) {
            /* Bucket was empty. */
            f_set(&hcp->flags, H_NOMORE);
            return DB_NOTFOUND;
        }
    }

    hcp->common.indx -= 2;

    return (__ham_item(dbc, mode, pgnop));
}

/*
 * Sets the cursor to the next key/data pair on a page.
 */
int __ham_item_next(DBC *dbc, db_lockmode_t mode, db_pgno_t *pgnop)
{
    int ret;

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    ret = __ham_get_cpage(dbc, mode);
    if (ret != 0)
        return ret;

    /*
     * Deleted on-page duplicates are a weird case. If we delete the last
     * one, then our cursor is at the very end of a duplicate set and
     * we actually need to go on to the next key.
     */
    if (f_isset(hcp->flags, H_DELETED)) {
        if (hcp->common.indx != NDX_INVALID && f_isset(hcp->flags, H_ISDUP) &&
            HPAGE_TYPE(dbc->dbp, hcp->common.page, H_DATAINDEX(hcp->common.indx)) == H_DUPLICATE &&
            hcp->dup_tlen == hcp->dup_off) {
            if (f_isset(hcp->flags, H_DUPONLY)) {
                f_clear(&hcp->flags, H_OK);
                f_set(&hcp->flags, H_NOMORE);
                return 0;
            } else {
                f_clear(&hcp->flags, H_ISDUP);
                hcp->common.indx += 2;
            }
        } else if (!f_isset(hcp->flags, H_ISDUP) && f_isset(hcp->flags, H_DUPONLY)) {
            f_clear(&hcp->flags, H_OK);
            f_set(&hcp->flags, H_NOMORE);
            return 0;
        } else if (f_isset(hcp->flags, H_ISDUP) && f_isset(hcp->flags, H_NEXT_NODUP)) {
            f_clear(&hcp->flags, H_ISDUP);
            hcp->common.indx += 2;
        }
        f_clear(&hcp->flags, H_DELETED);
    } else if (hcp->common.indx == NDX_INVALID) {
        hcp->common.indx = 0;
        f_clear(&hcp->flags, H_ISDUP);
    } else if (f_isset(hcp->flags, H_NEXT_NODUP)) {
        hcp->common.indx += 2;
        f_clear(&hcp->flags, H_ISDUP);
    } else if (f_isset(hcp->flags, H_ISDUP) && hcp->dup_tlen != 0) {
        if (hcp->dup_off + DUP_SIZE(hcp->dup_len) >= hcp->dup_tlen && f_isset(hcp->flags, H_DUPONLY)) {
            f_clear(&hcp->flags, H_OK);
            f_set(&hcp->flags, H_NOMORE);
            return 0;
        }
        hcp->dup_off += DUP_SIZE(hcp->dup_len);
        if (hcp->dup_off >= hcp->dup_tlen) {
            f_clear(&hcp->flags, H_ISDUP);
            hcp->common.indx += 2;
        }
    } else if (f_isset(hcp->flags, H_DUPONLY)) {
        f_clear(&hcp->flags, H_OK);
        f_set(&hcp->flags, H_NOMORE);
        return 0;
    } else {
        hcp->common.indx += 2;
        f_clear(&hcp->flags, H_ISDUP);
    }

    ret = __ham_item(dbc, mode, pgnop);
    return ret;
}

/*
 * Used for adding a pair of elements to a sorted page. We are guaranteed that
 * the pair will fit on this page.
 *
 * indexp will return the point at which we inserted the pair.
 *
 * We're overloading the meaning of the H_OFFPAGE type here, which is a little
 * bit sleazy. When we recover deletes, we have the entire entry instead of
 * having only the struct db_dbt, so we'll pass type H_OFFPAGE to mean "copy the whole
 * entry" as opposed to constructing an H_KEYDATA around it. In the recovery
 * case it is assumed that a valid index is passed in, since a lookup using
 * the overloaded H_OFFPAGE key will be incorrect.
 */
int __ham_insertpair(DBC *dbc, PAGE *p, db_indx_t *indxp, const struct db_dbt *key_dbt, const struct db_dbt *data_dbt,
    uint32_t key_type, uint32_t data_type)
{
    uint32_t ksize, dsize, increase, distance;
    uint8_t *offset;
    int i;

    struct db *dbp = dbc->dbp;
    uint16_t n = page_get_entries(p);
    db_indx_t *inp = p_inp(dbp, p);
    ksize = (key_type == H_OFFPAGE) ? key_dbt->size : HKEYDATA_SIZE(key_dbt->size);
    dsize = (data_type == H_OFFPAGE || data_type == H_OFFDUP) ? data_dbt->size
                                                              : HKEYDATA_SIZE(data_dbt->size);
    increase = ksize + dsize;

    DB_ASSERT(dbp->env, indxp != NULL && *indxp != NDX_INVALID);
    DB_ASSERT(dbp->env, p_freespace(dbp, p) >= dsize + ksize + 2 * sizeof(db_indx_t));
    uint16_t indx = *indxp;

    /* Special case if the page is empty or inserting at end of page.*/
    if (n == 0 || indx == n) {
        inp[indx] = page_get_hf_offset(p) - ksize;
        inp[indx + 1] = page_get_hf_offset(p) - increase;
    } else {
        /*
         * Shuffle the data elements.
         *
         * For example, inserting an element that sorts between items
         * 2 and 3 on a page:
         * The copy starts from the beginning of the second item.
         *
         * ---------------------------
         * |pgheader..
         * |__________________________
         * ||1|2|3|4|...
         * |--------------------------
         * |
         * |__________________________
         * |              ...|4|3|2|1|
         * |--------------------------
         * ---------------------------
         *
         * Becomes:
         *
         * ---------------------------
         * |pgheader..
         * |__________________________
         * ||1|2|2a|3|4|...
         * |--------------------------
         * |
         * |__________________________
         * |           ...|4|3|2a|2|1|
         * |--------------------------
         * ---------------------------
         *
         * Index's 3,4 etc move down the page.
         * The data for 3,4,etc moves up the page by sizeof(2a)
         * The index pointers in 3,4 etc are updated to point at the
         * relocated data.
         * It is necessary to move the data (not just adjust the index)
         * since the hash format uses consecutive data items to
         * dynamically calculate the item size.
         * An item in this example is a key/data pair.
         */
        offset = (uint8_t *)p + page_get_hf_offset(p);
        if (indx == 0)
            distance = dbp->pgsize - page_get_hf_offset(p);
        else
            distance = (uint32_t)(p_entry(dbp, p, indx - 1) - offset);
        memmove(offset - increase, offset, distance);

        /* Shuffle the index array */
        memmove(&inp[indx + 2], &inp[indx], (n - indx) * sizeof(db_indx_t));

        /* update the index array */
        for (i = indx + 2; i < n + 2; i++)
            inp[i] -= increase;

        /* set the new index elements. */
        inp[indx] = (page_get_hf_offset(p) - increase) + distance + dsize;
        inp[indx + 1] = (page_get_hf_offset(p) - increase) + distance;
    }

    page_sub_hf_offset(p, increase);
    /* insert the new elements */
    if (key_type == H_OFFPAGE)
        memcpy(p_entry(dbp, p, indx), key_dbt->data, key_dbt->size);
    else
        PUT_HKEYDATA(p_entry(dbp, p, indx), key_dbt->data, key_dbt->size, key_type);
    if (data_type == H_OFFPAGE || data_type == H_OFFDUP)
        memcpy(p_entry(dbp, p, indx + 1), data_dbt->data, data_dbt->size);
    else
        PUT_HKEYDATA(p_entry(dbp, p, indx + 1), data_dbt->data, data_dbt->size, data_type);
    page_add_entries(p, 2);

    /*
     * If debugging a sorted hash page problem, this is a good place to
     * insert a call to __ham_verify_sorted_page.
     * It used to be called when diagnostic mode was enabled, but that
     * causes problems in recovery if a custom comparator was used.
     */
    return 0;
}

/*
 * The key_type parameter overloads the entry type to allow for comparison of
 * a key struct db_dbt that contains off-page data. A key that is not of type H_OFFPAGE
 * might contain data larger than the page size, since this routine can be
 * called with user-provided DBTs.
 */
int __ham_getindex(DBC *dbc, PAGE *p, const struct db_dbt *key, uint32_t key_type, int *match,
    db_indx_t *indx)
{
    /* Since all entries are key/data pairs. */
    DB_ASSERT(dbc->env, page_get_entries(p) % 2 == 0);

    /* Support pre 4.6 unsorted hash pages. */
    if (p->type == P_HASH_UNSORTED)
        return (__ham_getindex_unsorted(dbc, p, key, match, indx));
    else
        return (__ham_getindex_sorted(dbc, p, key, key_type, match, indx));
}

#undef min
#define min(a, b) (((a) < (b)) ? (a) : (b))

/*
 * Perform a linear search of an unsorted (pre 4.6 format) hash page.
 *
 * This routine is never used to generate an index for insertion, because any
 * unsorted page is sorted before we insert.
 *
 * Returns 0 if an exact match is found, with indx set to requested elem.
 * Returns 1 if the item did not exist, indx is set to the last element on the
 * page.
 */
static int __ham_getindex_unsorted(DBC *dbc, PAGE *p, const struct db_dbt *key, int *match, db_indx_t *indx)
{
    struct db_dbt pg_dbt;
    db_pgno_t pgno;
    int i, n, res, ret;
    uint32_t tlen;
    uint8_t *hk;

    struct db *dbp = dbc->dbp;
    n = page_get_entries(p);
    HASH *t = dbp->h_internal;
    res = 1;

    /* Do a linear search over the page looking for an exact match */
    for (i = 0; i < n; i += 2) {
        hk = H_PAIRKEY(dbp, p, i);
        switch (HPAGE_PTYPE(hk)) {
        case H_OFFPAGE:
            /* extract item length from possibly unaligned struct db_dbt */
            memcpy(&tlen, HOFFPAGE_TLEN(hk), sizeof(uint32_t));
            if (tlen == key->size) {
                memcpy(&pgno, HOFFPAGE_PGNO(hk), sizeof(db_pgno_t));
                ret = __db_moff(dbc, key, pgno, tlen, t->h_compare, &res);
                if (ret != 0)
                    return ret;
            }
            break;
        case H_KEYDATA:
            if (t->h_compare != NULL) {
                /*
                 * Compare against the stored key at its own
                 * length -- as __ham_getindex_sorted does --
                 * and record the result: a 0 return means the
                 * keys are equal and the search is done.
                 */
                dbt_init(&pg_dbt, HKEYDATA_DATA(hk), LEN_HKEY(dbp, p, dbp->pgsize, i));
                res = t->h_compare(dbp, key, &pg_dbt);
            } else if (key->size == LEN_HKEY(dbp, p, dbp->pgsize, i))
                res = memcmp(key->data, HKEYDATA_DATA(hk), key->size);
            break;
        case H_DUPLICATE:
        case H_OFFDUP:
            /*
             * These are errors because keys are never duplicated.
             */
            /* FALLTHROUGH */
        default:
            return (__db_pgfmt(dbp->env, page_get_pgno(p)));
        }
        if (res == 0)
            break;
    }
    *indx = i;
    *match = (res == 0 ? 0 : 1);
    return 0;
}

/*
 * Perform a binary search of a sorted hash page for a key.
 * Return 0 if an exact match is found, with indx set to requested elem.
 * Return 1 if the item did not exist, indx will be set to the first element
 * greater than the requested item.
 */
static int __ham_getindex_sorted(DBC *dbc, PAGE *p, const struct db_dbt *key, uint32_t key_type, int *match,
    db_indx_t *indxp)
{
    struct db_dbt tmp_dbt;
    uint8_t *offp;
    db_indx_t indx;
    db_pgno_t off_pgno, koff_pgno;
    uint32_t base, itemlen, lim, off_len;
    uint8_t *entry;
    int res, ret;
    void *data;

    struct db *dbp = dbc->dbp;
    DB_ASSERT(dbp->env, p->type == P_HASH);

    HASH *t = dbp->h_internal;
    /* Initialize so the return params are correct for empty pages. */
    res = indx = 0;

    /* Do a binary search for the element. */
    DB_BINARY_SEARCH_FOR(base, lim, (*page_entries_ref(p)), 2)
    {
        DB_BINARY_SEARCH_INCR(indx, base, lim, 2);
        data = HKEYDATA_DATA(H_PAIRKEY(dbp, p, indx));
        /*
         * There are 4 cases here:
         *  1) Off page key, off page match
         *  2) Off page key, on page match
         *  3) On page key, off page match
         *  4) On page key, on page match
         */
        entry = p_entry(dbp, p, indx);
        if (*entry == H_OFFPAGE) {
            offp = entry;
            memcpy(&itemlen, HOFFPAGE_TLEN(offp), sizeof(itemlen));
            if (key_type == H_OFFPAGE) {
                /*
                 * Case 1.
                 *
                 * If both key and cmp DBTs refer to different
                 * offpage items, it is necessary to compare
                 * the content of the entries, in order to be
                 * able to maintain a valid lexicographic sort
                 * order.
                 */
                memcpy(&koff_pgno, HOFFPAGE_PGNO(key->data), sizeof(koff_pgno));
                memcpy(&off_pgno, HOFFPAGE_PGNO(offp), sizeof(off_pgno));
                if (koff_pgno == off_pgno)
                    res = 0;
                else {
                    memset(&tmp_dbt, 0, sizeof(tmp_dbt));
                    tmp_dbt.size = HOFFPAGE_SIZE;
                    tmp_dbt.data = offp;
                    ret = __db_coff(dbc, key, &tmp_dbt, t->h_compare, &res);
                    if (ret != 0)
                        return ret;
                }
            } else {
                /* Case 2 */
                memcpy(&off_pgno, HOFFPAGE_PGNO(offp), sizeof(off_pgno));
                ret = __db_moff(dbc, key, off_pgno, itemlen, t->h_compare, &res);
                if (ret != 0)
                    return ret;
            }
        } else {
            itemlen = LEN_HKEYDATA(dbp, p, dbp->pgsize, indx);
            if (key_type == H_OFFPAGE) {
                /* Case 3 */
                tmp_dbt.data = data;
                tmp_dbt.size = itemlen;
                offp = key->data;
                memcpy(&off_pgno, HOFFPAGE_PGNO(offp), sizeof(off_pgno));
                memcpy(&off_len, HOFFPAGE_TLEN(offp), sizeof(off_len));
                ret = __db_moff(dbc, &tmp_dbt, off_pgno, off_len, t->h_compare, &res);
                if (ret != 0)
                    return ret;
                /*
                 * Since we switched the key/match parameters
                 * in the __db_moff call, the result needs to
                 * be inverted.
                 */
                res = -res;
            } else if (t->h_compare != NULL) {
                /* Case 4, with a user comparison func */
                dbt_init(&tmp_dbt, data, itemlen);
                res = t->h_compare(dbp, key, &tmp_dbt);
            } else {
                /* Case 4, without a user comparison func */
                if ((res = memcmp(key->data, data, min(key->size, itemlen))) == 0)
                    res = itemlen > key->size ? 1 : (itemlen < key->size ? -1 : 0);
            }
        }
        if (res == 0) {
            /* Found a match */
            *indxp = indx;
            *match = 0;
            return 0;
        } else if (res > 0)
            DB_BINARY_SEARCH_SHIFT_BASE(indx, base, lim, 2);
    }
    /*
     * If no match was found, and the comparison indicates that the
     * closest match was lexicographically less than the input key adjust
     * the insertion index to be after the index of the closest match.
     */
    if (res > 0)
        indx += 2;
    *indxp = indx;
    *match = 1;
    return 0;
}

/*
 * The__ham_verify_sorted_page function is used to determine the correctness
 * of sorted hash pages. The checks are used by verification, they are
 * implemented in the hash code because they are also useful debugging aids.
 */
int __ham_verify_sorted_page(DBC *dbc, PAGE *p)
{
    struct db_dbt prev_dbt, curr_dbt;
    ENV *env;
    db_pgno_t tpgno;
    uint32_t curr_len, prev_len, tlen;
    uint16_t *indxp;
    db_indx_t i, n;
    int res, ret;
    char *prev, *curr;

    /* Validate that next, prev pointers are OK */
    n = page_get_entries(p);
    struct db *dbp = dbc->dbp;
    DB_ASSERT(dbp->env, n % 2 == 0);

    env = dbp->env;
    HASH *t = dbp->h_internal;

    /* Disable verification if a custom comparator is supplied */
    if (t->h_compare != NULL)
        return 0;

    /* Iterate through page, ensuring order */
    prev = (char *)HKEYDATA_DATA(H_PAIRKEY(dbp, p, 0));
    prev_len = LEN_HKEYDATA(dbp, p, dbp->pgsize, 0);
    for (i = 2; i < n; i += 2) {
        curr = (char *)HKEYDATA_DATA(H_PAIRKEY(dbp, p, i));
        curr_len = LEN_HKEYDATA(dbp, p, dbp->pgsize, i);

        if (HPAGE_TYPE(dbp, p, i - 2) == H_OFFPAGE && HPAGE_TYPE(dbp, p, i) == H_OFFPAGE) {
            memset(&prev_dbt, 0, sizeof(prev_dbt));
            memset(&curr_dbt, 0, sizeof(curr_dbt));
            prev_dbt.size = curr_dbt.size = HOFFPAGE_SIZE;
            prev_dbt.data = H_PAIRKEY(dbp, p, i - 2);
            curr_dbt.data = H_PAIRKEY(dbp, p, i);
            ret = __db_coff(dbc, &prev_dbt, &curr_dbt, t->h_compare, &res);
            if (ret != 0)
                return ret;
        } else if (HPAGE_TYPE(dbp, p, i - 2) == H_OFFPAGE) {
            memset(&curr_dbt, 0, sizeof(curr_dbt));
            curr_dbt.size = curr_len;
            curr_dbt.data = H_PAIRKEY(dbp, p, i);
            memcpy(&tlen, HOFFPAGE_TLEN(H_PAIRKEY(dbp, p, i - 2)), sizeof(uint32_t));
            memcpy(&tpgno, HOFFPAGE_PGNO(H_PAIRKEY(dbp, p, i - 2)), sizeof(db_pgno_t));
            ret = __db_moff(dbc, &curr_dbt, tpgno, tlen, t->h_compare, &res);
            if (ret != 0)
                return ret;
        } else if (HPAGE_TYPE(dbp, p, i) == H_OFFPAGE) {
            memset(&prev_dbt, 0, sizeof(prev_dbt));
            prev_dbt.size = prev_len;
            prev_dbt.data = H_PAIRKEY(dbp, p, i);
            memcpy(&tlen, HOFFPAGE_TLEN(H_PAIRKEY(dbp, p, i)), sizeof(uint32_t));
            memcpy(&tpgno, HOFFPAGE_PGNO(H_PAIRKEY(dbp, p, i)), sizeof(db_pgno_t));
            ret = __db_moff(dbc, &prev_dbt, tpgno, tlen, t->h_compare, &res);
            if (ret != 0)
                return ret;
        } else
            res = memcmp(prev, curr, min(curr_len, prev_len));

        if (res == 0 && curr_len > prev_len)
            res = 1;
        else if (res == 0 && curr_len < prev_len)
            res = -1;

        if (res >= 0) {
            __db_msg(env, "key1: %s, key2: %s, len: %lu\n", (char *)prev, (char *)curr,
                     (unsigned long)min(curr_len, prev_len));
            __db_msg(env, "curroffset %lu\n", (unsigned long)i);
            __db_msg(env, "indexes: ");
            for (i = 0; i < n; i++) {
                indxp = p_inp(dbp, p) + i;
                __db_msg(env, "%04X, ", *indxp);
            }
            __db_msg(env, "\n");
#ifdef HAVE_STATISTICS
            if ((ret = __db_prpage(dbp, p, DB_PR_PAGE)) != 0)
                return ret;
#endif
            DB_ASSERT(dbp->env, res < 0);
        }

        prev = curr;
        prev_len = curr_len;
    }
    return 0;
}

/*
 * A wrapper for the __ham_sort_page function. Implements logging and cursor
 * adjustments associated with sorting a page outside of recovery/upgrade.
 */
int __ham_sort_page_cursor(DBC *dbc, PAGE *page)
{
    struct db_dbt page_dbt;
    struct db_lsn new_lsn;
    int ret;

    struct db *dbp = dbc->dbp;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    if (DBC_LOGGING(dbc)) {
        page_dbt.size = dbp->pgsize;
        page_dbt.data = page;
        if ((ret = __ham_splitdata_log(dbp, dbc->txn, &new_lsn, 0, SORTPAGE, page_get_pgno(page), &page_dbt,
                                       page_lsn_ref(page))) != 0)
            return ret;
    } else
        lsn_set_not_logged(&new_lsn);
    /* Move lsn onto page. */
    page_set_lsn(page, new_lsn); /* Structure assignment. */

    /*
     * Invalidate the saved index, it needs to be retrieved
     * again once the page is sorted.
     */
    hcp->seek_found_indx = NDX_INVALID;
    hcp->seek_found_page = PGNO_INVALID;

    return (__ham_sort_page(dbc, &hcp->split_buf, page));
}

/*
 * Convert a page from P_HASH_UNSORTED into the sorted format P_HASH.
 *
 * All locking and logging is carried out be the caller. A user buffer can
 * optionally be passed in to save allocating a page size buffer for sorting.
 * This is allows callers to re-use the buffer pre-allocated for page splits
 * in the hash cursor. The buffer is optional since no cursor exists when in
 * the recovery or upgrade code paths.
 */
int __ham_sort_page(DBC *dbc, PAGE **tmp_buf, PAGE *page)
{
    PAGE *temp_pagep;
    db_indx_t i;

    struct db *dbp = dbc->dbp;
    DB_ASSERT(dbp->env, page->type == P_HASH_UNSORTED);

    int ret = 0;
    if (tmp_buf != NULL)
        temp_pagep = *tmp_buf;
    else if ((ret = __os_malloc(dbp->env, dbp->pgsize, &temp_pagep)) != 0)
        return ret;

    memcpy(temp_pagep, page, dbp->pgsize);

    /* Re-initialize the page. */
    page_init(page, dbp->pgsize, page->pgno, page->prev_pgno, page->next_pgno, 0, P_HASH);

    for (i = 0; i < page_get_entries(temp_pagep); i += 2)
        if ((ret = __ham_copypair(dbc, temp_pagep, i, page, NULL, 0)) != 0)
            break;

    if (tmp_buf == NULL)
        free(temp_pagep);

    return ret;
}

int __ham_del_pair(DBC *dbc, int flags, PAGE *ppg)
{
    struct db_dbt data_dbt, key_dbt;
    struct db_lsn new_lsn, *n_lsn, tmp_lsn;
    PAGE *n_pagep, *nn_pagep, *p, *p_pagep;
    db_ham_mode op;
    db_pgno_t chg_pgno, pgno, tmp_pgno;
    uint32_t data_type, key_type, order;
    int ret, t_ret;
    uint8_t *hk;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    n_pagep = p_pagep = nn_pagep = NULL;
    db_indx_t ndx = hcp->common.indx;

    if (hcp->common.page == NULL && (ret = __memp_fget(mpf, &hcp->common.pgno, dbc->thread_info, dbc->txn,
                                                DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &hcp->common.page)) != 0)
        return ret;
    p = hcp->common.page;

    /*
     * We optimize for the normal case which is when neither the key nor
     * the data are large.  In this case, we write a single log record
     * and do the delete.  If either is large, we'll call __big_delete
     * to remove the big item and then update the page to remove the
     * entry referring to the big item.
     */
    if (!flags_isset(flags, HAM_DEL_IGNORE_OFFPAGE) && HPAGE_PTYPE(H_PAIRKEY(dbp, p, ndx)) == H_OFFPAGE) {
        memcpy(&pgno, HOFFPAGE_PGNO(p_entry(dbp, p, H_KEYINDEX(ndx))), sizeof(db_pgno_t));
        ret = __db_doff(dbc, pgno);
    } else
        ret = 0;

    if (!flags_isset(flags, HAM_DEL_IGNORE_OFFPAGE) && ret == 0)
        switch (HPAGE_PTYPE(H_PAIRDATA(dbp, p, ndx))) {
        case H_OFFPAGE:
            memcpy(&pgno, HOFFPAGE_PGNO(p_entry(dbp, p, H_DATAINDEX(ndx))), sizeof(db_pgno_t));
            ret = __db_doff(dbc, pgno);
            break;
        case H_OFFDUP:
        case H_DUPLICATE:
            /*
             * If we delete a pair that is/was a duplicate, then
             * we had better clear the flag so that we update the
             * cursor appropriately.
             */
            f_clear(&hcp->flags, H_ISDUP);
            break;
        default:
            /* No-op */
            break;
        }

    if (ret)
        return ret;

    /* Now log the delete off this page. */
    if (DBC_LOGGING(dbc)) {
        hk = H_PAIRKEY(dbp, hcp->common.page, ndx);
        if ((key_type = HPAGE_PTYPE(hk)) == H_OFFPAGE) {
            key_dbt.data = hk;
            key_dbt.size = HOFFPAGE_SIZE;
        } else {
            key_dbt.data = HKEYDATA_DATA(hk);
            key_dbt.size = LEN_HKEY(dbp, hcp->common.page, dbp->pgsize, ndx);
        }
        hk = H_PAIRDATA(dbp, hcp->common.page, ndx);
        if ((data_type = HPAGE_PTYPE(hk)) == H_OFFPAGE) {
            data_dbt.data = hk;
            data_dbt.size = HOFFPAGE_SIZE;
        } else if (data_type == H_OFFDUP) {
            data_dbt.data = hk;
            data_dbt.size = HOFFDUP_SIZE;
        } else {
            data_dbt.data = HKEYDATA_DATA(hk);
            data_dbt.size = LEN_HDATA(dbp, hcp->common.page, dbp->pgsize, ndx);
        }

        if ((ret = __ham_insdel_log(dbp, dbc->txn, &new_lsn, 0, DELPAIR, page_get_pgno(p), (uint32_t)ndx,
                                    page_lsn_ref(p), OP_SET(key_type, p), &key_dbt, OP_SET(data_type, p),
                                    &data_dbt)) != 0)
            return ret;
    } else
        lsn_set_not_logged(&new_lsn);

    /* Move lsn onto page. */
    page_set_lsn(p, new_lsn);
    /* Do the delete. */
    __ham_dpair(dbp, p, ndx);

    /*
     * Mark item deleted so that we don't try to return it, and
     * so that we update the cursor correctly on the next call
     * to next.
     */
    f_set(&hcp->flags, H_DELETED);
    f_clear(&hcp->flags, H_OK);

    /* Clear any cache streaming information. */
    hcp->common.stream_start_pgno = PGNO_INVALID;

    /*
     * If we are locking, we will not maintain this, because it is
     * a hot spot.
     *
     * XXX
     * Perhaps we can retain incremental numbers and apply them later.
     */
    if (!STD_LOCKING(dbc)) {
        ret = __ham_dirty_meta(dbc, 0);
        if (ret != 0)
            return ret;
        --hcp->hdr->nelem;
    }

    /* The HAM_DEL_NO_CURSOR flag implies HAM_DEL_NO_RECLAIM. */
    if (flags_isset(flags, HAM_DEL_NO_CURSOR))
        return 0;
    /*
     * Update cursors that are on the page where the delete happened.
     */
    ret = __hamc_update(dbc, 0, DB_HAM_CURADJ_DEL, 0);
    if (ret != 0)
        return ret;

    /*
     * If we need to reclaim the page, then check if the page is empty.
     * There are two cases.  If it's empty and it's not the first page
     * in the bucket (i.e., the bucket page) then we can simply remove
     * it. If it is the first chain in the bucket, then we need to copy
     * the second page into it and remove the second page.
     * If its the only page in the bucket we leave it alone.
     */
    if (flags_isset(flags, HAM_DEL_NO_RECLAIM) || page_get_entries(p) != 0 ||
        (page_get_prev_pgno(p) == PGNO_INVALID && page_get_next_pgno(p) == PGNO_INVALID)) {
        if (page_get_entries(p) == 0)
            f_set(&hcp->flags, H_CONTRACT);
        return 0;
    }

    if (page_get_prev_pgno(p) == PGNO_INVALID) {
        /*
         * First page in chain is empty and we know that there
         * are more pages in the chain.
         */
        if ((ret = __memp_fget(mpf, page_next_pgno_ref(p), dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                               &n_pagep)) != 0)
            return ret;

        if (page_get_next_pgno(n_pagep) != PGNO_INVALID &&
            (ret = __memp_fget(mpf, page_next_pgno_ref(n_pagep), dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                               &nn_pagep)) != 0)
            goto err;

        if (DBC_LOGGING(dbc)) {
            key_dbt.data = n_pagep;
            key_dbt.size = dbp->pgsize;
            if ((ret = __ham_copypage_log(dbp, dbc->txn, &new_lsn, 0, page_get_pgno(p), page_lsn_ref(p),
                                          page_get_pgno(n_pagep), page_lsn_ref(n_pagep), page_get_next_pgno(n_pagep),
                                          nn_pagep == NULL ? NULL : page_lsn_ref(nn_pagep), &key_dbt)) != 0)
                goto err;
        } else
            lsn_set_not_logged(&new_lsn);

        /* Move lsn onto page. */
        page_set_lsn(p, new_lsn); /* Structure assignment. */
        page_set_lsn(n_pagep, new_lsn);
        if (page_get_next_pgno(n_pagep) != PGNO_INVALID)
            page_set_lsn(nn_pagep, new_lsn);

        if (nn_pagep != NULL) {
            page_set_prev_pgno(nn_pagep, page_get_pgno(p));
            ret = __memp_fput(mpf, dbc->thread_info, nn_pagep, dbc->priority);
            nn_pagep = NULL;
            if (ret != 0)
                goto err;
        }

        tmp_pgno = page_get_pgno(p);
        tmp_lsn = page_get_lsn(p);
        memcpy(p, n_pagep, dbp->pgsize);
        page_set_pgno(p, tmp_pgno);
        page_set_lsn(p, tmp_lsn);
        page_set_prev_pgno(p, PGNO_INVALID);

        /*
         * Update cursors to reflect the fact that records
         * on the second page have moved to the first page.
         */
        ret = __hamc_delpg(dbc, page_get_pgno(n_pagep), page_get_pgno(p), 0, DB_HAM_DELFIRSTPG, &order);
        if (ret != 0)
            goto err;

        /*
         * Update the cursor to reflect its new position.
         */
        hcp->common.indx = 0;
        hcp->common.pgno = page_get_pgno(p);
        hcp->order += order;

        ret = __db_free(dbc, n_pagep, 0);
        if (ret != 0) {
            n_pagep = NULL;
            goto err;
        }
    } else {
        if ((p_pagep = ppg) == NULL && (ret = __memp_fget(mpf, page_prev_pgno_ref(p), dbc->thread_info,
                                                          dbc->txn, DB_MPOOL_DIRTY, &p_pagep)) != 0)
            goto err;

        if (page_get_next_pgno(p) != PGNO_INVALID) {
            if ((ret = __memp_fget(mpf, page_next_pgno_ref(p), dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                                   &n_pagep)) != 0)
                goto err;
            n_lsn = page_lsn_ref(n_pagep);
        } else {
            n_pagep = NULL;
            n_lsn = NULL;
        }

        if (DBC_LOGGING(dbc)) {
            if ((ret = __ham_newpage_log(dbp, dbc->txn, &new_lsn, 0, DELOVFL, page_get_prev_pgno(p),
                                         page_lsn_ref(p_pagep), page_get_pgno(p), page_lsn_ref(p), page_get_next_pgno(p), n_lsn)) !=
                0)
                goto err;
        } else
            lsn_set_not_logged(&new_lsn);

        /* Move lsn onto page. */
        page_set_lsn(p_pagep, new_lsn); /* Structure assignment. */
        if (n_pagep)
            page_set_lsn(n_pagep, new_lsn);
        page_set_lsn(p, new_lsn);

        page_set_next_pgno(p_pagep, page_get_next_pgno(p));
        if (n_pagep != NULL)
            page_set_prev_pgno(n_pagep, page_get_pgno(p_pagep));

        if (page_get_next_pgno(p) == PGNO_INVALID) {
            /*
             * There is no next page; put the cursor on the
             * previous page as if we'd deleted the last item
             * on that page, with index after the last valid
             * entry.
             *
             * The deleted flag was set up above.
             */
            hcp->common.pgno = page_get_pgno(p_pagep);
            hcp->common.indx = page_get_entries(p_pagep);
            op = DB_HAM_DELLASTPG;
        } else {
            /*
             * There is a next page, so put the cursor at
             * the beginning of it.
             */
            hcp->common.pgno = page_get_next_pgno(p);
            hcp->common.indx = 0;
            op = DB_HAM_DELMIDPG;
        }

        /*
         * Since we are about to delete the cursor page and we have
         * just moved the cursor, we need to make sure that the
         * old page pointer isn't left hanging around in the cursor.
         */
        hcp->common.page = NULL;
        chg_pgno = page_get_pgno(p);
        ret = __db_free(dbc, p, 0);
        if (ppg == NULL &&
            (t_ret = __memp_fput(mpf, dbc->thread_info, p_pagep, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
        if (n_pagep != NULL &&
            (t_ret = __memp_fput(mpf, dbc->thread_info, n_pagep, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
        if (ret != 0)
            return ret;
        ret = __hamc_delpg(dbc, chg_pgno, hcp->common.pgno, hcp->common.indx, op, &order);
        if (ret != 0)
            return ret;
        hcp->order += order;
    }
    return ret;

err: /* Clean up any pages. */
    if (n_pagep != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, n_pagep, dbc->priority);
    if (nn_pagep != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, nn_pagep, dbc->priority);
    if (ppg == NULL && p_pagep != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, p_pagep, dbc->priority);
    return ret;
}

/*
 *	Given the key data indicated by the cursor, replace part/all of it
 *	according to the fields in the dbt.
 */
int __ham_replpair(DBC *dbc, struct db_dbt *dbt, uint32_t newtype)
{
    struct db_dbt old_dbt, tdata, tmp, *new_dbt;
    struct db_lsn new_lsn;
    HASH_CURSOR *hcp, *cp;
    db_indx_t orig_indx;
    db_pgno_t off_pgno, orig_pgno;
    uint32_t change;
    uint32_t dup_flag, len, memsize, newlen, oldtype, type;
    char tmp_ch;
    int beyond_eor, is_big, is_plus, ret, i, found, t_ret;
    uint8_t *beg, *dest, *end, *hk, *src;
    void *memp;

    /*
     * Most items that were already offpage (ISBIG) were handled before
     * we get in here.  So, we need only handle cases where the old
     * key is on a regular page.  That leaves us 6 cases:
     * 1. Original data onpage; new data is smaller
     * 2. Original data onpage; new data is the same size
     * 3. Original data onpage; new data is bigger, but not ISBIG,
     *    fits on page
     * 4. Original data onpage; new data is bigger, but not ISBIG,
     *    does not fit on page
     * 5. Original data onpage; New data is an off-page item.
     * 6. Original data was offpage; new item is smaller.
     * 7. Original data was offpage; new item is supplied as a partial.
     *
     * Cases 1-3 are essentially the same (and should be the common case).
     * We handle 4-6 as delete and add. 7 is generally a delete and add,
     * unless it is an append, when we extend the offpage item, and
     * update the HOFFPAGE item on the current page to have the new size
     * via a delete/add.
     */
    struct db *dbp = dbc->dbp;
    ENV *env = dbp->env;
    hcp = (HASH_CURSOR *)dbc->internal;
    DBC **carray = NULL;
    DBC *dbc_n = memp = NULL;
    found = 0;
    new_dbt = NULL;
    off_pgno = PGNO_INVALID;
    type = 0;

    /*
     * We need to compute the number of bytes that we are adding or
     * removing from the entry.  Normally, we can simply subtract
     * the number of bytes we are replacing (dbt->dlen) from the
     * number of bytes we are inserting (dbt->size).  However, if
     * we are doing a partial put off the end of a record, then this
     * formula doesn't work, because we are essentially adding
     * new bytes.
     */
    if (dbt->size > dbt->dlen) {
        change = dbt->size - dbt->dlen;
        is_plus = 1;
    } else {
        change = dbt->dlen - dbt->size;
        is_plus = 0;
    }

    hk = H_PAIRDATA(dbp, hcp->common.page, hcp->common.indx);
    oldtype = HPAGE_PTYPE(hk);
    is_big = oldtype == H_OFFPAGE;

    if (is_big) {
        memcpy(&len, HOFFPAGE_TLEN(hk), sizeof(uint32_t));
        memcpy(&off_pgno, HOFFPAGE_PGNO(hk), sizeof(db_pgno_t));
    } else
        len = LEN_HKEYDATA(dbp, hcp->common.page, dbp->pgsize, H_DATAINDEX(hcp->common.indx));

    beyond_eor = dbt->doff + dbt->dlen > len;
    if (beyond_eor) {
        /*
         * The change is beyond the end of record.  If change
         * is a positive number, we can simply add the extension
         * to it.  However, if change is negative, then we need
         * to figure out if the extension is larger than the
         * negative change.
         */
        if (is_plus)
            change += dbt->doff + dbt->dlen - len;
        else if (dbt->doff + dbt->dlen - len > change) {
            /* Extension bigger than change */
            is_plus = 1;
            change = (dbt->doff + dbt->dlen - len) - change;
        } else /* Extension is smaller than change. */
            change -= (dbt->doff + dbt->dlen - len);
    }

    newlen = (is_plus ? len + change : len - change);
    if (is_big || beyond_eor || ISBIG(hcp, newlen) ||
        (is_plus && change > p_freespace(dbp, hcp->common.page))) {
        /*
         * If we are in cases 4 or 5 then is_plus will be true.
         * If we don't have a transaction then we cannot roll back,
         * make sure there is enough room for the new page.
         */
        if (is_plus && dbc->txn == NULL && dbp->mpf->mfp->maxpgno != 0 &&
            dbp->mpf->mfp->maxpgno == dbp->mpf->mfp->last_pgno)
            return (__db_space_err(dbp));
        /*
         * Cases 4-6 -- two subcases.
         * A. This is not really a partial operation, but an overwrite.
         *    Simple del and add works.
         * B. This is a partial and we need to construct the data that
         *    we are really inserting (yuck).
         * In both cases, we need to grab the key off the page (in
         * some cases we could do this outside of this routine; for
         * cleanliness we do it here.  If you happen to be on a big
         * key, this could be a performance hit).
         */
        memset(&tmp, 0, sizeof(tmp));
        if ((ret = __db_ret(dbc, hcp->common.page, H_KEYINDEX(hcp->common.indx), &tmp, &dbc->my_rkey.data,
                            &dbc->my_rkey.ulen)) != 0)
            return ret;

        /* Preserve duplicate info. */
        dup_flag = f_isset(hcp->flags, H_ISDUP);
        /* Streaming insert. */
        if (is_big && !dup_flag && !DB_IS_PRIMARY(dbp) && f_isset(dbt->flags, DB_DBT_PARTIAL) &&
            dbt->doff == len) {
            /*
             * If the cursor has not already cached the last page
             * in the offpage chain, we need to walk the chain to
             * be sure that the page has been read.
             */
            if (hcp->common.stream_start_pgno != off_pgno || hcp->common.stream_off > dbt->doff ||
                dbt->doff > hcp->common.stream_off + p_maxspace(dbp, dbp->pgsize)) {
                memset(&tdata, 0, sizeof(struct db_dbt));
                tdata.doff = dbt->doff - 1;
                /*
                 * Set the length to 1, to force __db_goff
                 * to do the traversal.
                 */
                tdata.dlen = tdata.ulen = 1;
                tdata.data = &tmp_ch;
                tdata.flags = DB_DBT_PARTIAL | DB_DBT_USERMEM;

                /*
                 * Read to the last page.  It will be cached
                 * in the cursor.
                 */
                if ((ret = __db_goff(dbc, &tdata, len, off_pgno, NULL, NULL)) != 0)
                    return ret;
            }
            /*
             * Since this is an append, dlen is irrelevant (there
             * are no bytes to overwrite). We need the caller's
             * struct db_dbt size to end up with the total size of the item.
             * From now on, use dlen as the length of the user's
             * data that we are going to append.
             * Don't futz with the caller's struct db_dbt any more than we
             * have to in order to send back the size.
             */
            tdata = *dbt;
            tdata.dlen = dbt->size;
            tdata.size = newlen;
            new_dbt = &tdata;
            f_set(&new_dbt->flags, DB_DBT_STREAMING);
            type = H_KEYDATA;
        }

        /*
         * In cases 4-6, a delete and insert works, but we need to
         * track and update any cursors pointing to the item being
         * moved.
         */
        orig_pgno = page_get_pgno(hcp->common.page);
        orig_indx = hcp->common.indx;
        ret = __ham_get_clist(dbp, orig_pgno, orig_indx, &carray);
        if (ret != 0)
            goto err;

        if (dbt->doff == 0 && dbt->dlen == len) {
            type = (dup_flag ? H_DUPLICATE : H_KEYDATA);
            new_dbt = dbt;
        } else if (!f_isset(dbt->flags, DB_DBT_STREAMING)) { /* Case B */
            type = HPAGE_PTYPE(hk) != H_OFFPAGE ? HPAGE_PTYPE(hk) : H_KEYDATA;
            memset(&tdata, 0, sizeof(tdata));
            memsize = 0;
            if ((ret = __db_ret(dbc, hcp->common.page, H_DATAINDEX(hcp->common.indx), &tdata, &memp, &memsize)) !=
                0)
                goto err;

            /* Now shift old data around to make room for new. */
            if (is_plus) {
                ret = __os_realloc(env, tdata.size + change, &tdata.data);
                if (ret != 0)
                    return ret;
                memp = tdata.data;
                memsize = tdata.size + change;
                memset((uint8_t *)tdata.data + tdata.size, 0, change);
            }
            end = (uint8_t *)tdata.data + tdata.size;

            src = (uint8_t *)tdata.data + dbt->doff + dbt->dlen;
            if (src < end && tdata.size > dbt->doff + dbt->dlen) {
                len = tdata.size - (dbt->doff + dbt->dlen);
                if (is_plus)
                    dest = src + change;
                else
                    dest = src - change;
                memmove(dest, src, len);
            }
            memcpy((uint8_t *)tdata.data + dbt->doff, dbt->data, dbt->size);
            if (is_plus)
                tdata.size += change;
            else
                tdata.size -= change;
            new_dbt = &tdata;
        }
        if ((ret = __ham_del_pair(dbc,
                                  HAM_DEL_NO_CURSOR |
                                      (f_isset(dbt->flags, DB_DBT_STREAMING) ? HAM_DEL_IGNORE_OFFPAGE : 0),
                                  NULL)) != 0)
            goto err;
        /*
         * Save the state of the cursor after the delete, so that we
         * can adjust any cursors impacted by the delete. Don't just
         * update the cursors now, to avoid ambiguity in reversing the
         * adjustments during abort.
         */
        if ((ret = __dbc_dup(dbc, &dbc_n, DB_POSITION)) != 0)
            goto err;
        ret = __ham_add_el(dbc, &tmp, new_dbt, type);
        if (ret != 0)
            goto err;
        f_set(&hcp->flags, dup_flag);

        /*
         * If the delete/insert pair caused the item to be moved
         * to another location (which is possible for duplicate sets
         * that are moved onto another page in the bucket), then update
         * any impacted cursors.
         */
        if (((HASH_CURSOR *)dbc_n->internal)->common.pgno != hcp->common.pgno ||
            ((HASH_CURSOR *)dbc_n->internal)->common.indx != hcp->common.indx) {
            /*
             * Set any cursors pointing to items in the moved
             * duplicate set to the destination location and reset
             * the deleted flag. This can't be done earlier, since
             * the insert location is not computed until the actual
             * __ham_add_el call is made.
             */
            if (carray != NULL) {
                for (i = 0; carray[i] != NULL; i++) {
                    cp = (HASH_CURSOR *)carray[i]->internal;
                    cp->common.pgno = hcp->common.pgno;
                    cp->common.indx = hcp->common.indx;
                    f_clear(&cp->flags, H_DELETED);
                    found = 1;
                }
                /*
                 * Only log the update once, since the recovery
                 * code iterates through all open cursors and
                 * applies the change to all matching cursors.
                 */
                if (found && DBC_LOGGING(dbc) && txn_is_subtransaction(dbc->txn)) {
                    ret = __ham_chgpg_log(dbp, dbc->txn, &new_lsn, 0, DB_HAM_CHGPG, orig_pgno,
                                               hcp->common.pgno, orig_indx, hcp->common.indx);
                    if (ret != 0)
                        goto err;
                }
            }
            /*
             * Update any cursors impacted by the delete. Do this
             * after chgpg log so that recovery does not re-bump
             * cursors pointing to the deleted item.
             */
            ret = __hamc_update(dbc_n, 0, DB_HAM_CURADJ_DEL, 0);
        }

err:
        if (dbc_n != NULL && (t_ret = __dbc_close(dbc_n)) != 0 && ret == 0)
            ret = t_ret;
        if (carray != NULL)
            free(carray);
        if (memp != NULL)
            free(memp);
        return ret;
    }

    /*
     * Set up pointer into existing data. Do it before the log
     * message so we can use it inside of the log setup.
     */
    beg = HKEYDATA_DATA(H_PAIRDATA(dbp, hcp->common.page, hcp->common.indx));
    beg += dbt->doff;

    /*
     * If we are going to have to move bytes at all, figure out
     * all the parameters here.  Then log the call before moving
     * anything around.
     */
    if (DBC_LOGGING(dbc)) {
        old_dbt.data = beg;
        old_dbt.size = dbt->dlen;
        if ((ret = __ham_replace_log(dbp, dbc->txn, &new_lsn, 0, page_get_pgno(hcp->common.page),
                                     (uint32_t)H_DATAINDEX(hcp->common.indx), page_lsn_ref(hcp->common.page),
                                     (int32_t)dbt->doff, OP_SET(oldtype, hcp->common.page), &old_dbt,
                                     OP_SET(newtype, hcp->common.page), dbt)) != 0)
            return ret;
    } else
        lsn_set_not_logged(&new_lsn);

    page_set_lsn(hcp->common.page, new_lsn); /* Structure assignment. */

    __ham_onpage_replace(dbp, hcp->common.page, (uint32_t)H_DATAINDEX(hcp->common.indx), (int32_t)dbt->doff,
                         change, is_plus, dbt);

    return 0;
}

/*
 * Replace data on a page with new data, possibly growing or shrinking what's
 * there.  This is called on two different occasions. On one (from replpair)
 * we are interested in changing only the data.  On the other (from recovery)
 * we are replacing the entire data (header and all) with a new element.  In
 * the latter case, the off argument is negative.
 * pagep: the page that we're changing
 * ndx: page index of the element that is growing/shrinking.
 * off: Offset at which we are beginning the replacement.
 * change: the number of bytes (+ or -) that the element is growing/shrinking.
 * dbt: the new data that gets written at beg.
 */
void __ham_onpage_replace(struct db *dbp, PAGE *pagep, uint32_t ndx, int32_t off, uint32_t change,
    int is_plus, struct db_dbt *dbt)
{
    db_indx_t i, *inp;
    int32_t len;
    uint8_t *src, *dest;
    int zero_me;

    size_t pgsize = dbp->pgsize;
    inp = p_inp(dbp, pagep);
    if (change != 0) {
        zero_me = 0;
        src = (uint8_t *)(pagep) + page_get_hf_offset(pagep);
        if (off < 0)
            len = inp[ndx] - page_get_hf_offset(pagep);
        else if ((uint32_t)off >= LEN_HKEYDATA(dbp, pagep, pgsize, ndx)) {
            len = (int32_t)(HKEYDATA_DATA(p_entry(dbp, pagep, ndx)) +
                            LEN_HKEYDATA(dbp, pagep, pgsize, ndx) - src);
            zero_me = 1;
        } else
            len = (int32_t)((HKEYDATA_DATA(p_entry(dbp, pagep, ndx)) + off) - src);
        if (is_plus)
            dest = src - change;
        else
            dest = src + change;
        memmove(dest, src, (size_t)len);
        if (zero_me)
            memset(dest + len, 0, change);

        /* Now update the indices. */
        for (i = ndx; i < page_get_entries(pagep); i++) {
            if (is_plus)
                inp[i] -= change;
            else
                inp[i] += change;
        }
        if (is_plus)
            page_sub_hf_offset(pagep, change);
        else
            page_add_hf_offset(pagep, change);
    }
    if (off >= 0)
        memcpy(HKEYDATA_DATA(p_entry(dbp, pagep, ndx)) + off, dbt->data, dbt->size);
    else
        memcpy(p_entry(dbp, pagep, ndx), dbt->data, dbt->size);
}

/*
 *	Merge pages from one bucket to another.
 */
int __ham_merge_pages(DBC *dbc, uint32_t tobucket, uint32_t frombucket, struct db_compact *c_data)
{
    struct db_lock tlock, firstlock;
    struct db_lsn from_lsn;
    HASH_CURSOR *hcp, *cp;
    PAGE *to_pagep, *first_pagep, *from_pagep, *last_pagep, *next_pagep, *prev_pagep;
    db_pgno_t to_pgno, first_pgno, from_pgno;
    uint32_t len;
    db_indx_t dest_indx, n, num_ent;
    int check_trunc, found, i, ret;

    struct db *dbp = dbc->dbp;
    DBC **carray = NULL;
    DB_MPOOLFILE *mpf = dbp->mpf;
    hcp = (HASH_CURSOR *)dbc->internal;
    hcp->common.pgno = PGNO_INVALID;
    to_pagep = first_pagep = NULL;
    from_pagep = last_pagep = next_pagep = prev_pagep = NULL;
    from_pgno = PGNO_INVALID;
    lock_init(&tlock);
    lock_init(&firstlock);

    check_trunc = c_data == NULL ? 0 : c_data->compact_truncate != PGNO_INVALID;
    to_pgno = BUCKET_TO_PAGE(hcp, tobucket);
    ret = __db_lget(dbc, 0, to_pgno, DB_LOCK_WRITE, 0, &tlock);
    if (ret != 0)
        goto err;
    if ((ret = __memp_fget(mpf, &to_pgno, dbc->thread_info, dbc->txn,
                           DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &to_pagep)) != 0)
        goto err;

    /* Sort any unsorted pages before adding to the page. */
    if (to_pagep->type == P_HASH_UNSORTED)
        if ((ret = __ham_sort_page_cursor(dbc, to_pagep)) != 0)
            return ret;

    /* Fetch the first page of the bucket we are getting rid of. */
    from_pgno = BUCKET_TO_PAGE(hcp, frombucket);
    ret = __db_lget(dbc, 0, from_pgno, DB_LOCK_WRITE, 0, &firstlock);
    if (ret != 0)
        goto err;
next_page:
    /*
     * from_pagep is the starting point in the bucket at which records
     * are moved to the new bucket.
     */
    if (from_pagep == NULL &&
        (ret = __memp_fget(mpf, &from_pgno, dbc->thread_info, dbc->txn,
                           DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &from_pagep)) != 0)
        goto err;
    if ((ret = __ham_get_clist(dbp, from_pgno, NDX_INVALID, &carray)) != 0)
        goto err;

    hcp->common.indx = 0;
    hcp->common.pgno = from_pgno;
    hcp->common.page = from_pagep;
    num_ent = page_get_entries(from_pagep);
    for (n = 0; n < num_ent; n += 2) {
        /*
         * Figure out how many bytes we need on the from
         * page to store the key/data pair.
         */
        len = LEN_HITEM(dbp, from_pagep, dbp->pgsize, H_DATAINDEX(hcp->common.indx)) +
              LEN_HITEM(dbp, from_pagep, dbp->pgsize, H_KEYINDEX(hcp->common.indx)) +
              2 * sizeof(db_indx_t);

        /*
         * Find a page that will fit this data.  We don't go back
         * to a page, so we may leave some space if there is a big
         * variation in record size.
         */
        while (p_freespace(dbp, to_pagep) < len) {
            to_pgno = page_get_next_pgno(to_pagep);
            if (to_pgno == PGNO_INVALID) {
                next_pagep = to_pagep;
                ret = __ham_add_ovflpage(dbc, &next_pagep);
                if (ret != 0)
                    goto err;
                ret = __memp_fput(mpf, dbc->thread_info, to_pagep, dbc->priority);
                if (ret != 0)
                    goto err;
                to_pagep = next_pagep;
                next_pagep = NULL;
                if (c_data != NULL && c_data->compact_pages_free > 0)
                    c_data->compact_pages_free--;
                to_pgno = page_get_pgno(to_pagep);
            } else {
                ret = __memp_fput(mpf, dbc->thread_info, to_pagep, dbc->priority);
                if (ret != 0)
                    goto err;
                to_pagep = NULL;
                if ((ret = __memp_fget(mpf, &to_pgno, dbc->thread_info, dbc->txn,
                                       DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &to_pagep)) != 0)
                    goto err;

                /*
                 * Sort any unsorted pages before adding
                 * to the page.
                 */
                if (to_pagep->type == P_HASH_UNSORTED)
                    if ((ret = __ham_sort_page_cursor(dbc, to_pagep)) != 0)
                        goto err;
            }
        }
        dest_indx = NDX_INVALID;
        ret = __ham_copypair(dbc, from_pagep, hcp->common.indx, to_pagep, &dest_indx, 1);
        if (ret != 0)
            goto err;

        /* Update any cursors pointing at the moved item. */
        if (carray != NULL) {
            found = 0;
            for (i = 0; carray[i] != NULL; i++) {
                cp = (HASH_CURSOR *)carray[i]->internal;
                if (cp->common.pgno == from_pgno && cp->common.indx == n) {
                    cp->common.pgno = page_get_pgno(to_pagep);
                    cp->common.indx = dest_indx;
                    cp->bucket = tobucket;
                    found = 1;
                }
            }
            /*
             * Only log the update once, since the recovery
             * code iterates through all open cursors and
             * applies the change to all matching cursors.
             */
            if (found && DBC_LOGGING(dbc) && txn_is_subtransaction(dbc->txn)) {
                ret = __ham_chgpg_log(dbp, dbc->txn, &from_lsn, 0, DB_HAM_SPLIT, from_pgno,
                                           page_get_pgno(to_pagep), n, dest_indx);
                if (ret != 0)
                    goto err;
            }
        }
        /*
         * If this is the head of the bucket, delete the record.
         * Otherwise we will just free the page after the loop.
         */
        if (page_get_prev_pgno(from_pagep) == PGNO_INVALID) {
            if ((ret = __ham_del_pair(dbc, HAM_DEL_IGNORE_OFFPAGE | HAM_DEL_NO_CURSOR,
                                      from_pagep)) != 0)
                goto err;
            if (!STD_LOCKING(dbc)) {
                ret = __ham_dirty_meta(dbc, 0);
                if (ret != 0)
                    return ret;
                ++hcp->hdr->nelem;
            }
        } else
            hcp->common.indx += 2;
    }
    /*
     * If there are more pages in the bucket then we need to process them.
     * First we may remove a page that is empty.  If there is a next
     * page then save the previous one for relinking.
     */
    from_pgno = page_get_next_pgno(from_pagep);
    if (page_get_prev_pgno(from_pagep) != PGNO_INVALID) {
        if (DBC_LOGGING(dbc)) {
            if ((ret = __db_relink_log(dbp, dbc->txn, page_lsn_ref(prev_pagep), 0, page_get_pgno(from_pagep),
                                       PGNO_INVALID, page_get_pgno(prev_pagep), page_lsn_ref(prev_pagep),
                                       PGNO_INVALID, NULL)) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(prev_pagep));

        page_set_next_pgno(prev_pagep, PGNO_INVALID);

        ret = __db_free(dbc, from_pagep, 0);
        if (ret != 0) {
            from_pagep = NULL;
            goto err;
        }
        if (c_data != NULL)
            c_data->compact_pages_free++;
        ret = __memp_fput(mpf, dbc->thread_info, prev_pagep, dbc->priority);
        if (ret != 0)
            goto err;
        prev_pagep = NULL;
    } else if (from_pgno != PGNO_INVALID)
        prev_pagep = from_pagep;
    else if ((ret = __memp_fput(mpf, dbc->thread_info, from_pagep, dbc->priority)) != 0)
        goto err;

    from_pagep = NULL;
    hcp->common.page = NULL;
    if (carray != NULL)
        free(carray);
    carray = NULL;

    /*
     * The head of the bucket has been copied.  Try to figure out
     * if we should just relink the following pages or try to merge
     * them into existing pages.  This is quick and dirty: if it
     * looks like the data will fit on the current "to" page then
     * merge it, otherwise just do the linking.
     * If this was called from struct db->compact it will be better to copy
     * the data to lower numbered pages.
     */
    if (check_trunc && from_pgno > c_data->compact_truncate)
        goto next_page;

    /*
     * first_pgno will be the first page of a list that gets
     * relinked to the new bucket. last_pagep will point at the
     * last page of the linked list.
     */
    first_pgno = from_pgno;
    last_pagep = NULL;
    while (from_pgno != PGNO_INVALID) {
        if ((ret = __memp_fget(mpf, &from_pgno, dbc->thread_info, dbc->txn,
                               DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &from_pagep)) != 0)
            goto err;
        if (p_freespace(dbp, to_pagep) >
            (dbp->pgsize - page_get_hf_offset(from_pagep)) + (page_get_entries(from_pagep) * sizeof(db_indx_t)))
            break;
        if (check_trunc && from_pgno > c_data->compact_truncate)
            break;
        from_pgno = page_get_next_pgno(from_pagep);
        if (last_pagep != NULL && last_pagep != first_pagep &&
            (ret = __memp_fput(mpf, dbc->thread_info, last_pagep, dbc->priority)) != 0)
            goto err;
        last_pagep = from_pagep;
        if (first_pagep == NULL)
            first_pagep = from_pagep;
        from_pagep = NULL;
    }

    /* Link the chain of "full" pages into the "to" bucket. */
    if (first_pgno != PGNO_INVALID && first_pgno != from_pgno) {
        DB_ASSERT(dbp->env, first_pagep != NULL);
        next_pagep = NULL;
        if (page_get_next_pgno(to_pagep) != PGNO_INVALID &&
            (ret = __memp_fget(mpf, page_next_pgno_ref(to_pagep), dbc->thread_info, dbc->txn,
                               DB_MPOOL_DIRTY, &next_pagep)) != 0)
            goto err;

        if (last_pagep == NULL)
            last_pagep = first_pagep;
        DB_ASSERT(dbp->env, last_pagep != NULL);
        /*
         * At the point we have:
         *	to_pagep -- the page that we are linking to.
         *	first_pagep -- the page that is first in the list.
         *	last_pagep -- the page that is the last in the list.
         *	prev_pagep -- the page that points at first_pagep.
         *	next_pagep -- the next page after the list.
         */
        if (DBC_LOGGING(dbc)) {
            if ((ret = __db_relink_log(dbp, dbc->txn, page_lsn_ref(to_pagep), 0, page_get_next_pgno(to_pagep),
                                       first_pgno, to_pgno, page_lsn_ref(to_pagep), PGNO_INVALID, NULL)) !=
                0)
                goto err;
            if ((ret = __db_relink_log(dbp, dbc->txn, page_lsn_ref(first_pagep), 0, page_get_prev_pgno(first_pagep),
                                       to_pgno, PGNO_INVALID, NULL, first_pgno,
                                       page_lsn_ref(first_pagep))) != 0)
                goto err;
            if (next_pagep != NULL) {
                if ((ret = __db_relink_log(dbp, dbc->txn, page_lsn_ref(next_pagep), 0,
                                           page_get_prev_pgno(next_pagep), page_get_pgno(last_pagep), PGNO_INVALID,
                                           NULL, page_get_pgno(next_pagep), page_lsn_ref(next_pagep))) != 0)
                    goto err;
                if ((ret =
                         __db_relink_log(dbp, dbc->txn, page_lsn_ref(last_pagep), 0, page_get_next_pgno(last_pagep),
                                         page_get_pgno(next_pagep), page_get_pgno(last_pagep), page_lsn_ref(last_pagep),
                                         PGNO_INVALID, NULL)) != 0)
                    goto err;
            } else if (page_get_next_pgno(last_pagep) != PGNO_INVALID &&
                       (ret = __db_relink_log(dbp, dbc->txn, page_lsn_ref(last_pagep), 0,
                                              page_get_next_pgno(last_pagep), PGNO_INVALID, page_get_pgno(last_pagep),
                                              page_lsn_ref(last_pagep), PGNO_INVALID, NULL)) != 0)
                goto err;
            if (prev_pagep != NULL &&
                (ret = __db_relink_log(dbp, dbc->txn, page_lsn_ref(prev_pagep), 0, page_get_next_pgno(prev_pagep),
                                       page_get_next_pgno(last_pagep), page_get_pgno(prev_pagep), page_lsn_ref(prev_pagep),
                                       PGNO_INVALID, NULL)) != 0)
                goto err;
        } else {
            lsn_set_not_logged(page_lsn_ref(to_pagep));
            lsn_set_not_logged(page_lsn_ref(first_pagep));
            lsn_set_not_logged(page_lsn_ref(last_pagep));
            if (next_pagep != NULL)
                lsn_set_not_logged(page_lsn_ref(to_pagep));
        }
        if (prev_pagep != NULL)
            page_set_next_pgno(prev_pagep, page_get_next_pgno(last_pagep));
        page_set_next_pgno(last_pagep, page_get_next_pgno(to_pagep));
        page_set_next_pgno(to_pagep, first_pgno);
        page_set_prev_pgno(first_pagep, to_pgno);
        if (next_pagep != NULL) {
            page_set_prev_pgno(next_pagep, page_get_pgno(last_pagep));
            ret = __memp_fput(mpf, dbc->thread_info, next_pagep, dbc->priority);
            if (ret != 0)
                goto err;
            next_pagep = NULL;
        }
        if (last_pagep != first_pagep &&
            (ret = __memp_fput(mpf, dbc->thread_info, last_pagep, dbc->priority)) != 0)
            goto err;
        last_pagep = NULL;
        ret = __memp_fput(mpf, dbc->thread_info, first_pagep, dbc->priority);
        if (ret != 0)
            goto err;
        first_pagep = NULL;
    } else if (last_pagep != NULL &&
               (ret = __memp_fput(mpf, dbc->thread_info, last_pagep, dbc->priority)) != 0)
        goto err;

    if (from_pagep == NULL) {
        from_pagep = first_pagep;
        first_pagep = NULL;
    }
    if (from_pgno != PGNO_INVALID)
        goto next_page;

    if (prev_pagep != NULL &&
        (ret = __memp_fput(mpf, dbc->thread_info, prev_pagep, dbc->priority)) != 0)
        goto err;
    ret = __memp_fput(mpf, dbc->thread_info, to_pagep, dbc->priority);
    return ret;

err:
    if (last_pagep != NULL && last_pagep != first_pagep)
        (void)__memp_fput(mpf, dbc->thread_info, last_pagep, dbc->priority);
    if (first_pagep != NULL && first_pagep != from_pagep)
        (void)__memp_fput(mpf, dbc->thread_info, first_pagep, dbc->priority);
    if (next_pagep != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, next_pagep, dbc->priority);
    if (from_pagep != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, from_pagep, dbc->priority);
    if (to_pagep != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, to_pagep, dbc->priority);
    if (prev_pagep != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, prev_pagep, dbc->priority);
    hcp->common.page = NULL;
    (void)__TLPUT(dbc, tlock);
    (void)__TLPUT(dbc, firstlock);
    if (carray != NULL)
        free(carray);
    return ret;
}

int __ham_split_page(DBC *dbc, uint32_t obucket, uint32_t nbucket)
{
    DBC **carray, *tmp_dbc;
    struct db_dbt key, page_dbt;
    struct db_lock block;
    struct db_lsn new_lsn;
    HASH_CURSOR *hcp, *cp;
    PAGE **pp, *old_pagep, *temp_pagep, *new_pagep, *next_pagep;
    db_indx_t n, dest_indx;
    db_pgno_t bucket_pgno, npgno, next_pgno;
    uint32_t big_len, len;
    int found, i, ret, t_ret;

    struct db *dbp = dbc->dbp;
    carray = NULL;
    DB_MPOOLFILE *mpf = dbp->mpf;
    hcp = (HASH_CURSOR *)dbc->internal;
    temp_pagep = old_pagep = new_pagep = NULL;
    npgno = PGNO_INVALID;
    lock_init(&block);

    bucket_pgno = BUCKET_TO_PAGE(hcp, obucket);
    ret = __db_lget(dbc, 0, bucket_pgno, DB_LOCK_WRITE, 0, &block);
    if (ret != 0)
        goto err;
    if ((ret = __memp_fget(mpf, &bucket_pgno, dbc->thread_info, dbc->txn,
                           DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &old_pagep)) != 0)
        goto err;

    /* Sort any unsorted pages before doing a hash split. */
    if (old_pagep->type == P_HASH_UNSORTED)
        if ((ret = __ham_sort_page_cursor(dbc, old_pagep)) != 0)
            return ret;

    /* Properly initialize the new bucket page. */
    npgno = BUCKET_TO_PAGE(hcp, nbucket);
    if ((ret = __memp_fget(mpf, &npgno, dbc->thread_info, dbc->txn,
                           DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &new_pagep)) != 0)
        goto err;
    page_init(new_pagep, dbp->pgsize, npgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);

    temp_pagep = hcp->split_buf;
    memcpy(temp_pagep, old_pagep, dbp->pgsize);

    if (DBC_LOGGING(dbc)) {
        page_dbt.size = dbp->pgsize;
        page_dbt.data = old_pagep;
        if ((ret = __ham_splitdata_log(dbp, dbc->txn, &new_lsn, 0, SPLITOLD, page_get_pgno(old_pagep),
                                       &page_dbt, page_lsn_ref(old_pagep))) != 0)
            goto err;
    } else
        lsn_set_not_logged(&new_lsn);

    page_set_lsn(old_pagep, new_lsn); /* Structure assignment. */

    page_init(old_pagep, dbp->pgsize, page_get_pgno(old_pagep), PGNO_INVALID, PGNO_INVALID, 0, P_HASH);

    big_len = 0;
    void *big_buf = NULL;
    memset(&key, 0, sizeof(key));
    while (temp_pagep != NULL) {
        if ((ret = __ham_get_clist(dbp, page_get_pgno(temp_pagep), NDX_INVALID, &carray)) != 0)
            goto err;

        for (n = 0; n < (db_indx_t)page_get_entries(temp_pagep); n += 2) {
            if ((ret = __db_ret(dbc, temp_pagep, H_KEYINDEX(n), &key, &big_buf, &big_len)) != 0)
                goto err;

            if (__ham_call_hash(dbc, key.data, key.size) == obucket)
                pp = &old_pagep;
            else
                pp = &new_pagep;

            /*
             * Figure out how many bytes we need on the new
             * page to store the key/data pair.
             */
            len = LEN_HITEM(dbp, temp_pagep, dbp->pgsize, H_DATAINDEX(n)) +
                  LEN_HITEM(dbp, temp_pagep, dbp->pgsize, H_KEYINDEX(n)) + 2 * sizeof(db_indx_t);

            if (p_freespace(dbp, *pp) < len) {
                if (DBC_LOGGING(dbc)) {
                    page_dbt.size = dbp->pgsize;
                    page_dbt.data = *pp;
                    if ((ret = __ham_splitdata_log(dbp, dbc->txn, &new_lsn, 0, SPLITNEW, page_get_pgno(*pp),
                                                   &page_dbt, page_lsn_ref(*pp))) != 0)
                        goto err;
                } else
                    lsn_set_not_logged(&new_lsn);
                page_set_lsn(*pp, new_lsn);
                next_pagep = *pp;
                ret = __ham_add_ovflpage(dbc, &next_pagep);
                if (ret != 0)
                    goto err;
                ret = __memp_fput(mpf, dbc->thread_info, *pp, dbc->priority);
                if (ret != 0)
                    goto err;
                *pp = next_pagep;
            }

            dest_indx = NDX_INVALID;
            if ((ret = __ham_copypair(dbc, temp_pagep, H_KEYINDEX(n), *pp, &dest_indx, 0)) != 0)
                goto err;

            /*
             * Update any cursors that were pointing to items
             * shuffled because of this insert.
             * Use __hamc_update, since the cursor adjustments are
             * the same as those required for an insert. The
             * overhead of creating a cursor is worthwhile to save
             * replicating the adjustment functionality.
             * Adjusting shuffled cursors needs to be done prior to
             * adjusting any cursors that were pointing to the
             * moved item.
             * All pages in a bucket are sorted, but the items are
             * not sorted across pages within a bucket. This means
             * that splitting the first page in a bucket into two
             * new buckets won't require any cursor shuffling,
             * since all inserts will be appends. Splitting of the
             * second etc page from the initial bucket could
             * cause an item to be inserted at any location on a
             * page (since items already inserted from page 1 of
             * the initial bucket may overlap), so only adjust
             * cursors for the second etc pages within a bucket.
             */
            if (page_get_pgno(temp_pagep) != bucket_pgno) {
                if ((ret = __db_cursor_int(dbp, dbc->thread_info, dbc->txn, dbp->type, PGNO_INVALID,
                                           0, DB_LOCK_INVALIDID, &tmp_dbc)) != 0)
                    goto err;
                hcp = (HASH_CURSOR *)tmp_dbc->internal;
                hcp->common.pgno = page_get_pgno(*pp);
                hcp->common.indx = dest_indx;
                hcp->dup_off = 0;
                hcp->order = 0;
                ret = __hamc_update(tmp_dbc, len, DB_HAM_CURADJ_ADD, 0);
                if (ret != 0)
                    goto err;
                ret = __dbc_close(tmp_dbc);
                if (ret != 0)
                    goto err;
            }
            /* Update any cursors pointing at the moved item. */
            if (carray != NULL) {
                found = 0;
                for (i = 0; carray[i] != NULL; i++) {
                    cp = (HASH_CURSOR *)carray[i]->internal;
                    if (cp->common.pgno == page_get_pgno(temp_pagep) && cp->common.indx == n) {
                        cp->common.pgno = page_get_pgno(*pp);
                        cp->common.indx = dest_indx;
                        if (cp->common.pgno == page_get_pgno(old_pagep))
                            cp->bucket = obucket;
                        else
                            cp->bucket = nbucket;
                        found = 1;
                    }
                }
                /*
                 * Only log the update once, since the recovery
                 * code iterates through all open cursors and
                 * applies the change to all matching cursors.
                 */
                if (found && DBC_LOGGING(dbc) && txn_is_subtransaction(dbc->txn)) {
                    ret = __ham_chgpg_log(dbp, dbc->txn, &new_lsn, 0, DB_HAM_SPLIT,
                                               page_get_pgno(temp_pagep), page_get_pgno(*pp), n, dest_indx);
                    if (ret != 0)
                        goto err;
                }
            }
        }
        next_pgno = page_get_next_pgno(temp_pagep);

        /* Clear temp_page; if it's a link overflow page, free it. */
        if (page_get_pgno(temp_pagep) != bucket_pgno && (ret = __db_free(dbc, temp_pagep, 0)) != 0) {
            temp_pagep = NULL;
            goto err;
        }

        if (next_pgno == PGNO_INVALID)
            temp_pagep = NULL;
        else if ((ret = __memp_fget(mpf, &next_pgno, dbc->thread_info, dbc->txn,
                                    DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &temp_pagep)) != 0)
            goto err;

        if (temp_pagep != NULL) {
            if (DBC_LOGGING(dbc)) {
                page_dbt.size = dbp->pgsize;
                page_dbt.data = temp_pagep;
                if ((ret = __ham_splitdata_log(dbp, dbc->txn, &new_lsn, 0, SPLITOLD,
                                               page_get_pgno(temp_pagep), &page_dbt, page_lsn_ref(temp_pagep))) != 0)
                    goto err;
            } else
                lsn_set_not_logged(&new_lsn);
            page_set_lsn(temp_pagep, new_lsn);
        }

        if (carray != NULL) /* We never knew its size. */
            free(carray);
        carray = NULL;
    }
    if (big_buf != NULL)
        free(big_buf);

    /*
     * If the original bucket spanned multiple pages, then we've got
     * a pointer to a page that used to be on the bucket chain.  It
     * should be deleted.
     */
    if (temp_pagep != NULL && page_get_pgno(temp_pagep) != bucket_pgno &&
        (ret = __db_free(dbc, temp_pagep, 0)) != 0) {
        temp_pagep = NULL;
        goto err;
    }

    /*
     * Write new buckets out.
     */
    if (DBC_LOGGING(dbc)) {
        page_dbt.size = dbp->pgsize;
        page_dbt.data = old_pagep;
        if ((ret = __ham_splitdata_log(dbp, dbc->txn, &new_lsn, 0, SPLITNEW, page_get_pgno(old_pagep),
                                       &page_dbt, page_lsn_ref(old_pagep))) != 0)
            goto err;
        page_set_lsn(old_pagep, new_lsn);

        page_dbt.data = new_pagep;
        if ((ret = __ham_splitdata_log(dbp, dbc->txn, &new_lsn, 0, SPLITNEW, page_get_pgno(new_pagep),
                                       &page_dbt, page_lsn_ref(new_pagep))) != 0)
            goto err;
        page_set_lsn(new_pagep, new_lsn);
    } else {
        lsn_set_not_logged(page_lsn_ref(old_pagep));
        lsn_set_not_logged(page_lsn_ref(new_pagep));
    }

    ret = __memp_fput(mpf, dbc->thread_info, old_pagep, dbc->priority);
    if ((t_ret = __memp_fput(mpf, dbc->thread_info, new_pagep, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;

    if (0) {
err:
        if (old_pagep != NULL)
            (void)__memp_fput(mpf, dbc->thread_info, old_pagep, dbc->priority);
        if (new_pagep != NULL) {
            page_init(new_pagep, dbp->pgsize, npgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
            (void)__memp_fput(mpf, dbc->thread_info, new_pagep, dbc->priority);
        }
        if (temp_pagep != NULL && page_get_pgno(temp_pagep) != bucket_pgno)
            (void)__memp_fput(mpf, dbc->thread_info, temp_pagep, dbc->priority);
    }
    if ((t_ret = __TLPUT(dbc, block)) != 0 && ret == 0)
        ret = t_ret;
    if (carray != NULL) /* We never knew its size. */
        free(carray);
    return ret;
}

/*
 * Add the given pair to the page.  The page in question may already be
 * held (i.e. it was already gotten).  If it is, then the page is passed
 * in via the pagep parameter.  On return, pagep will contain the page
 * to which we just added something.  This allows us to link overflow
 * pages and return the new page having correctly put the last page.
 */
int __ham_add_el(DBC *dbc, const struct db_dbt *key, const struct db_dbt *val, uint32_t type)
{
    const struct db_dbt *pkey, *pdata;
    struct db_dbt key_dbt, data_dbt;
    struct db_lsn new_lsn;
    HOFFPAGE doff, koff;
    PAGE *new_pagep;
    db_pgno_t next_pgno, pgno;
    uint32_t data_size, data_type, key_size, key_type;
    uint32_t pages, pagespace, pairsize;
    int do_expand, is_keybig, is_databig, match, ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    do_expand = 0;

    pgno = hcp->seek_found_page != PGNO_INVALID ? hcp->seek_found_page : hcp->common.pgno;
    if (hcp->common.page == NULL && (ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn,
                                                DB_MPOOL_CREATE, &hcp->common.page)) != 0)
        return ret;

    key_size = HKEYDATA_PSIZE(key->size);
    data_size = HKEYDATA_PSIZE(val->size);
    is_keybig = ISBIG(hcp, key->size);
    is_databig = ISBIG(hcp, val->size);
    if (is_keybig)
        key_size = HOFFPAGE_PSIZE;
    if (is_databig)
        data_size = HOFFPAGE_PSIZE;

    pairsize = key_size + data_size;

    /* Advance to first page in chain with room for item. */
    while (H_NUMPAIRS(hcp->common.page) && page_get_next_pgno(hcp->common.page) != PGNO_INVALID) {
        /*
         * This may not be the end of the chain, but the pair may fit
         * anyway.  Check if it's a bigpair that fits or a regular
         * pair that fits.
         */
        if (p_freespace(dbp, hcp->common.page) >= pairsize)
            break;
        next_pgno = page_get_next_pgno(hcp->common.page);
        ret = __ham_next_cpage(dbc, next_pgno);
        if (ret != 0)
            return ret;
    }

    /*
     * Check if we need to allocate a new page.
     */
    if (p_freespace(dbp, hcp->common.page) < pairsize) {
        do_expand = 1;
        ret = __memp_dirty(mpf, &hcp->common.page, dbc->thread_info, dbc->txn, dbc->priority, 0);
        if (ret !=
            0)
            return ret;
        new_pagep = hcp->common.page;
        ret = __ham_add_ovflpage(dbc, &new_pagep);
        if (ret != 0)
            return ret;
        ret = __memp_fput(mpf, dbc->thread_info, hcp->common.page, dbc->priority);
        if (ret != 0) {
            (void)__memp_fput(mpf, dbc->thread_info, new_pagep, dbc->priority);
            return ret;
        }
        hcp->common.page = new_pagep;
        hcp->common.pgno = page_get_pgno(hcp->common.page);
    }

    /*
     * If we don't have a transaction then make sure we will not
     * run out of file space before updating the key or data.
     */
    if (dbc->txn == NULL && dbp->mpf->mfp->maxpgno != 0 && (is_keybig || is_databig)) {
        pagespace = p_maxspace(dbp, dbp->pgsize);
        pages = 0;
        if (is_databig)
            pages = ((data_size - 1) / pagespace) + 1;
        if (is_keybig) {
            pages += ((key->size - 1) / pagespace) + 1;
            if (pages > (dbp->mpf->mfp->maxpgno - dbp->mpf->mfp->last_pgno))
                return (__db_space_err(dbp));
        }
    }

    ret = __memp_dirty(mpf, &hcp->common.page, dbc->thread_info, dbc->txn, dbc->priority, 0);
    if (ret != 0)
        return ret;

    /*
     * Update cursor.
     */
    hcp->common.indx = hcp->seek_found_indx;
    f_clear(&hcp->flags, H_DELETED);
    if (is_keybig) {
        koff.type = H_OFFPAGE;
        UMRW_SET(koff.unused[0]);
        UMRW_SET(koff.unused[1]);
        UMRW_SET(koff.unused[2]);
        ret = __db_poff(dbc, key, &koff.pgno);
        if (ret != 0)
            return ret;
        koff.tlen = key->size;
        key_dbt.data = &koff;
        key_dbt.size = sizeof(koff);
        pkey = &key_dbt;
        key_type = H_OFFPAGE;
    } else {
        pkey = key;
        key_type = H_KEYDATA;
    }

    if (is_databig) {
        doff.type = H_OFFPAGE;
        UMRW_SET(doff.unused[0]);
        UMRW_SET(doff.unused[1]);
        UMRW_SET(doff.unused[2]);
        ret = __db_poff(dbc, val, &doff.pgno);
        if (ret != 0)
            return ret;
        doff.tlen = val->size;
        data_dbt.data = &doff;
        data_dbt.size = sizeof(doff);
        pdata = &data_dbt;
        data_type = H_OFFPAGE;
    } else {
        pdata = val;
        data_type = type;
    }

    /* Sort any unsorted pages before doing the insert. */
    if (((PAGE *)hcp->common.page)->type == P_HASH_UNSORTED)
        if ((ret = __ham_sort_page_cursor(dbc, hcp->common.page)) != 0)
            return ret;

    /*
     * If inserting on the page found initially, then use the saved index.
     * If inserting on a different page resolve the index now so it can be
     * logged.
     * The page might be different, if P_FREESPACE constraint failed (due
     * to a partial put that increases the data size).
     */
    if (page_get_pgno(hcp->common.page) != hcp->seek_found_page) {
        ret = __ham_getindex(dbc, hcp->common.page, pkey, key_type, &match, &hcp->seek_found_indx);
        if (ret !=
            0)
            return ret;
        hcp->seek_found_page = page_get_pgno(hcp->common.page);

        DB_ASSERT(dbp->env, hcp->seek_found_indx <= page_get_entries(hcp->common.page));
    }

    if (DBC_LOGGING(dbc)) {
        if ((ret = __ham_insdel_log(dbp, dbc->txn, &new_lsn, 0, PUTPAIR, page_get_pgno(hcp->common.page),
                                    (uint32_t)hcp->seek_found_indx, page_lsn_ref(hcp->common.page),
                                    OP_SET(key_type, hcp->common.page), pkey, OP_SET(data_type, hcp->common.page),
                                    pdata)) != 0)
            return ret;
    } else
        lsn_set_not_logged(&new_lsn);

    /* Move lsn onto page. */
    page_set_lsn(hcp->common.page, new_lsn); /* Structure assignment. */

    ret = __ham_insertpair(dbc, hcp->common.page, &hcp->seek_found_indx, pkey, pdata, key_type,
                                data_type);
    if (ret != 0)
        return ret;

    /*
     * Adjust any cursors that were pointing at items whose indices were
     * shuffled due to the insert.
     */
    ret = __hamc_update(dbc, pairsize, DB_HAM_CURADJ_ADD, 0);
    if (ret != 0)
        return ret;

    /*
     * For splits, we are going to update item_info's page number
     * field, so that we can easily return to the same page the
     * next time we come in here.  For other operations, this doesn't
     * matter, since this is the last thing that happens before we return
     * to the user program.
     */
    hcp->common.pgno = page_get_pgno(hcp->common.page);
    /*
     * When moving an item from one page in a bucket to another, due to an
     * expanding on page duplicate set, or a partial put that increases the
     * size of an item. The destination index needs to be saved so that the
     * __ham_replpair code can update any cursors impacted by the move. For
     * other operations, this does not matter, since this is the last thing
     * that happens before we return to the user program.
     */
    hcp->common.indx = hcp->seek_found_indx;

    /*
     * XXX
     * Maybe keep incremental numbers here.
     */
    if (!STD_LOCKING(dbc)) {
        ret = __ham_dirty_meta(dbc, 0);
        if (ret != 0)
            return ret;
        hcp->hdr->nelem++;
    }

    if (do_expand ||
        (hcp->hdr->ffactor != 0 && (uint32_t)H_NUMPAIRS(hcp->common.page) > hcp->hdr->ffactor))
        f_set(&hcp->flags, H_EXPAND);
#ifdef HAVE_DST
    /*
     * BUGGIFY hash.expand_early: expand the hash table (split a bucket)
     * sooner than the fill factor requires, to stress the bucket-split
     * path (which normally fires only when a bucket exceeds ffactor).
     * Legal-but-pessimal: __ham_expand_table is safe to run at any time
     * (it just adds a bucket and rehashes; it even ignores ENOSPC for a
     * non-txn cursor), so forcing it early changes only the table shape
     * and timing, never a lookup result.
     */
    if (DB_BUGGIFY(BUGGIFY_HASH_EXPAND_EARLY))
        f_set(&hcp->flags, H_EXPAND);
#endif
    return 0;
}

/*
 * Special insert pair call -- copies a key/data pair from one page to
 * another.  Works for all types of hash entries (H_OFFPAGE, H_KEYDATA,
 * H_DUPLICATE, H_OFFDUP).  Since we log splits at a high level, we
 * do not need to log them here.
 *
 * dest_indx is an optional parameter, it serves several purposes:
 * * ignored if NULL
 * * Used as an insert index if non-null and not NDX_INVALID
 * * Populated with the insert index if non-null and NDX_INVALID
 */
int __ham_copypair(DBC *dbc, PAGE *src_page, uint32_t src_ndx, PAGE *dest_page,
    db_indx_t *dest_indx, int log)
{
    struct db_dbt tkey, tdata;
    db_indx_t kindx, dindx, dest;
    int match, ret;

    struct db *dbp = dbc->dbp;
    ret = 0;
    memset(&tkey, 0, sizeof(tkey));
    memset(&tdata, 0, sizeof(tdata));

    uint32_t ktype = HPAGE_TYPE(dbp, src_page, H_KEYINDEX(src_ndx));
    uint32_t dtype = HPAGE_TYPE(dbp, src_page, H_DATAINDEX(src_ndx));
    kindx = H_KEYINDEX(src_ndx);
    dindx = H_DATAINDEX(src_ndx);
    if (ktype == H_OFFPAGE) {
        tkey.data = p_entry(dbp, src_page, kindx);
        tkey.size = LEN_HITEM(dbp, src_page, dbp->pgsize, kindx);
    } else {
        tkey.data = HKEYDATA_DATA(p_entry(dbp, src_page, kindx));
        tkey.size = LEN_HKEYDATA(dbp, src_page, dbp->pgsize, kindx);
    }
    if (dtype == H_OFFPAGE || dtype == H_OFFDUP) {
        tdata.data = p_entry(dbp, src_page, dindx);
        tdata.size = LEN_HITEM(dbp, src_page, dbp->pgsize, dindx);
    } else {
        tdata.data = HKEYDATA_DATA(p_entry(dbp, src_page, dindx));
        tdata.size = LEN_HKEYDATA(dbp, src_page, dbp->pgsize, dindx);
    }
    if (dest_indx != NULL)
        dest = *dest_indx;
    else
        dest = NDX_INVALID;
    if (dest == NDX_INVALID) {
        ret = __ham_getindex(dbc, dest_page, &tkey, ktype, &match, &dest);
        if (ret != 0)
            return ret;
        /* It is an error to insert a duplicate key */
        DB_ASSERT(dbp->env, match != 0);
    }

    if (log == 1) {
        if (DBC_LOGGING(dbc)) {
            if ((ret = __ham_insdel_log(dbp, dbc->txn, page_lsn_ref(dest_page), 0, PUTPAIR, page_get_pgno(dest_page),
                                        (uint32_t)dest, page_lsn_ref(dest_page), OP_SET(ktype, dest_page),
                                        &tkey, OP_SET(dtype, dest_page), &tdata)) != 0)
                return ret;
        } else
            lsn_set_not_logged(page_lsn_ref(dest_page));
    }

    ret = __ham_insertpair(dbc, dest_page, &dest, &tkey, &tdata, ktype, dtype);
    if (ret != 0)
        return ret;

    DB_ASSERT(dbp->env,
              dtype != H_DUPLICATE || HPAGE_TYPE(dbp, dest_page, H_DATAINDEX(dest)) == dtype);

    if (dest_indx != NULL)
        *dest_indx = dest;

    return ret;
}

/*
 * Returns:
 *	0 on success: pp points to new page; !0 on error, pp not valid.
 */
int __ham_add_ovflpage(DBC *dbc, PAGE **pp)
{
    struct db_lsn new_lsn;
    PAGE *new_pagep, *pagep;
    int ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    pagep = *pp;
    *pp = NULL;

    DB_ASSERT(dbp->env, IS_DIRTY(pagep));

    if ((ret = __db_new(dbc, P_HASH, NULL, &new_pagep)) != 0)
        return ret;

    if (DBC_LOGGING(dbc)) {
        if ((ret = __ham_newpage_log(dbp, dbc->txn, &new_lsn, 0, PUTOVFL, page_get_pgno(pagep), page_lsn_ref(pagep),
                                     page_get_pgno(new_pagep), page_lsn_ref(new_pagep), PGNO_INVALID, NULL)) != 0) {
            (void)__memp_fput(mpf, dbc->thread_info, new_pagep, dbc->priority);
            return ret;
        }
    } else
        lsn_set_not_logged(&new_lsn);

    /* Move lsn onto page. */
    page_set_lsn(pagep, page_set_lsn(new_pagep, new_lsn));
    page_set_next_pgno(pagep, page_get_pgno(new_pagep));

    page_set_prev_pgno(new_pagep, page_get_pgno(pagep));

    *pp = new_pagep;
    return 0;
}

int __ham_get_cpage(DBC *dbc, db_lockmode_t mode)
{
    struct db_lock tmp_lock;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    int ret = 0;

    /*
     * There are four cases with respect to buckets and locks.
     * 1. If there is no lock held, then if we are locking, we should
     *    get the lock.
     * 2. If there is a lock held, it's for the current bucket, and it's
     *    for the right mode, we don't need to do anything.
     * 3. If there is a lock held for the current bucket but it's not
     *    strong enough, we need to upgrade.
     * 4. If there is a lock, but it's for a different bucket, then we need
     *    to release the existing lock and get a new lock.
     */
    lock_init(&tmp_lock);
    if (STD_LOCKING(dbc)) {
        if (hcp->lbucket != hcp->bucket) { /* Case 4 */
            if ((ret = __TLPUT(dbc, hcp->common.lock)) != 0)
                return ret;
            lock_init(&hcp->common.lock);
            hcp->common.stream_start_pgno = PGNO_INVALID;
        }

        /*
         * See if we have the right lock.  If we are doing
         * dirty reads we assume the write lock has been downgraded.
         */
        if ((lock_isset(&hcp->common.lock) &&
             ((hcp->common.lock_mode == DB_LOCK_READ || f_isset(dbp->flags, DB_AM_READ_UNCOMMITTED)) &&
              mode == DB_LOCK_WRITE))) {
            /* Case 3. */
            tmp_lock = hcp->common.lock;
            lock_init(&hcp->common.lock);
        }

        /* Acquire the lock. */
        if (!lock_isset(&hcp->common.lock))
            /* Cases 1, 3, and 4. */
            if ((ret = __ham_lock_bucket(dbc, mode)) != 0)
                return ret;

        if (ret == 0) {
            hcp->common.lock_mode = mode;
            hcp->lbucket = hcp->bucket;
            /* Case 3: release the original lock. */
            if ((ret = __ENV_LPUT(dbp->env, tmp_lock)) != 0)
                return ret;
        } else if (lock_isset(&tmp_lock))
            hcp->common.lock = tmp_lock;
    }

    if (ret == 0 && hcp->common.page == NULL) {
        if (hcp->common.pgno == PGNO_INVALID)
            hcp->common.pgno = BUCKET_TO_PAGE(hcp, hcp->bucket);
        if ((ret = __memp_fget(mpf, &hcp->common.pgno, dbc->thread_info, dbc->txn,
                               (mode == DB_LOCK_WRITE ? DB_MPOOL_DIRTY : 0) | DB_MPOOL_CREATE,
                               &hcp->common.page)) != 0)
            return ret;
    }
    return 0;
}

/*
 * Get a new page at the cursor, putting the last page if necessary.
 * If the flag is set to H_ISDUP, then we are talking about the
 * duplicate page, not the main page.
 */
int __ham_next_cpage(DBC *dbc, db_pgno_t pgno)
{
    PAGE *p;
    int ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;

    if (hcp->common.page != NULL &&
        (ret = __memp_fput(mpf, dbc->thread_info, hcp->common.page, dbc->priority)) != 0)
        return ret;
    hcp->common.stream_start_pgno = PGNO_INVALID;
    hcp->common.page = NULL;

    if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_CREATE, &p)) != 0)
        return ret;

    hcp->common.page = p;
    hcp->common.pgno = pgno;
    hcp->common.indx = 0;

    return 0;
}

/*
 *	Get the lock on a particular bucket.
 */
int __ham_lock_bucket(DBC *dbc, db_lockmode_t mode)
{
    int gotmeta, ret;

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    gotmeta = hcp->hdr == NULL ? 1 : 0;
    if (gotmeta)
        if ((ret = __ham_get_meta(dbc)) != 0)
            return ret;
    db_pgno_t pgno = BUCKET_TO_PAGE(hcp, hcp->bucket);
    if (gotmeta)
        if ((ret = __ham_release_meta(dbc)) != 0)
            return ret;

    ret = __db_lget(dbc, 0, pgno, mode, 0, &hcp->common.lock);

    hcp->common.lock_mode = mode;
    return ret;
}

/*
 *	Delete a pair on a page, paying no attention to what the pair
 *	represents.  The caller is responsible for freeing up duplicates
 *	or offpage entries that might be referenced by this pair.
 *
 *	Recovery assumes that this may be called without the metadata
 *	page pinned.
 */
void __ham_dpair(struct db *dbp, PAGE *p, uint32_t indx)
{
    db_indx_t delta, n, *inp;
    uint8_t *dest, *src;

    inp = p_inp(dbp, p);
    /*
     * Compute "delta", the amount we have to shift all of the
     * offsets.  To find the delta, we just need to calculate
     * the size of the pair of elements we are removing.
     */
    delta = H_PAIRSIZE(dbp, p, dbp->pgsize, indx);

    /*
     * The hard case: we want to remove something other than
     * the last item on the page.  We need to shift data and
     * offsets down.
     */
    if ((db_indx_t)indx != page_get_entries(p) - 2) {
        /*
         * Move the data: src is the first occupied byte on
         * the page. (Length is delta.)
         */
        src = (uint8_t *)p + page_get_hf_offset(p);

        /*
         * Destination is delta bytes beyond src.  This might
         * be an overlapping copy, so we have to use memmove.
         */
        dest = src + delta;
        memmove(dest, src, inp[H_DATAINDEX(indx)] - page_get_hf_offset(p));
    }

    /* Adjust page metadata. */
    page_set_hf_offset(p, page_get_hf_offset(p) + delta);
    page_set_entries(p, page_get_entries(p) - 2);

    /* Adjust the offsets. */
    for (n = (db_indx_t)indx; n < (db_indx_t)(page_get_entries(p)); n++)
        inp[n] = inp[n + 2] + delta;
}

static int __hamc_delpg_getorder(DBC *cp, DBC *my_dbc, uint32_t *orderp, db_pgno_t new_pgno,
    uint32_t indx, void *args __attribute__((unused)))
{

    if (cp == my_dbc || cp->dbtype != DB_HASH)
        return 0;
    HASH_CURSOR *hcp = (HASH_CURSOR *)cp->internal;
    if (hcp->common.pgno == new_pgno && !MVCC_SKIP_CURADJ(cp, new_pgno)) {
        if (hcp->common.indx == indx && f_isset(hcp->flags, H_DELETED) && hcp->order > *orderp)
            *orderp = hcp->order;
    }
    return 0;
}

struct __hamc_delpg_setorder_args {
    db_pgno_t new_pgno;
    uint32_t order;
    db_ham_mode op;
    DB_TXN *my_txn;
};

static int __hamc_delpg_setorder(DBC *cp, DBC *my_dbc, uint32_t *foundp, db_pgno_t old_pgno,
    uint32_t indx, void *vargs)
{

    if (cp == my_dbc || cp->dbtype != DB_HASH)
        return 0;

    HASH_CURSOR *hcp = (HASH_CURSOR *)cp->internal;
    struct __hamc_delpg_setorder_args *args = vargs;

    if (hcp->common.pgno == old_pgno && !MVCC_SKIP_CURADJ(cp, old_pgno)) {
        switch (args->op) {
        case DB_HAM_DELFIRSTPG:
            /*
             * We're moving all items,
             * regardless of index.
             */
            hcp->common.pgno = args->new_pgno;

            /*
             * But we have to be careful of
             * the order values.
             */
            if (hcp->common.indx == indx)
                hcp->order += args->order;
            break;
        case DB_HAM_DELMIDPG:
            hcp->common.pgno = args->new_pgno;
            DB_ASSERT(cp->dbp->env, hcp->common.indx == 0 && f_isset(hcp->flags, H_DELETED));
            hcp->order += args->order;
            break;
        case DB_HAM_DELLASTPG:
            hcp->common.pgno = args->new_pgno;
            DB_ASSERT(cp->dbp->env, hcp->common.indx == 0 && f_isset(hcp->flags, H_DELETED));
            hcp->common.indx = indx;
            hcp->order += args->order;
            break;
        default:
            return (__db_unknown_path(cp->dbp->env, "__hamc_delpg"));
        }
        if (args->my_txn != NULL && cp->txn != args->my_txn)
            *foundp = 1;
    }
    return 0;
}

/*
 * Adjust the cursors after we've emptied a page in a bucket, taking
 * care that when we move cursors pointing to deleted items, their
 * orders don't collide with the orders of cursors on the page we move
 * them to (since after this function is called, cursors with the same
 * index on the two pages will be otherwise indistinguishable--they'll
 * all have pgno new_pgno).  There are three cases:
 *
 *	1) The emptied page is the first page in the bucket.  In this
 *	case, we've copied all the items from the second page into the
 *	first page, so the first page is new_pgno and the second page is
 *	old_pgno.  new_pgno is empty, but can have deleted cursors
 *	pointing at indx 0, so we need to be careful of the orders
 *	there.  This is DB_HAM_DELFIRSTPG.
 *
 *	2) The page is somewhere in the middle of a bucket.  Our caller
 *	can just delete such a page, so it's old_pgno.  old_pgno is
 *	empty, but may have deleted cursors pointing at indx 0, so we
 *	need to be careful of indx 0 when we move those cursors to
 *	new_pgno.  This is DB_HAM_DELMIDPG.
 *
 *	3) The page is the last in a bucket.  Again the empty page is
 *	old_pgno, and again it should only have cursors that are deleted
 *	and at indx == 0.  This time, though, there's no next page to
 *	move them to, so we set them to indx == num_ent on the previous
 *	page--and indx == num_ent is the index whose cursors we need to
 *	be careful of.  This is DB_HAM_DELLASTPG.
 */
static int __hamc_delpg(DBC *dbc, db_pgno_t old_pgno, db_pgno_t new_pgno, uint32_t num_ent,
    db_ham_mode op, uint32_t *orderp)
{
    struct db_lsn lsn;
    int ret;
    uint32_t found;
    struct __hamc_delpg_setorder_args args;

    /* Which is the worrisome index? */
    db_indx_t indx = (op == DB_HAM_DELLASTPG) ? num_ent : 0;

    struct db *dbp = dbc->dbp;

    /*
     * Find the highest order of any cursor our movement
     * may collide with.
     */
    if ((ret = __db_walk_cursors(dbp, dbc, __hamc_delpg_getorder, &args.order, new_pgno, indx,
                                 NULL)) != 0)
        return ret;
    args.order++;

    args.my_txn = txn_is_subtransaction(dbc->txn) ? dbc->txn : NULL;
    args.op = op;
    args.new_pgno = new_pgno;
    ret = __db_walk_cursors(dbp, dbc, __hamc_delpg_setorder, &found, old_pgno, indx, &args);
    if (ret !=
        0)
        return ret;

    if (found != 0 && DBC_LOGGING(dbc)) {
        ret = __ham_chgpg_log(dbp, args.my_txn, &lsn, 0, op, old_pgno, new_pgno, indx,
                                   args.order);
        if (ret != 0)
            return ret;
    }
    *orderp = args.order;
    return 0;
}
