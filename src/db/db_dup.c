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
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/mp.h"
#include "dbinc/log.h"
#include "dbinc/db_am.h"
#include "dbinc/txn.h"

/*
 *	Remove an item from a page without affecting its recoverability.
 */
int __db_ditem_nolog(DBC *dbc, PAGE *pagep, uint32_t indx, uint32_t nbytes)
{
    db_indx_t cnt, *inp, offset;

    struct db *dbp = dbc->dbp;
    DB_ASSERT(dbp->env, IS_DIRTY(pagep));
    DB_ASSERT(dbp->env, indx < page_get_entries(pagep));

    /*
     * If there's only a single item on the page, we don't have to
     * work hard.
     */
    if (page_get_entries(pagep) == 1) {
        page_set_entries(pagep, 0);
        page_set_hf_offset(pagep, dbp->pgsize);
        return 0;
    }

    inp = p_inp(dbp, pagep);
    /*
     * Pack the remaining key/data items at the end of the page.  Use
     * memmove(3), the regions may overlap.
     */
    uint8_t *from = (uint8_t *)pagep + page_get_hf_offset(pagep);
    DB_ASSERT(dbp->env, inp[indx] >= page_get_hf_offset(pagep));
    memmove(from + nbytes, from, inp[indx] - page_get_hf_offset(pagep));
    page_add_hf_offset(pagep, nbytes);

    /* Adjust the indices' offsets. */
    offset = inp[indx];
    for (cnt = 0; cnt < page_get_entries(pagep); ++cnt)
        if (inp[cnt] < offset)
            inp[cnt] += nbytes;

    /* Shift the indices down. */
    page_dec_entries(pagep);
    if (indx != page_get_entries(pagep))
        memmove(&inp[indx], &inp[indx + 1], sizeof(db_indx_t) * (page_get_entries(pagep) - indx));

    return 0;
}

/*
 *	Remove an item from a page, logging it if enabled.
 */
int __db_ditem(DBC *dbc, PAGE *pagep, uint32_t indx, uint32_t nbytes)
{
    struct db_dbt ldbt;
    int ret;

    struct db *dbp = dbc->dbp;

    if (DBC_LOGGING(dbc)) {
        ldbt.data = p_entry(dbp, pagep, indx);
        ldbt.size = nbytes;
        if ((ret = __db_addrem_log(dbp, dbc->txn, page_lsn_ref(pagep), 0, OP_SET(DB_REM_DUP, pagep),
                                   page_get_pgno(pagep), (uint32_t)indx, nbytes, &ldbt, NULL,
                                   page_lsn_ref(pagep))) != 0)
            return ret;
    } else
        lsn_set_not_logged(page_lsn_ref(pagep));

    return (__db_ditem_nolog(dbc, pagep, indx, nbytes));
}

/*
 *	Put an item on a page without logging.
 */
int __db_pitem_nolog(DBC *dbc, PAGE *pagep, uint32_t indx, uint32_t nbytes, struct db_dbt *hdr, struct db_dbt *data)
{
    BKEYDATA bk;
    struct db_dbt thdr;

    struct db *dbp = dbc->dbp;

    DB_ASSERT(dbp->env, IS_DIRTY(pagep));

    if (nbytes > p_freespace(dbp, pagep)) {
        DB_ASSERT(dbp->env, nbytes <= p_freespace(dbp, pagep));
        return EINVAL;
    }

    if (hdr == NULL) {
        b_tset(&(bk.type), B_KEYDATA);
        bk.len = data == NULL ? 0 : data->size;

        thdr.data = &bk;
        thdr.size = SSZA(BKEYDATA, data);
        hdr = &thdr;
    }
    db_indx_t *inp = p_inp(dbp, pagep);

    /* Adjust the index table, then put the item on the page. */
    if (indx != page_get_entries(pagep))
        memmove(&inp[indx + 1], &inp[indx], sizeof(db_indx_t) * (page_get_entries(pagep) - indx));
    page_sub_hf_offset(pagep, nbytes);
    inp[indx] = page_get_hf_offset(pagep);
    page_inc_entries(pagep);

    uint8_t *p = p_entry(dbp, pagep, indx);
    memcpy(p, hdr->data, hdr->size);
    if (data != NULL && data->size != 0)
        memcpy(p + hdr->size, data->data, data->size);

    return 0;
}

/*
 *	Put an item on a page.
 */
int __db_pitem(DBC *dbc, PAGE *pagep, uint32_t indx, uint32_t nbytes, struct db_dbt *hdr, struct db_dbt *data)
{
    int ret;

    struct db *dbp = dbc->dbp;
    MPOOLFILE *mpf = dbp->mpf->mfp;
    /*
     * Put a single item onto a page.  The logic figuring out where to
     * insert and whether it fits is handled in the caller.  All we do
     * here is manage the page shuffling.  We cheat a little bit in that
     * we don't want to copy the dbt on a normal put twice.  If hdr is
     * NULL, we create a BKEYDATA structure on the page, otherwise, just
     * copy the caller's information onto the page.
     *
     * This routine is also used to put entries onto the page where the
     * entry is pre-built, e.g., during recovery.  In this case, the hdr
     * will point to the entry, and the data argument will be NULL.
     *
     * If transactional bulk loading is enabled in this
     * transaction, and the page is above the file's extension
     * watermark, skip logging, but do not invoke lsn_set_not_logged.
     *
     * !!!
     * There's a tremendous potential for off-by-one errors here, since
     * the passed in header sizes must be adjusted for the structure's
     * placeholder for the trailing variable-length data field.
     */
    if (DBC_LOGGING(dbc)) {
        if (__txn_pg_above_fe_watermark(dbc->txn, mpf, page_get_pgno(pagep))) {
            mpf->fe_nlws++; /* Note that logging was skipped. */
        } else if ((ret = __db_addrem_log(dbp, dbc->txn, page_lsn_ref(pagep), 0, OP_SET(DB_ADD_DUP, pagep),
                                          page_get_pgno(pagep), (uint32_t)indx, nbytes, hdr, data,
                                          page_lsn_ref(pagep)))) {
            return ret;
        }
    } else
        lsn_set_not_logged(page_lsn_ref(pagep));

    return (__db_pitem_nolog(dbc, pagep, indx, nbytes, hdr, data));
}
