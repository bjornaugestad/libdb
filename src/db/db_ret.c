#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stddef.h>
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
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/heap.h"

/*
 *	Bounds-check the on-page leaf item at (h, indx) against the page size
 *	before __db_ret dereferences its length/offset fields.
 *
 *	The page comes from an untrusted file: a corrupt inp[] offset or item
 *	length field must not be trusted, or a copy-out (__db_retcopy /
 *	__db_goff) reads past the end of the page (a heap OOB read).  This is
 *	the lean, silent, hot-path mirror of __db_vrfy_inpitem (db_vrfy.c) --
 *	it gates every access-method cursor return that routes through
 *	__db_ret (btree, hash, heap), so all of them are covered in one place.
 *
 *	Returns 0 if the item is safe to read; DB_PAGE_NOTFOUND otherwise.
 */
static int __db_ret_okitem(struct db *dbp, PAGE *h, uint32_t indx)
{
    BKEYDATA *bk;
    HEAPHDR *hdr;
    db_indx_t *inp, off, prev;

    size_t pgsize = dbp->pgsize;
    inp = p_inp(dbp, h);

    /*
     * Heap pages use the inp[] array as an offset table with different
     * semantics from btree/hash: valid slot indexes run up to
     * HEAP_HIGHINDX (which can exceed NUM_ENT because deleted slots leave
     * holes), and a deleted/empty slot has offset 0.  Validate heap here
     * and return -- the generic NUM_ENT / offset-lower-bound checks below
     * assume btree/hash inp[] layout and would wrongly reject legal heap
     * indexes and offsets.
     */
    if (page_get_type(h) == P_HEAP) {
        if (indx > HEAP_HIGHINDX(h))
            return DB_PAGE_NOTFOUND;
        off = inp[indx];
        /*
         * A zero offset is an empty/deleted slot -- nothing to copy out;
         * report "no such item" rather than corruption.  A non-zero
         * offset must leave room for the heap record header on-page.
         */
        if (off == 0 || (size_t)off + sizeof(HEAPHDR) > pgsize)
            return DB_PAGE_NOTFOUND;
        hdr = (HEAPHDR *)((uint8_t *)h + off);
        /* Split records are copied out separately; skip the size check. */
        if (!f_isset(hdr->flags, (HEAP_RECSPLIT | HEAP_RECFIRST)) &&
            (size_t)off + sizeof(HEAPHDR) + hdr->size > pgsize)
            return DB_PAGE_NOTFOUND;
        return 0;
    }

    /* The index must be one of the entries the page claims to hold. */
    if (indx >= page_get_entries(h))
        return DB_PAGE_NOTFOUND;

    /*
     * The item offset must fall after the inp[] array (which grows down
     * from the header) and strictly before the end of the page.
     */
    off = inp[indx];
    if ((size_t)((uint8_t *)(inp + indx + 1) - (uint8_t *)h) > pgsize)
        return DB_PAGE_NOTFOUND;
    if ((size_t)off < (size_t)((uint8_t *)(inp + page_get_entries(h)) - (uint8_t *)h) ||
        (size_t)off >= pgsize)
        return DB_PAGE_NOTFOUND;

    switch (page_get_type(h)) {
    case P_HASH_UNSORTED:
    case P_HASH:
        /*
         * The one-byte type selector must be on-page, and the item
         * length is derived as (prev_off - off) via LEN_HITEM, where
         * prev_off is pgsize for indx 0 else inp[indx-1].  Guard the
         * subtraction against underflow (prev_off <= off) and against
         * a prev_off that itself runs past the page.
         */
        if ((size_t)off + 1 > pgsize)
            return DB_PAGE_NOTFOUND;
        prev = indx == 0 ? (db_indx_t)pgsize : inp[indx - 1];
        if ((size_t)prev > pgsize || off >= prev)
            return DB_PAGE_NOTFOUND;
        if (HPAGE_PTYPE((uint8_t *)h + off) == H_OFFPAGE && (size_t)off + HOFFPAGE_SIZE > pgsize)
            return DB_PAGE_NOTFOUND;
        /* On-page H_KEYDATA/H_DUPLICATE: item must hold its header. */
        if (HPAGE_PTYPE((uint8_t *)h + off) != H_OFFPAGE &&
            (size_t)(prev - off) < HKEYDATA_SIZE(0))
            return DB_PAGE_NOTFOUND;
        break;
    case P_LBTREE:
    case P_LDUP:
    case P_LRECNO:
        /* The BKEYDATA/BOVERFLOW header (len,type) must be on-page. */
        if ((size_t)off + SSZA(BKEYDATA, data) > pgsize)
            return DB_PAGE_NOTFOUND;
        bk = get_bkeydata(dbp, h, indx);
        if (b_type(bk->type) == B_OVERFLOW || b_type(bk->type) == B_DUPLICATE) {
            if ((size_t)off + BOVERFLOW_SIZE > pgsize)
                return DB_PAGE_NOTFOUND;
        } else if (b_type(bk->type) == B_KEYDATA) {
            /* data[bk->len] must not run past the page end. */
            if ((size_t)off + SSZA(BKEYDATA, data) + bk->len > pgsize)
                return DB_PAGE_NOTFOUND;
        } else
            return DB_PAGE_NOTFOUND;
        break;
    default:
        break;
    }
    return 0;
}

/*
 *	Build return struct db_dbt.
 */
int __db_ret(DBC *dbc, PAGE *h, uint32_t indx, struct db_dbt *dbt, void **memp, uint32_t *memsize)
{
    BKEYDATA *bk;
    BOVERFLOW *bo;
    HEAPHDR *hdr;
    HOFFPAGE ho;
    uint32_t len;
    uint8_t *hk;
    void *data;

    if (f_isset(dbt->flags, DB_DBT_READONLY))
        return 0;
    struct db *dbp = dbc->dbp;

    /*
     * Validate the on-page item against the (possibly corrupt) page
     * before trusting any of its length/offset fields.  Only the leaf
     * item types that __db_ret reads below are checked.
     */
    if ((page_get_type(h) == P_HASH_UNSORTED || page_get_type(h) == P_HASH || page_get_type(h) == P_HEAP ||
         page_get_type(h) == P_LBTREE || page_get_type(h) == P_LDUP || page_get_type(h) == P_LRECNO) &&
        __db_ret_okitem(dbp, h, indx) != 0)
        return DB_PAGE_NOTFOUND;

    switch (page_get_type(h)) {
    case P_HASH_UNSORTED:
    case P_HASH:
        hk = p_entry(dbp, h, indx);
        if (HPAGE_PTYPE(hk) == H_OFFPAGE) {
            memcpy(&ho, hk, sizeof(HOFFPAGE));
            return (__db_goff(dbc, dbt, ho.tlen, ho.pgno, memp, memsize));
        }
        len = LEN_HKEYDATA(dbp, h, dbp->pgsize, indx);
        data = HKEYDATA_DATA(hk);
        break;
    case P_HEAP:
        hdr = (HEAPHDR *)p_entry(dbp, h, indx);
        if (f_isset(hdr->flags, (HEAP_RECSPLIT | HEAP_RECFIRST)))
            return (__heapc_gsplit(dbc, dbt, memp, memsize));
        len = hdr->size;
        data = (uint8_t *)hdr + sizeof(HEAPHDR);
        break;
    case P_LBTREE:
    case P_LDUP:
    case P_LRECNO:
        bk = get_bkeydata(dbp, h, indx);
        if (b_type(bk->type) == B_OVERFLOW) {
            bo = (BOVERFLOW *)bk;
            return (__db_goff(dbc, dbt, bo->tlen, bo->pgno, memp, memsize));
        }
        len = bk->len;
        data = bk->data;
        break;
    default:
        return (__db_pgfmt(dbp->env, h->pgno));
    }

    return (__db_retcopy(dbp->env, dbt, data, len, memp, memsize));
}

/*
 *	Copy the returned data into the user's struct db_dbt, handling special flags.
 */
int __db_retcopy(ENV *env, struct db_dbt *dbt, void *data, uint32_t len, void **memp, uint32_t *memsize)
{

    if (f_isset(dbt->flags, DB_DBT_READONLY))
        return 0;
    int ret = 0;

    /* If returning a partial record, reset the length. */
    if (f_isset(dbt->flags, DB_DBT_PARTIAL)) {
        data = (uint8_t *)data + dbt->doff;
        if (len > dbt->doff) {
            len -= dbt->doff;
            if (len > dbt->dlen)
                len = dbt->dlen;
        } else
            len = 0;
    }

    /*
     * Allocate memory to be owned by the application: DB_DBT_MALLOC,
     * DB_DBT_REALLOC.
     *
     * !!!
     * We always allocate memory, even if we're copying out 0 bytes. This
     * guarantees consistency, i.e., the application can always free memory
     * without concern as to how many bytes of the record were requested.
     *
     * Use the memory specified by the application: DB_DBT_USERMEM.
     *
     * !!!
     * If the length we're going to copy is 0, the application-supplied
     * memory pointer is allowed to be NULL.
     */
    if (f_isset(dbt->flags, DB_DBT_USERCOPY)) {
        dbt->size = len;
        return (len == 0 ? 0 : env->dbt_usercopy(dbt, 0, data, len, DB_USERCOPY_SETDATA));

    } else if (f_isset(dbt->flags, DB_DBT_MALLOC))
        ret = __os_umalloc(env, len, &dbt->data);
    else if (f_isset(dbt->flags, DB_DBT_REALLOC)) {
        if (dbt->data == NULL || dbt->size == 0 || dbt->size < len)
            ret = __os_urealloc(env, len, &dbt->data);
    } else if (f_isset(dbt->flags, DB_DBT_USERMEM)) {
        if (len != 0 && (dbt->data == NULL || dbt->ulen < len))
            ret = DB_BUFFER_SMALL;
    } else if (memp == NULL || memsize == NULL)
        ret = EINVAL;
    else {
        if (len != 0 && (*memsize == 0 || *memsize < len)) {
            ret = __os_realloc(env, len, memp);
            if (ret == 0)
                *memsize = len;
            else
                *memsize = 0;
        }
        if (ret == 0)
            dbt->data = *memp;
    }

    if (ret == 0 && len != 0)
        memcpy(dbt->data, data, len);

    /*
     * Return the length of the returned record in the struct db_dbt size field.
     * This satisfies the requirement that if we're using user memory
     * and insufficient memory was provided, return the amount necessary
     * in the size field.
     */
    dbt->size = len;

    return ret;
}
