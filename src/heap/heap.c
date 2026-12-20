#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_heap_rid.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

static int __heap_bulk(DBC *, struct db_dbt *, uint32_t);
static int __heapc_close(DBC *, db_pgno_t, int *);
static int __heapc_del(DBC *, uint32_t);
static int __heapc_destroy(DBC *);
static int __heapc_get(DBC *, struct db_dbt *, struct db_dbt *, uint32_t, db_pgno_t *);
static int __heapc_put(DBC *, struct db_dbt *, struct db_dbt *, uint32_t, db_pgno_t *);
static int __heapc_split(DBC *, struct db_dbt *, struct db_dbt *, int);

/*
 * Acquire a new page/lock.  If we are already holding a page and a lock
 * we discard those and get the new ones.  In this case we can use
 * LCK_COUPLE to save trips to lock manager.  If we are not holding a page or
 * locks, we just get a new lock and page. Lock release done with a
 * transactional lock put.
 */
#undef ACQUIRE
#define ACQUIRE(dbc, mode, lpgno, lock, fpgno, pagep, flags, mflags, ret)                          \
    do {                                                                                           \
        DB_MPOOLFILE *__mpf = (dbc)->dbp->mpf;                                                     \
        if ((pagep) != NULL) {                                                                     \
            ret = __memp_fput(__mpf, (dbc)->thread_info, pagep, dbc->priority);                    \
            pagep = NULL;                                                                          \
        }                                                                                          \
        if ((ret) == 0 && STD_LOCKING(dbc))                                                        \
            ret = __db_lget(dbc, lock_isset(&lock) ? LCK_COUPLE : 0, lpgno, mode, flags, &(lock));  \
        if ((ret) == 0)                                                                            \
            ret = __memp_fget(__mpf, &(fpgno), (dbc)->thread_info, (dbc)->txn, mflags, &(pagep));  \
    } while (0)

/* Acquire a new page/lock for a heap cursor */
#undef ACQUIRE_CUR
#define ACQUIRE_CUR(dbc, mode, p, flags, mflags, ret)                                              \
    do {                                                                                           \
        HEAP_CURSOR *__cp = (HEAP_CURSOR *)(dbc)->internal;                                        \
        if (p != __cp->common.pgno)                                                             \
            __cp->common.pgno = PGNO_INVALID;                                                   \
        ACQUIRE(dbc, mode, p, __cp->common.lock, p, __cp->common.page, flags, mflags, ret);     \
        if ((ret) == 0) {                                                                          \
            __cp->common.pgno = p;                                                              \
            __cp->common.lock_mode = (mode);                                                    \
        }                                                                                          \
    } while (0)

/* Discard the current page/lock for a cursor, indicate txn lock release */
#undef DISCARD
#define DISCARD(dbc, pagep, lock, tlock, ret)                                                      \
    do {                                                                                           \
        DB_MPOOLFILE *__mpf = (dbc)->dbp->mpf;                                                     \
        int __t_ret;                                                                               \
        __t_ret = 0;                                                                               \
        if ((pagep) != NULL) {                                                                     \
            __t_ret = __memp_fput(__mpf, (dbc)->thread_info, pagep, dbc->priority);                \
            pagep = NULL;                                                                          \
        }                                                                                          \
        if (__t_ret != 0 && (ret) == 0)                                                            \
            ret = __t_ret;                                                                         \
        if (tlock == 1)                                                                            \
            __t_ret = __TLPUT((dbc), lock);                                                        \
        else                                                                                       \
            __t_ret = __LPUT((dbc), lock);                                                         \
        if (__t_ret != 0 && (ret) == 0)                                                            \
            ret = __t_ret;                                                                         \
    } while (0)

/*
 *	Initialize the access private portion of a cursor
 */
int __heapc_init(DBC *dbc)
{
    int ret;

    ENV *env = dbc->env;

    if (dbc->internal == NULL) {
        dbc->internal = calloc(1, sizeof(HEAP_CURSOR));
        ret = 0;
        if (dbc->internal == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(HEAP_CURSOR)));
        }
        if (ret != 0)
            return ret;
    }

    /* Initialize methods. */
    dbc->close = dbc->c_close = __dbc_close_pp;
    dbc->cmp = __dbc_cmp_pp;
    dbc->count = dbc->c_count = __dbc_count_pp;
    dbc->del = dbc->c_del = __dbc_del_pp;
    dbc->dup = dbc->c_dup = __dbc_dup_pp;
    dbc->get = dbc->c_get = __dbc_get_pp;
    dbc->pget = dbc->c_pget = __dbc_pget_pp;
    dbc->put = dbc->c_put = __dbc_put_pp;
    dbc->am_bulk = __heap_bulk;
    dbc->am_close = __heapc_close;
    dbc->am_del = __heapc_del;
    dbc->am_destroy = __heapc_destroy;
    dbc->am_get = __heapc_get;
    dbc->am_put = __heapc_put;
    dbc->am_writelock = NULL;

    return 0;
}

static int __heap_bulk(DBC *dbc, struct db_dbt *data, uint32_t flags)
{
    struct db_heap_rid rid;
    struct db_dbt sdata;
    PAGE *pg;
    db_lockmode_t lock_type;
    int is_key, ret;
    int32_t *offp;
    uint32_t data_size, key_size, needed, space;
    uint8_t *dbuf, *np;

    ret = 0;
    struct db *dbp = dbc->dbp;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    struct db_heap_rid prev_rid = { .pgno = cp->common.pgno, .indx = cp->common.indx };
    HEAPHDR *hdr = NULL;
    HEAPSPLITHDR *shdr = NULL;

    /* Check for additional bits for locking */
    if (f_isset(dbc->flags, DBC_RMW))
        lock_type = DB_LOCK_WRITE;
    else
        lock_type = DB_LOCK_READ;

    /*
     * np is the next place to copy things into the buffer.
     * dbuf always stays at the beginning of the buffer.
     */
    dbuf = data->data;
    np = dbuf;

    /* Keep track of space that is left.  There is a termination entry */
    space = data->ulen;
    space -= sizeof(*offp);

    /* Build the offset/size table from the end up. */
    offp = (int32_t *)((uint8_t *)dbuf + data->ulen);
    offp--;
    int32_t *first_offp = offp;

    /*
     * key_size and data_size hold the 32-bit aligned size of the key and
     * data values written to the buffer.
     */
    key_size = DB_ALIGN(DB_HEAP_RID_SZ, sizeof(uint32_t));
    data_size = 0;

    /* is_key indicates whether keys are returned. */
    is_key = flags_isset(flags, DB_MULTIPLE_KEY) ? 1 : 0;

next_pg:
    rid.indx = cp->common.indx;
    rid.pgno = cp->common.pgno;
    pg = cp->common.page;

    /*
     * Write records to the buffer, in the format needed by the DB_MULTIPLE
     * macros.  For a description of the data layout, see db.h.
     */
    do {
        if (HEAP_OFFSETTBL(dbp, pg)[rid.indx] == 0)
            continue;
        hdr = (HEAPHDR *)p_entry(dbp, pg, rid.indx);
        /*
         * If this is a split record and not the first piece of the
         * record, skip it.
         */
        if (f8_isset((hdr)->flags, HEAP_RECSPLIT) && !f8_isset((hdr)->flags, HEAP_RECFIRST))
            continue;

        /*
         * Calculate how much space is needed to add this record.  If
         * there's not enough, we're done.  If we haven't written any
         * data to the buffer, or if we are doing a DBP->get, return
         * DB_BUFFER_SMALL.
         */
        needed = 0;
        if (is_key)
            needed = 2 * sizeof(*offp) + key_size;
        if (f8_isset((hdr)->flags, HEAP_RECSPLIT)) {
            shdr = (HEAPSPLITHDR *)hdr;
            data_size = DB_ALIGN(shdr->tsize, sizeof(uint32_t));
        } else
            data_size = DB_ALIGN(hdr->size, sizeof(uint32_t));
        needed += 2 * sizeof(*offp) + data_size;

        if (needed > space) {
            if (np == dbuf || f_isset(dbc->flags, DBC_FROM_DB_GET)) {
                data->size = (uint32_t)DB_ALIGN(needed + data->ulen - space, 1024);
                return DB_BUFFER_SMALL;
            }
            break;
        }

        if (is_key) {
            memcpy(np, &rid, DB_HEAP_RID_SZ);
            memset(np + DB_HEAP_RID_SZ, 0, key_size - DB_HEAP_RID_SZ);
            *offp-- = (int32_t)(np - dbuf);
            *offp-- = (int32_t)DB_HEAP_RID_SZ;
            np += key_size;
        }

        if (f8_isset((hdr)->flags, HEAP_RECSPLIT)) {
            /*
             * Use __heapc_gsplit to write a split record to the
             * return buffer.  gsplit will return any fetched pages
             * to the cache, but will leave the cursor's current
             * page alone.
             */
            memset(&sdata, 0, sizeof(struct db_dbt));
            sdata.data = np;
            sdata.size = sdata.ulen = shdr->tsize;
            sdata.flags = DB_DBT_USERMEM;
            /* gsplit expects the cursor to be positioned. */
            cp->common.pgno = rid.pgno;
            cp->common.indx = rid.indx;
            if ((ret = __heapc_gsplit(dbc, &sdata, NULL, NULL)) != 0)
                return ret;
        } else {
            memcpy(np, (uint8_t *)hdr + sizeof(HEAPHDR), hdr->size);
        }
        *offp-- = (int32_t)(np - dbuf);
        if (f8_isset((hdr)->flags, HEAP_RECSPLIT))
            *offp-- = (int32_t)shdr->tsize;
        else
            *offp-- = (int32_t)hdr->size;
        np += data_size;
        space -= needed;
        prev_rid = rid;

        /*
         * The data and "metadata" ends of the buffer should never
         * overlap.
         */
        DB_ASSERT(dbp->env, (void *)np <= (void *)offp);
    } while (++rid.indx < page_get_entries(pg));

    /* If we are off the page then try the next page. */
    if (rid.indx >= page_get_entries(pg)) {
        rid.pgno++;
        ACQUIRE_CUR(dbc, lock_type, rid.pgno, 0, 0, ret);
        if (ret == 0) {
            cp->common.indx = 0;
            goto next_pg;
        } else if (ret != DB_PAGE_NOTFOUND)
            return ret;
    }

    DB_ASSERT(dbp->env, (ret == 0 || ret == DB_PAGE_NOTFOUND));
    if (offp == first_offp)
        return DB_NOTFOUND;
    cp->common.indx = prev_rid.indx;
    cp->common.pgno = prev_rid.pgno;

    *offp = -1;

    return 0;
}

static int __heapc_close(DBC *dbc, db_pgno_t root_pgno __attribute__((unused)),
    int *rmroot __attribute__((unused)))
{


    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    int ret = 0;

    /* Release the page/lock held by the cursor. */
    DISCARD(dbc, cp->common.page, cp->common.lock, 1, ret);
    if (ret == 0 && !lock_isset(&cp->common.lock))
        cp->common.lock_mode = DB_LOCK_NG;

    return ret;
}

static int __heapc_del(DBC *dbc, uint32_t flags __attribute__((unused)))
{
    struct db_heap_rid next_rid, orig_rid;
    struct db_dbt hdr_dbt, log_dbt;
    HEAPHDR *hdr;
    db_pgno_t region_pgno;
    int oldspacebits, ret, spacebits, t_ret;
    uint16_t data_size, size;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HEAP *h = dbp->heap_internal;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    HEAPPG *rpage = NULL;

    /*
     * We need to be able to reset the cursor after deleting a record split
     * across multiple pages.
     */
    orig_rid.pgno = cp->common.pgno;
    orig_rid.indx = cp->common.indx;

    /*
     * This code is always called with a page lock but no page.
     */
    DB_ASSERT(dbp->env, cp->common.page == NULL);

    /* We have a read lock, but need a write lock. */
start:
    if (STD_LOCKING(dbc) &&
        (ret = __db_lget(dbc, LCK_COUPLE, cp->common.pgno, DB_LOCK_WRITE, 0, &cp->common.lock)) != 0)
        return ret;

    if ((ret = __memp_fget(mpf, &cp->common.pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                           &cp->common.page)) != 0)
        return ret;

    HEAP_CALCSPACEBITS(dbp, HEAP_FREESPACE(dbp, cp->common.page), oldspacebits);

    hdr = (HEAPHDR *)p_entry(dbp, cp->common.page, cp->common.indx);
    data_size = DB_ALIGN(hdr->size, sizeof(uint32_t));
    size = data_size + HEAP_HDRSIZE(hdr);
    if (size < sizeof(HEAPSPLITHDR))
        size = sizeof(HEAPSPLITHDR);
    if (f8_isset((hdr)->flags, HEAP_RECSPLIT) && !f8_isset((hdr)->flags, HEAP_RECLAST)) {
        next_rid.pgno = f8_isset((hdr)->flags, HEAP_RECLAST) ? PGNO_INVALID : ((HEAPSPLITHDR *)hdr)->nextpg;
        next_rid.indx = f8_isset((hdr)->flags, HEAP_RECLAST) ? PGNO_INVALID : ((HEAPSPLITHDR *)hdr)->nextindx;
    } else {
        next_rid.pgno = PGNO_INVALID;
        next_rid.indx = 0;
    }

    /* Log the deletion. */
    if (DBC_LOGGING(dbc)) {
        hdr_dbt.data = hdr;
        hdr_dbt.size = HEAP_HDRSIZE(hdr);
        log_dbt.data = (uint8_t *)hdr + hdr_dbt.size;
        log_dbt.size = data_size;
        if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_REM_HEAP, cp->common.pgno,
                                     (uint32_t)cp->common.indx, size, &hdr_dbt, &log_dbt,
                                     page_lsn_ref(cp->common.page))) != 0)
            goto err;
    } else
        lsn_set_not_logged(page_lsn_ref(cp->common.page));

    ret = __heap_ditem(dbc, cp->common.page, cp->common.indx, size);
    if (ret != 0)
        goto err;

    /*
     * If the deleted item lived in a region prior to our current, back up
     * the current region, giving us a chance to reuse the newly available
     * space on the next insert.
     */
    region_pgno = HEAP_REGION_PGNO(dbp, cp->common.pgno);
    if (region_pgno < h->curregion)
        h->curregion = region_pgno;

    HEAP_CALCSPACEBITS(dbp, HEAP_FREESPACE(dbp, cp->common.page), spacebits);

    if (spacebits != oldspacebits) {
        /*
         * Get the region page.  We never lock the region page, the data
         * page lock locks the corresponding bits in the bitmap and
         * latching serializes access.
         */
        if ((ret = __memp_fget(mpf, &region_pgno, dbc->thread_info, NULL, DB_MPOOL_DIRTY,
                               &rpage)) != 0)
            goto err;
        heap_page_setspace(dbp, rpage, cp->common.pgno - region_pgno - 1, spacebits);
    }

err:
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    if (rpage != NULL && (t_ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;
    rpage = NULL;

    if ((t_ret = __memp_fput(mpf, dbc->thread_info, cp->common.page, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;

    cp->common.page = NULL;

    if (ret == 0 && next_rid.pgno != PGNO_INVALID) {
        cp->common.pgno = next_rid.pgno;
        cp->common.indx = next_rid.indx;
        goto start;
    }

    cp->common.pgno = orig_rid.pgno;
    cp->common.indx = orig_rid.indx;

    return ret;
}

/*
 *   Remove an item from a page.
 */
int __heap_ditem(DBC *dbc, PAGE *pagep, uint32_t indx, uint32_t nbytes)
{
    db_indx_t first, i, max, off, *offtbl, span;

    struct db *dbp = dbc->dbp;

    DB_ASSERT(dbp->env, page_get_type(pagep) == P_HEAP);
    DB_ASSERT(dbp->env, nbytes == DB_ALIGN(nbytes, sizeof(uint32_t)));
    DB_ASSERT(dbp->env, nbytes >= sizeof(HEAPSPLITHDR));

    offtbl = (db_indx_t *)HEAP_OFFSETTBL(dbp, pagep);
    off = offtbl[indx];
    /*
     * Find the lowest offset on the page, and adjust offsets that are about
     * to be moved.  If the deleted item is the lowest offset on the page,

     * everything will work, that is not a special case.
     */
    max = HEAP_HIGHINDX(pagep);
    first = page_get_hf_offset(pagep);
    for (i = 0; i <= max; i++) {
        if (offtbl[i] < off && offtbl[i] != 0)
            offtbl[i] += nbytes;
    }
    offtbl[indx] = 0;

    /*
     * Coalesce free space at the beginning of the page.  Shift all the data
     * preceding the deleted entry down, overwriting the deleted entry.
     */
    uint8_t *src = (uint8_t *)(pagep) + first;
    uint8_t *dest = src + nbytes;
    span = off - first;
    memmove(dest, src, span);
#ifndef NDEBUG
    memset(src, CLEAR_BYTE, nbytes);
#endif

    /* Update the page's metadata. */
    page_postdec_entries(pagep);
    page_add_hf_offset(pagep, nbytes);
    if (indx < HEAP_FREEINDX(pagep))
        HEAP_FREEINDX(pagep) = indx;
    while (HEAP_HIGHINDX(pagep) > 0 && offtbl[HEAP_HIGHINDX(pagep)] == 0)
        HEAP_HIGHINDX(pagep)--;
    if (page_get_entries(pagep) == 0)
        HEAP_FREEINDX(pagep) = 0;
    else if (HEAP_FREEINDX(pagep) > HEAP_HIGHINDX(pagep) + 1)
        HEAP_FREEINDX(pagep) = HEAP_HIGHINDX(pagep) + 1;

    return 0;
}

static int __heapc_destroy(DBC *dbc)
{

    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    free(cp);
    dbc->internal = NULL;

    return 0;
}

/*
 *	Get using a cursor (heap).
 */
static int __heapc_get(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags,
    db_pgno_t *pgnop __attribute__((unused)))
{
    struct db_heap_rid rid;
    struct db_lock meta_lock;
    struct db_dbt tmp_val;
    HEAPHDR *hdr;
    db_lockmode_t lock_type;
    db_pgno_t pgno;
    int cmp, f_indx, found, getpage, indx, ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    lock_init(&meta_lock);

    if (f_isset(key->flags, DB_DBT_USERMEM) && key->ulen < DB_HEAP_RID_SZ) {
        key->size = DB_HEAP_RID_SZ;
        return DB_BUFFER_SMALL;
    }

    /* Check for additional bits for locking */
    if (f_isset(dbc->flags, DBC_RMW))
        lock_type = DB_LOCK_WRITE;
    else
        lock_type = DB_LOCK_READ;

    ret = 0;
    found = getpage = FALSE;
    HEAPMETA *meta = NULL;
    HEAPPG *dpage = NULL;
    switch (flags) {
    case DB_CURRENT:

        /*
         * Acquire the current page with read lock unless user
         * has asked for a write lock.  Ensure page and record
         * exist still.
         */
        ACQUIRE_CUR(dbc, lock_type, cp->common.pgno, 0, 0, ret);
        if (ret != 0) {
            if (ret == DB_PAGE_NOTFOUND)
                ret = DB_NOTFOUND;
            goto err;
        }

        if (HEAP_OFFSETTBL(dbp, cp->common.page)[cp->common.indx] == 0) {
            ret = DB_NOTFOUND;
            goto err;
        }
        dpage = (HEAPPG *)cp->common.page;
        hdr = (HEAPHDR *)heap_page_entry(dbp, dpage, cp->common.indx);
        if (f8_isset((hdr)->flags, HEAP_RECSPLIT) && !f8_isset((hdr)->flags, HEAP_RECFIRST)) {
            ret = DB_NOTFOUND;
            goto err;
        }

        break;
    case DB_FIRST:
        /*
         * The region pages do not distinguish between an empty
         * page and page with a something on it.  So, we will
         * grab the first possible data page and look for the
         * lowest index with data.  If page is empty we go on to
         * the next page and look. If no page, then no records.
         */
first:
        pgno = FIRST_HEAP_DPAGE;
        while (!found) {
            /* Put old lock/page and get the new lock/page */
            ACQUIRE_CUR(dbc, lock_type, pgno, 0, 0, ret);
            if (ret != 0) {
                if (ret == DB_PAGE_NOTFOUND)
                    ret = DB_NOTFOUND;
                goto err;
            }
            dpage = (HEAPPG *)cp->common.page;
            /*
             * The page needs to be a data page with entries on
             * it.  If page is good, loop through the offset table
             * finding first non-split record or first piece of a
             * split record, then set up cursor.
             */
            if (heap_page_get_type(dpage) == P_HEAP && heap_page_get_entries(dpage) != 0) {
                for (indx = 0; indx <= HEAP_HIGHINDX(dpage); indx++) {
                    if (heap_page_offsettbl(dbp, dpage)[indx] == 0)
                        continue;
                    hdr = (HEAPHDR *)heap_page_entry(dbp, dpage, indx);
                    if (!f8_isset((hdr)->flags, HEAP_RECSPLIT) || f8_isset((hdr)->flags, HEAP_RECFIRST)) {
                        found = TRUE;
                        cp->common.pgno = pgno;
                        cp->common.indx = indx;
                        break;
                    }
                }
                if (!found)
                    pgno++;
            } else
                pgno++;
        }
        break;
    case DB_LAST:
        /*
         * Grab the metadata page to find the last page, and start
         * there looking backwards for the record with the highest
         * index and return that one.
         */
last:
        pgno = PGNO_BASE_MD;
        ACQUIRE(dbc, DB_LOCK_READ, pgno, meta_lock, pgno, meta, 0, 0, ret);
        if (ret != 0)
            goto err;

        pgno = meta->dbmeta.last_pgno;

        /*
         * It is possible to have another page added while we are
         * searching backwards for last record. No need to block
         * this case from occurring by keeping meta page lock.
         */
        DISCARD(dbc, meta, meta_lock, 1, ret);
        if (ret != 0)
            goto err;

        while (!found) {
            /* Don't look earlier than the first data page. */
            if (pgno < FIRST_HEAP_DPAGE) {
                ret = DB_NOTFOUND;
                goto err;
            }

            /* Put old lock/page and get the new lock/page. */
            ACQUIRE_CUR(dbc, lock_type, pgno, 0, 0, ret);
            if (ret != 0)
                goto err;
            dpage = (HEAPPG *)cp->common.page;
            /*
             * The page needs to be a data page with entries on
             * it.  If page is good, search backwards until the a
             * non-split record or the first piece of a split record
             * is found.
             */
            if (heap_page_get_type(dpage) == P_HEAP && heap_page_get_entries(dpage) != 0) {
                for (indx = HEAP_HIGHINDX(dpage); indx >= 0; indx--) {
                    if (heap_page_offsettbl(dbp, dpage)[indx] == 0)
                        continue;
                    hdr = (HEAPHDR *)heap_page_entry(dbp, dpage, indx);
                    if (!f8_isset((hdr)->flags, HEAP_RECSPLIT) || f8_isset((hdr)->flags, HEAP_RECFIRST)) {
                        found = TRUE;
                        cp->common.pgno = pgno;
                        cp->common.indx = indx;
                        break;
                    }
                }
                if (!found)
                    pgno--;
            } else
                pgno--;
        }
        break;
    case DB_NEXT_NODUP:
    case DB_NEXT:
        /* If cursor not initialize, behave as DB_FIRST */
        if (dbc->internal->pgno == PGNO_INVALID)
            goto first;

        /*
         * Acquire the current page with the lock we have already,
         * unless user has asked for a write lock.
         */
        ACQUIRE_CUR(dbc, lock_type, cp->common.pgno, 0, 0, ret);
        if (ret != 0)
            goto err;
        dpage = (HEAPPG *)cp->common.page;

        /* At end of current page, must get next page */
        if (cp->common.indx >= HEAP_HIGHINDX(dpage))
            getpage = TRUE;

        while (!found) {
            if (getpage) {
                pgno = cp->common.pgno + 1;

                /* Put current page/lock and get next one */
                ACQUIRE_CUR(dbc, lock_type, pgno, 0, 0, ret);
                if (ret != 0) {
                    /* Beyond last page? */
                    if (ret == DB_PAGE_NOTFOUND)
                        ret = DB_NOTFOUND;
                    goto err;
                }
                dpage = (HEAPPG *)cp->common.page;

                /*
                 * If page is a spam page or its a data
                 * page without entries, try again.
                 */
                if (heap_page_get_type(dpage) != P_HEAP || (heap_page_get_type(dpage) == P_HEAP && heap_page_get_entries(dpage) == 0))
                    continue;

                /* When searching, indx gets bumped to 0 */
                cp->common.indx = -1;
                getpage = FALSE;
            }

            /*
             * Bump index and loop through the offset table finding
             * first nonzero entry.  If the offset is for a split
             * record, make sure it's the first piece of the split
             * record. HEAP_HIGHINDX always points to highest filled
             * entry on page.
             */
            cp->common.indx++;
            for (indx = cp->common.indx; indx <= HEAP_HIGHINDX(dpage); indx++) {
                if (heap_page_offsettbl(dbp, dpage)[indx] == 0)
                    continue;
                hdr = (HEAPHDR *)heap_page_entry(dbp, dpage, indx);
                if (!f8_isset((hdr)->flags, HEAP_RECSPLIT) || f8_isset((hdr)->flags, HEAP_RECFIRST)) {
                    found = TRUE;
                    cp->common.indx = indx;
                    break;
                }
            }

            /* Nothing of interest on page, so try next */
            if (!found)
                getpage = TRUE;
        }
        break;
    case DB_PREV_NODUP:
    case DB_PREV:
        /* If cursor not initialize, behave as DB_LAST */
        if (dbc->internal->pgno == PGNO_INVALID)
            goto last;

        /*
         * Acquire the current page with the lock we have already,
         * unless user has asked for a write lock.
         */
        ACQUIRE_CUR(dbc, lock_type, cp->common.pgno, 0, 0, ret);
        if (ret != 0)
            goto err;
        dpage = (HEAPPG *)cp->common.page;

        /*
         * Loop through indexes and find first used slot.  Check if
         * already at the first slot.
         */
        for (f_indx = 0;
             (f_indx <= HEAP_HIGHINDX(dpage)) && (heap_page_offsettbl(dbp, dpage)[f_indx] == 0);
             f_indx++)
            ;

        /* At the beginning of current page, must get new page */
        if (cp->common.indx == 0 || cp->common.indx <= f_indx) {
            if (cp->common.pgno == FIRST_HEAP_DPAGE) {
                ret = DB_NOTFOUND;
                goto err;
            }
            getpage = TRUE;
        }

        while (!found) {
            if (getpage) {
                pgno = cp->common.pgno - 1;
                /* Do not go past first page */
                if (pgno < FIRST_HEAP_DPAGE) {
                    ret = DB_NOTFOUND;
                    goto err;
                }
                /* Put current page/lock and get prev page. */
                ACQUIRE_CUR(dbc, lock_type, pgno, 0, 0, ret);
                if (ret != 0)
                    goto err;

                dpage = (HEAPPG *)cp->common.page;

                /*
                 * If page is a spam page or its a data
                 * page without entries, try again.
                 */
                if (heap_page_get_type(dpage) != P_HEAP || (heap_page_get_type(dpage) == P_HEAP && heap_page_get_entries(dpage) == 0))
                    continue;

                /* When search, this gets bumped to high indx */
                cp->common.indx = HEAP_HIGHINDX(dpage) + 1;
                getpage = FALSE;
            }

            /*
             * Decrement index and loop through the offset table
             * finding previous nonzero entry.
             */
            cp->common.indx--;
            for (indx = cp->common.indx; indx >= 0; indx--) {
                if (heap_page_offsettbl(dbp, dpage)[indx] == 0)
                    continue;
                hdr = (HEAPHDR *)heap_page_entry(dbp, dpage, indx);
                if (!f8_isset((hdr)->flags, HEAP_RECSPLIT) || f8_isset((hdr)->flags, HEAP_RECFIRST)) {
                    found = TRUE;
                    cp->common.indx = indx;
                    break;
                }
            }

            /* Nothing of interest on page, so try previous */
            if (!found)
                getpage = TRUE;
        }
        break;
    case DB_GET_BOTH_RANGE:
    case DB_GET_BOTH:
    case DB_SET_RANGE:
    case DB_SET:
        pgno = ((struct db_heap_rid *)key->data)->pgno;
        indx = ((struct db_heap_rid *)key->data)->indx;

        /* First make sure we're trying to get a data page. */
        if (pgno == PGNO_BASE_MD || pgno == HEAP_REGION_PGNO(dbp, pgno)) {
            ret = DB_NOTFOUND;
            goto err;
        }

        /* Lock the data page and get it. */
        ACQUIRE_CUR(dbc, lock_type, pgno, 0, 0, ret);

        if (ret != 0) {
            if (ret == DB_PAGE_NOTFOUND)
                ret = DB_NOTFOUND;
            goto err;
        }
        dpage = (HEAPPG *)cp->common.page;

        /* validate requested index, throw error if not in range */
        if ((indx > HEAP_HIGHINDX(dpage)) || (heap_page_offsettbl(dbp, dpage)[indx] == 0)) {
            DISCARD(dbc, cp->common.page, cp->common.lock, 0, ret);
            ret = DB_NOTFOUND;
            goto err;
        }
        hdr = (HEAPHDR *)heap_page_entry(dbp, dpage, indx);
        if (f8_isset((hdr)->flags, HEAP_RECSPLIT) && !f8_isset((hdr)->flags, HEAP_RECFIRST)) {
            DISCARD(dbc, cp->common.page, cp->common.lock, 0, ret);
            ret = DB_NOTFOUND;
            goto err;
        }

        cp->common.pgno = pgno;
        cp->common.indx = indx;

        if (flags == DB_GET_BOTH || flags == DB_GET_BOTH_RANGE) {
            memset(&tmp_val, 0, sizeof(struct db_dbt));
            /* does the data match ? */
            if (f8_isset((hdr)->flags, HEAP_RECSPLIT)) {
                tmp_val.flags = DB_DBT_MALLOC;
                if ((ret = __heapc_gsplit(dbc, &tmp_val, NULL, 0)) != 0)
                    goto err;
            } else {
                tmp_val.data = (void *)((uint8_t *)hdr + sizeof(HEAPHDR));
                tmp_val.size = hdr->size;
            }
            cmp = __bam_defcmp(dbp, &tmp_val, data);
            if (f_isset((&tmp_val)->flags, DB_DBT_MALLOC))
                free(tmp_val.data);
            if (cmp != 0) {
                ret = DB_NOTFOUND;
                goto err;
            }
        }

        break;
    case DB_NEXT_DUP:
    case DB_PREV_DUP:
        ret = DB_NOTFOUND;
        goto err;
    default:
        /* DB_GET_RECNO, DB_JOIN_ITEM, DB_SET_RECNO are invalid */
        ret = __db_unknown_flag(dbp->env, "__heap_get", flags);
        goto err;
    }

err:
    if (ret == 0) {
        if (key != NULL) {
            rid.pgno = cp->common.pgno;
            rid.indx = cp->common.indx;
            ret = __db_retcopy(dbp->env, key, &rid, DB_HEAP_RID_SZ, &dbc->rkey->data,
                               &dbc->rkey->ulen);
            f_set(&key->flags, DB_DBT_ISSET);
        }

    } else {
        if (meta != NULL)
            (void)__memp_fput(mpf, dbc->thread_info, meta, dbc->priority);
        if (lock_isset(&meta_lock))
            (void)__LPUT(dbc, meta_lock);
        if (lock_isset(&cp->common.lock))
            (void)__LPUT(dbc, cp->common.lock);
    }
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    return ret;
}

#undef IS_FIRST
#define IS_FIRST (last_rid.pgno == PGNO_INVALID)
/*
 *	 Move data from a too-full page to a new page.  The old data page must
 *	 be write locked before calling this method.
 */
static int __heapc_reloc_partial(DBC *dbc, struct db_dbt *data)
{
    struct db_dbt hdr_dbt, log_dbt, t_data, t_key;
    struct db_heap_rid last_rid, next_rid;
    HEAPSPLITHDR new_hdr;
    int add_bytes, ret;
    uint32_t buflen, data_size, dlen, doff, left, old_size;
    uint32_t remaining, size;
    uint8_t *buf, *olddata;

    struct db *dbp = dbc->dbp;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    HEAPHDR *old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));
    memset(&hdr_dbt, 0, sizeof(struct db_dbt));
    memset(&log_dbt, 0, sizeof(struct db_dbt));
    buf = NULL;

    /* We only work on partial puts. */
    DB_ASSERT(dbp->env, f_isset(data->flags, DB_DBT_PARTIAL));

    /*
     * Start by calculating the data_size, total size of the new record, and
     * dlen, the number of bytes we will actually overwrite.  Keep a local
     * copy of doff, we'll adjust it as we see pieces of the record so that
     * it's always relative to the current piece of data.
     */
    if (f8_isset((old_hdr)->flags, HEAP_RECSPLIT))
        old_size = ((HEAPSPLITHDR *)old_hdr)->tsize;
    else
        old_size = old_hdr->size;
    doff = data->doff;
    if (old_size < doff) {
        /* Post-pending */
        dlen = data->dlen;
        data_size = doff + data->size;
    } else {
        if (old_size - doff < data->dlen)
            dlen = old_size - doff;
        else
            dlen = data->dlen;
        data_size = old_size - dlen + data->size;
    }

    /*
     * We don't need a buffer large enough to hold the data_size
     * bytes, just one large enough to hold the bytes that will be
     * written to an individual page.  We'll realloc to the necessary size
     * as needed.
     */
    buflen = 0;
    buf = NULL;

    /*
     * We are updating an existing record, which will grow into a split
     * record.  The strategy is to overwrite the existing record (or each
     * piece of the record if the record is already split.)  If the new
     * record is shorter than the old, delete any extra pieces.  If the new
     * record is longer than the old, use heapc_split() to write the extra
     * data.
     *
     * We start each loop with old_hdr pointed at the header for the old
     * record and the necessary page write locked in cp->page.
     */
    last_rid.pgno = PGNO_INVALID;
    last_rid.indx = 0;
    add_bytes = 1;
    left = data_size;
    memset(&t_data, 0, sizeof(struct db_dbt));
    remaining = 0;
    for (;;) {
        /* Figure out if we have a next piece. */
        if (f8_isset((old_hdr)->flags, HEAP_RECSPLIT)) {
            next_rid.pgno = ((HEAPSPLITHDR *)old_hdr)->nextpg;
            next_rid.indx = ((HEAPSPLITHDR *)old_hdr)->nextindx;
        } else {
            next_rid.pgno = PGNO_INVALID;
            next_rid.indx = 0;
        }

        /*
         * Before we delete the old data, use it to construct the new
         * data. First figure out the size of the new piece, including
         * any remaining data from the last piece.
         */
        if (doff >= old_hdr->size)
            if (f8_isset((old_hdr)->flags, HEAP_RECLAST) || !f8_isset((old_hdr)->flags, HEAP_RECSPLIT)) {
                /* Post-pending. */
                data_size = doff + data->size;
            } else {
                /* The new piece is just the old piece. */
                data_size = old_hdr->size;
            }
        else if (doff + dlen > old_hdr->size)
            /*
             * Some of the to-be-overwritten bytes are on the next
             * piece, but we'll append all the new bytes to this
             * piece if we haven't already written them.
             */
            data_size = doff + (add_bytes ? data->size : 0);
        else
            data_size = old_hdr->size - dlen + (add_bytes ? data->size : 0);
        data_size += remaining;

        if (data_size > buflen) {
            if (__os_realloc(dbp->env, data_size, &buf) != 0)
                return ENOMEM;
            buflen = data_size;
        }
        t_data.data = buf;

        /*
         * Adjust past any remaining bytes, they've already been moved
         * to the beginning of the buffer.
         */
        buf += remaining;
        remaining = 0;

        olddata = (uint8_t *)old_hdr + HEAP_HDRSIZE(old_hdr);
        if (doff >= old_hdr->size) {
            memcpy(buf, olddata, old_hdr->size);
            doff -= old_hdr->size;
            if (f8_isset((old_hdr)->flags, HEAP_RECLAST) || !f8_isset((old_hdr)->flags, HEAP_RECSPLIT)) {
                /* Post-pending. */
                buf += old_hdr->size;
                memset(buf, '\0', doff);
                buf += doff;
                memcpy(buf, data->data, data->size);
            }
        } else {
            /* Preserve the first doff bytes. */
            memcpy(buf, olddata, doff);
            buf += doff;
            olddata += doff;
            /* Copy in the new bytes, if needed. */
            if (add_bytes) {
                memcpy(buf, data->data, data->size);
                buf += data->size;
                add_bytes = 0;
            }
            /* Skip dlen bytes. */
            if (doff + dlen < old_hdr->size) {
                olddata += dlen;
                memcpy(buf, olddata, old_hdr->size - doff - dlen);
                dlen = 0;
            } else
                /*
                 * The data to be removed spills over onto the
                 * following page(s).  Adjust dlen to account
                 * for the bytes removed from this page.
                 */
                dlen = doff + dlen - old_hdr->size;
            doff = 0;
        }
        buf = t_data.data;

        /* Delete the old data, after logging it. */
        old_size = DB_ALIGN(old_hdr->size + HEAP_HDRSIZE(old_hdr), sizeof(uint32_t));
        if (old_size < sizeof(HEAPSPLITHDR))
            old_size = sizeof(HEAPSPLITHDR);
        if (DBC_LOGGING(dbc)) {
            hdr_dbt.data = old_hdr;
            hdr_dbt.size = HEAP_HDRSIZE(old_hdr);
            log_dbt.data = (uint8_t *)old_hdr + hdr_dbt.size;
            log_dbt.size = DB_ALIGN(old_hdr->size, sizeof(uint32_t));
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_REM_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, old_size, &hdr_dbt, &log_dbt,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));
        ret = __heap_ditem(dbc, cp->common.page, cp->common.indx, old_size);
        if (ret != 0)
            goto err;

        if (left == 0)
            /*
             * We've finished writing the new record, we're just
             * cleaning up the old record now.
             */
            goto next_pg;

        if (data_size == 0 && !IS_FIRST) {
            /*
             * This piece is being completely removed.  We need to
             * adjust the header of the previous piece now.
             */
            ACQUIRE_CUR(dbc, DB_LOCK_WRITE, last_rid.pgno, 0, DB_MPOOL_DIRTY, ret);
            if (ret != 0)
                goto err;

            cp->common.indx = last_rid.indx;
            old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));

            if (DBC_LOGGING(dbc)) {
                old_size = DB_ALIGN(old_hdr->size + HEAP_HDRSIZE(old_hdr), sizeof(uint32_t));
                hdr_dbt.data = old_hdr;
                hdr_dbt.size = HEAP_HDRSIZE(old_hdr);
                log_dbt.data = (uint8_t *)old_hdr + hdr_dbt.size;
                log_dbt.size = DB_ALIGN(old_hdr->size, sizeof(uint32_t));
                if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_REM_HEAP,
                                             cp->common.pgno, (uint32_t)cp->common.indx, old_size, &hdr_dbt,
                                             &log_dbt, page_lsn_ref(cp->common.page))) != 0)
                    goto err;
            } else
                lsn_set_not_logged(page_lsn_ref(cp->common.page));

            ((HEAPSPLITHDR *)old_hdr)->nextpg = next_rid.pgno;
            ((HEAPSPLITHDR *)old_hdr)->nextindx = next_rid.indx;

            if (DBC_LOGGING(dbc)) {
                if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP,
                                             cp->common.pgno, (uint32_t)cp->common.indx, old_size, &hdr_dbt,
                                             &log_dbt, page_lsn_ref(cp->common.page))) != 0)
                    goto err;
            } else
                lsn_set_not_logged(page_lsn_ref(cp->common.page));

            DISCARD(dbc, cp->common.page, cp->common.lock, 1, ret);

            goto next_pg;
        }

        /* Set up the header for the new record. */
        memset(&new_hdr, 0, sizeof(HEAPSPLITHDR));
        new_hdr.std_hdr.flags = HEAP_RECSPLIT;
        /*
         * If next_rid.pgno == PGNO_INVALID and there's still more data,
         * we'll come back and correct the header once we know where the
         * next piece lives.
         */
        new_hdr.nextpg = next_rid.pgno;
        new_hdr.nextindx = next_rid.indx;
        /*
         * Figure out how much we can fit on the page, rounding down to
         * a multiple of 4.  If we will have to expand the offset table,
         * account for that. It needs to be enough to at least fit the
         * split header.
         */
        size = HEAP_FREESPACE(dbp, cp->common.page);
        if (page_get_entries(cp->common.page) == 0 || cp->common.indx > HEAP_HIGHINDX(cp->common.page))
            size -= sizeof(db_indx_t);
        /* Round down to a multiple of 4. */
        size = DB_ALIGN(size - sizeof(uint32_t) + 1, sizeof(uint32_t));
        DB_ASSERT(dbp->env, size >= sizeof(HEAPSPLITHDR));

        /*
         * We try to fill the page, but cannot write more than
         * t_data.size bytes, that's all we have in-memory.
         */
        new_hdr.std_hdr.size = (uint16_t)(size - sizeof(HEAPSPLITHDR));
        if (new_hdr.std_hdr.size > data_size)
            new_hdr.std_hdr.size = data_size;
        if (new_hdr.std_hdr.size >= left) {
            new_hdr.std_hdr.size = left;
            new_hdr.std_hdr.flags |= HEAP_RECLAST;
            new_hdr.nextpg = PGNO_INVALID;
            new_hdr.nextindx = 0;
        }
        if (IS_FIRST) {
            new_hdr.std_hdr.flags |= HEAP_RECFIRST;
            new_hdr.tsize = left;
        }

        /* Now write the new data to the page. */
        t_data.size = new_hdr.std_hdr.size;
        hdr_dbt.data = &new_hdr;
        hdr_dbt.size = sizeof(HEAPSPLITHDR);
        /* Log the write. */
        if (DBC_LOGGING(dbc)) {
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, size, &hdr_dbt, &t_data,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));
        ret = __heap_pitem(dbc, (PAGE *)cp->common.page, cp->common.indx, size, &hdr_dbt, &t_data);
        if (ret != 0)
            goto err;

        left -= new_hdr.std_hdr.size;
        /*
         * If any data couldn't fit on this page, it has to go onto the
         * next.  Copy it to the front of the buffer and it will be
         * preserved in the next loop.
         */
        if (new_hdr.std_hdr.size < data_size) {
            remaining = data_size - new_hdr.std_hdr.size;
            memmove(buf, buf + new_hdr.std_hdr.size, remaining);
        }

        /*
         * Remember this piece's RID, we may need to update the header
         * if the next data piece is removed, or if this is the final
         * piece and we add data to the end of the record.
         */
next_pg:
        last_rid.pgno = cp->common.pgno;
        last_rid.indx = cp->common.indx;
        /* Get the next page, if any. */
        if (next_rid.pgno != PGNO_INVALID) {
            ACQUIRE_CUR(dbc, DB_LOCK_WRITE, next_rid.pgno, 0, DB_MPOOL_DIRTY, ret);
            if (ret != 0)
                goto err;
            cp->common.indx = next_rid.indx;
            old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));
            DB_ASSERT(dbp->env, HEAP_HIGHINDX(cp->common.page) <= cp->common.indx);
            DB_ASSERT(dbp->env, f8_isset((old_hdr)->flags, HEAP_RECSPLIT));
        } else {
            /* Discard the page and drop the lock, txn-ally. */
            DISCARD(dbc, cp->common.page, cp->common.lock, 1, ret);
            if (ret != 0)
                goto err;
            break;
        }
    }

    /*
     * If there is more work to do, let heapc_split do it.  After
     * heapc_split returns we need to update nextpg and nextindx in the
     * header of the last piece we wrote above.
     *
     * For logging purposes, we "delete" the old record and then "add" the
     * record.  This makes redo/undo work as-is, but we won't actually
     * delete and re-add the record.
     */
    if (left > 0) {
        memset(&t_key, 0, sizeof(struct db_dbt));
        t_key.size = t_key.ulen = sizeof(struct db_heap_rid);
        t_key.data = &next_rid;
        t_key.flags = DB_DBT_USERMEM;
        t_data.size = left;
        ret = __heapc_split(dbc, &t_key, &t_data, 0);
        if (ret != 0)
            goto err;

        ACQUIRE_CUR(dbc, DB_LOCK_WRITE, last_rid.pgno, 0, DB_MPOOL_DIRTY, ret);
        if (ret != 0)
            goto err;

        cp->common.indx = last_rid.indx;
        old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));

        if (DBC_LOGGING(dbc)) {
            old_size = DB_ALIGN(old_hdr->size + HEAP_HDRSIZE(old_hdr), sizeof(uint32_t));
            hdr_dbt.data = old_hdr;
            hdr_dbt.size = HEAP_HDRSIZE(old_hdr);
            log_dbt.data = (uint8_t *)old_hdr + hdr_dbt.size;
            log_dbt.size = DB_ALIGN(old_hdr->size, sizeof(uint32_t));
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_REM_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, old_size, &hdr_dbt, &log_dbt,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));

        ((HEAPSPLITHDR *)old_hdr)->nextpg = next_rid.pgno;
        ((HEAPSPLITHDR *)old_hdr)->nextindx = next_rid.indx;

        if (DBC_LOGGING(dbc)) {
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, old_size, &hdr_dbt, &log_dbt,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));

        DISCARD(dbc, cp->common.page, cp->common.lock, 1, ret);
    }

err:
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    if (buf != NULL)
        free(buf);
    return ret;
}

/*
 *	 Move data from a too-full page to a new page.  The old data page must
 *	 be write locked before calling this method.
 */
static int __heapc_reloc(DBC *dbc, struct db_dbt *data)
{
    struct db_dbt hdr_dbt, log_dbt, t_data, t_key;
    struct db_heap_rid last_rid, next_rid;
    HEAPSPLITHDR new_hdr;
    int is_first, ret;
    uint32_t left, old_size, size;

    struct db *dbp = dbc->dbp;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    HEAPHDR *old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));
    memset(&hdr_dbt, 0, sizeof(struct db_dbt));
    memset(&log_dbt, 0, sizeof(struct db_dbt));

    /*
     * We are updating an existing record, which will grow into a split
     * record.  The strategy is to overwrite the existing record (or each
     * piece of the record if the record is already split.)  If the new
     * record is shorter than the old, delete any extra pieces.  If the new
     * record is longer than the old, use heapc_split() to write the extra
     * data.
     *
     * We start each loop with t_data.data positioned to the next byte to be
     * written, old_hdr pointed at the header for the old record and the
     * necessary page write locked in cp->page.
     */
    is_first = 1;
    left = data->size;
    memset(&t_data, 0, sizeof(struct db_dbt));
    t_data.data = data->data;
    for (;;) {
        /* Figure out if we have a next piece. */
        if (f8_isset((old_hdr)->flags, HEAP_RECSPLIT)) {
            next_rid.pgno = ((HEAPSPLITHDR *)old_hdr)->nextpg;
            next_rid.indx = ((HEAPSPLITHDR *)old_hdr)->nextindx;
        } else {
            next_rid.pgno = PGNO_INVALID;
            next_rid.indx = 0;
        }

        /* Delete the old data, after logging it. */
        old_size = DB_ALIGN(old_hdr->size + HEAP_HDRSIZE(old_hdr), sizeof(uint32_t));
        if (old_size < sizeof(HEAPSPLITHDR))
            old_size = sizeof(HEAPSPLITHDR);
        if (DBC_LOGGING(dbc)) {
            hdr_dbt.data = old_hdr;
            hdr_dbt.size = HEAP_HDRSIZE(old_hdr);
            log_dbt.data = (uint8_t *)old_hdr + hdr_dbt.size;
            log_dbt.size = DB_ALIGN(old_hdr->size, sizeof(uint32_t));
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_REM_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, old_size, &hdr_dbt, &log_dbt,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));
        ret = __heap_ditem(dbc, cp->common.page, cp->common.indx, old_size);
        if (ret != 0)
            goto err;

        if (left == 0)
            /*
             * We've finished writing the new record, we're just
             * cleaning up the old record now.
             */
            goto next_pg;

        /* Set up the header for the new record. */
        memset(&new_hdr, 0, sizeof(HEAPSPLITHDR));
        new_hdr.std_hdr.flags = HEAP_RECSPLIT;
        /* We'll set this later if next_rid.pgno == PGNO_INVALID. */
        new_hdr.nextpg = next_rid.pgno;
        new_hdr.nextindx = next_rid.indx;
        /*
         * Figure out how much we can fit on the page, rounding down to
         * a multiple of 4.  If we will have to expand the offset table,
         * account for that.It needs to be enough to at least fit the
         * split header.
         */
        size = HEAP_FREESPACE(dbp, cp->common.page);
        if (page_get_entries(cp->common.page) == 0 || cp->common.indx > HEAP_HIGHINDX(cp->common.page))
            size -= sizeof(db_indx_t);
        /* Round down to a multiple of 4. */
        size = DB_ALIGN(size - sizeof(uint32_t) + 1, sizeof(uint32_t));
        DB_ASSERT(dbp->env, size >= sizeof(HEAPSPLITHDR));
        new_hdr.std_hdr.size = (uint16_t)(size - sizeof(HEAPSPLITHDR));
        if (new_hdr.std_hdr.size >= left) {
            new_hdr.std_hdr.size = left;
            new_hdr.std_hdr.flags |= HEAP_RECLAST;
            new_hdr.nextpg = PGNO_INVALID;
            new_hdr.nextindx = 0;
        }
        if (is_first) {
            new_hdr.std_hdr.flags |= HEAP_RECFIRST;
            new_hdr.tsize = left;
            is_first = 0;
        }

        /* Now write the new data to the page. */
        t_data.size = new_hdr.std_hdr.size;
        hdr_dbt.data = &new_hdr;
        hdr_dbt.size = sizeof(HEAPSPLITHDR);
        /* Log the write. */
        if (DBC_LOGGING(dbc)) {
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, size, &hdr_dbt, &t_data,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));
        ret = __heap_pitem(dbc, (PAGE *)cp->common.page, cp->common.indx, size, &hdr_dbt, &t_data);
        if (ret != 0)
            goto err;

        left -= new_hdr.std_hdr.size;
        t_data.data = (uint8_t *)(t_data.data) + new_hdr.std_hdr.size;

        /* Get the next page, if any. */
next_pg:
        if (next_rid.pgno != PGNO_INVALID) {
            ACQUIRE_CUR(dbc, DB_LOCK_WRITE, next_rid.pgno, 0, DB_MPOOL_DIRTY, ret);
            if (ret != 0)
                goto err;
            cp->common.indx = next_rid.indx;
            old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));
        } else {
            /*
             * Remember the final piece's RID, we may need to update
             * the header after writing the rest of the record.
             */
            last_rid.pgno = cp->common.pgno;
            last_rid.indx = cp->common.indx;
            /* Discard the page and drop the lock, txn-ally. */
            DISCARD(dbc, cp->common.page, cp->common.lock, 1, ret);
            if (ret != 0)
                goto err;
            break;
        }
    }

    /*
     * If there is more work to do, let heapc_split do it.  After
     * heapc_split returns we need to update nextpg and nextindx in the
     * header of the last piece we wrote above.
     *
     * For logging purposes, we "delete" the old record and then "add" the
     * record.  This makes redo/undo work as-is, but we won't actually
     * delete and re-add the record.
     */
    if (left > 0) {
        memset(&t_key, 0, sizeof(struct db_dbt));
        t_key.size = t_key.ulen = sizeof(struct db_heap_rid);
        t_key.data = &next_rid;
        t_key.flags = DB_DBT_USERMEM;
        t_data.size = left;
        ret = __heapc_split(dbc, &t_key, &t_data, 0);
        if (ret != 0)
            goto err;

        ACQUIRE_CUR(dbc, DB_LOCK_WRITE, last_rid.pgno, 0, DB_MPOOL_DIRTY, ret);
        if (ret != 0)
            goto err;

        cp->common.indx = last_rid.indx;
        old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));

        if (DBC_LOGGING(dbc)) {
            old_size = DB_ALIGN(old_hdr->size + HEAP_HDRSIZE(old_hdr), sizeof(uint32_t));
            hdr_dbt.data = old_hdr;
            hdr_dbt.size = HEAP_HDRSIZE(old_hdr);
            log_dbt.data = (uint8_t *)old_hdr + hdr_dbt.size;
            log_dbt.size = DB_ALIGN(old_hdr->size, sizeof(uint32_t));
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_REM_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, old_size, &hdr_dbt, &log_dbt,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));

        ((HEAPSPLITHDR *)old_hdr)->nextpg = next_rid.pgno;
        ((HEAPSPLITHDR *)old_hdr)->nextindx = next_rid.indx;

        if (DBC_LOGGING(dbc)) {
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP, cp->common.pgno,
                                         (uint32_t)cp->common.indx, old_size, &hdr_dbt, &log_dbt,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));

        DISCARD(dbc, cp->common.page, cp->common.lock, 1, ret);
    }

err:
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    return ret;
}

/*
 * Put using a cursor.  If the given key exists, update the associated data.  If
 * the given key does not exsist, return an error.
 */
static int __heapc_put(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags, db_pgno_t *pgnop)
{
    struct db_dbt hdr_dbt, log_dbt, new_data;
    HEAPHDR hdr, *old_hdr;
    db_pgno_t region_pgno;
    int oldspace, ret, space, t_ret;
    uint32_t data_size, dlen, new_size, old_flags, old_size, tot_size;
    uint8_t *buf, *olddata, *src, *dest;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    PAGE *rpage = NULL;
    buf = dest = src = NULL;
    dlen = 0;

    if (flags != DB_CURRENT) {
        /* We're going to write following the get, so use RMW. */
        old_flags = dbc->flags;
        f_set(&dbc->flags, DBC_RMW);
        ret = __heapc_get(dbc, key, data, DB_SET, pgnop);
        f_clear(&key->flags, DB_DBT_ISSET);
        dbc->flags = old_flags;
        DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
        if (ret != 0)
            return ret;
        else if (flags == DB_NOOVERWRITE)
            return DB_KEYEXIST;
        ret = __memp_dirty(mpf, &cp->common.page, dbc->thread_info, dbc->txn, dbc->priority, 0);
        if (ret != 0)
            return ret;
    } else {
        /* We have a read lock, but need a write lock. */
        if (STD_LOCKING(dbc) && cp->common.lock_mode != DB_LOCK_WRITE &&
            (ret = __db_lget(dbc, LCK_COUPLE, cp->common.pgno, DB_LOCK_WRITE, 0, &cp->common.lock)) != 0)
            return ret;

        if ((ret = __memp_fget(mpf, &cp->common.pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                               &cp->common.page)) != 0)
            return ret;
    }

    /* We've got the page locked and stored in cp->page. */
    HEAP_CALCSPACEBITS(dbp, HEAP_FREESPACE(dbp, cp->common.page), oldspace);

    /*
     * Figure out the spacing issue.  There is a very rare corner case where
     * we don't have enough space on the page to expand the data. Splitting
     * the record results in a larger header, if the page is jam packed
     * there might not be room for the larger header.
     *
     * hdr->size is the size of the stored data, it doesn't include any
     * padding.
     */
    old_hdr = (HEAPHDR *)(p_entry(dbp, cp->common.page, cp->common.indx));
    /* Need data.size + header size, 4-byte aligned. */
    old_size = DB_ALIGN(old_hdr->size + HEAP_HDRSIZE(old_hdr), sizeof(uint32_t));
    if (old_size < sizeof(HEAPSPLITHDR))
        old_size = sizeof(HEAPSPLITHDR);
    if (f_isset(data->flags, DB_DBT_PARTIAL)) {
        if (f8_isset((old_hdr)->flags, HEAP_RECSPLIT))
            tot_size = ((HEAPSPLITHDR *)old_hdr)->tsize;
        else
            tot_size = old_hdr->size;
        if (tot_size < data->doff) {
            /* Post-pending */
            dlen = data->dlen;
            data_size = data->doff + data->size;
        } else {
            if (tot_size - data->doff < data->dlen)
                dlen = tot_size - data->doff;
            else
                dlen = data->dlen;
            data_size = tot_size - dlen + data->size;
        }
    } else
        data_size = data->size;
    new_size = DB_ALIGN(data_size + sizeof(HEAPHDR), sizeof(uint32_t));
    if (new_size < sizeof(HEAPSPLITHDR))
        new_size = sizeof(HEAPSPLITHDR);

    /* Check whether we actually have enough space on this page. */
    if (f8_isset((old_hdr)->flags, HEAP_RECSPLIT) ||
        (new_size > old_size && new_size - old_size > HEAP_FREESPACE(dbp, cp->common.page))) {
        /*
         * We've got to split the record, not enough room on the
         * page.  Splitting the record will remove old_size bytes and
         * introduce at least sizeof(HEAPSPLITHDR).
         */
        if (f_isset(data->flags, DB_DBT_PARTIAL))
            return (__heapc_reloc_partial(dbc, data));
        else
            return (__heapc_reloc(dbc, data));
    }

    memset(&new_data, 0, sizeof(struct db_dbt));
    new_data.size = data_size;
    if (f_isset(data->flags, DB_DBT_PARTIAL)) {
        /*
         * Before replacing the old data, we need to use it to build the
         * new data.
         */
        ret = __os_malloc(dbp->env, data_size, &buf);
        if (ret != 0)
            goto err;
        new_data.data = buf;

        /*
         * Preserve data->doff bytes at the start, or all of the old
         * record plus padding, if post-pending.
         */
        olddata = (uint8_t *)old_hdr + sizeof(HEAPHDR);
        if (data->doff > old_hdr->size) {
            memcpy(buf, olddata, old_hdr->size);
            buf += old_hdr->size;
            memset(buf, '\0', data->doff - old_hdr->size);
            buf += data->doff - old_hdr->size;
        } else {
            memcpy(buf, olddata, data->doff);
            buf += data->doff;
        }

        /* Now copy in the user's data. */
        memcpy(buf, data->data, data->size);
        buf += data->size;

        /* Fill in remaining data from the old record, skipping dlen. */
        if (data->doff < old_hdr->size) {
            olddata += data->doff + data->dlen;
            memcpy(buf, olddata, old_hdr->size - data->doff - data->dlen);
        }
    } else {
        new_data.data = data->data;
    }

    /*
     * Do the update by deleting the old record and writing the new
     * record.  Start by logging the entire operation.
     */
    memset(&hdr, 0, sizeof(HEAPHDR));
    hdr.size = data_size;
    if (DBC_LOGGING(dbc)) {
        hdr_dbt.data = old_hdr;
        hdr_dbt.size = HEAP_HDRSIZE(old_hdr);
        log_dbt.data = (uint8_t *)old_hdr + hdr_dbt.size;
        log_dbt.size = DB_ALIGN(old_hdr->size, sizeof(uint32_t));
        if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_REM_HEAP, cp->common.pgno,
                                     (uint32_t)cp->common.indx, old_size, &hdr_dbt, &log_dbt,
                                     page_lsn_ref(cp->common.page))) != 0)
            goto err;
        hdr_dbt.data = &hdr;
        hdr_dbt.size = HEAP_HDRSIZE(&hdr);
        if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP, cp->common.pgno,
                                     (uint32_t)cp->common.indx, new_size, &hdr_dbt, &new_data,
                                     page_lsn_ref(cp->common.page))) != 0)
            goto err;
    } else
        lsn_set_not_logged(page_lsn_ref(cp->common.page));

    ret = __heap_ditem(dbc, cp->common.page, cp->common.indx, old_size);
    if (ret != 0)
        goto err;
    hdr_dbt.data = &hdr;
    hdr_dbt.size = HEAP_HDRSIZE(&hdr);
    ret = __heap_pitem(dbc, (PAGE *)cp->common.page, cp->common.indx, new_size, &hdr_dbt, &new_data);
    if (ret != 0)
        goto err;

    /* Check whether we need to update the space bitmap. */
    HEAP_CALCSPACEBITS(dbp, HEAP_FREESPACE(dbp, cp->common.page), space);

    if (space != oldspace) {
        /* Get the region page with an exclusive latch. */
        region_pgno = HEAP_REGION_PGNO(dbp, cp->common.pgno);

        if ((ret = __memp_fget(mpf, &region_pgno, dbc->thread_info, NULL, DB_MPOOL_DIRTY,
                               &rpage)) != 0)
            goto err;

        HEAP_SETSPACE(dbp, rpage, cp->common.pgno - region_pgno - 1, space);
    }

err:
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    if (rpage != NULL && (t_ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;
    if (f_isset(data->flags, DB_DBT_PARTIAL))
        free(new_data.data);

    if (ret != 0 && lock_isset(&cp->common.lock))
        (void)__TLPUT(dbc, cp->common.lock);

    return ret;
}

/*
 *	Return a page with sufficient free space.  The page will be write locked
 *	and marked dirty.
 */
static int __heap_getpage(DBC *dbc, uint32_t size, uint8_t *avail)
{
    DBMETA *meta;
    struct db_lock meta_lock;
    struct db_lsn meta_lsn;
    HEAPPG *rpage;
    db_pgno_t data_pgno, meta_pgno, region_pgno, start_region;
    int i, lk_mode, max, p, ret, space, start, t_ret;

    lock_init(&meta_lock);
    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    HEAP *h = dbp->heap_internal;
    start_region = region_pgno = h->curregion;
    max = HEAP_REGION_SIZE(dbp);
    i = ret = t_ret = 0;

    /*
     * The algorithm for finding a page:
     *
     * Look in the space bitmap of the current region page for a data page
     * with at least size bytes free.  Once we find a page, try to lock it
     * and if we get the lock we're done.
     *
     * Don't wait for a locked region page, just move on to the next region
     * page, creating it if it doesn't exist.  If the size of the heap
     * database is not constrained, just keep creating regions and extending
     * the database until we find a page with space.  If the database size
     * is constrained, loop back to the first region page from the final
     * region page.  If we wind up making it all the way back to where our
     * search began, we need to start waiting for locked region pages.  If
     * we finish another loop through the database waiting for every region
     * page, we know there's no room.
     */

    /*
     * Figure out the % of the page the data will occupy and translate that
     * to the relevant bit-map value we need to look for.
     */
    HEAP_CALCSPACEBITS(dbp, size, space);

    /*
     * Get the current region page, with a shared latch.  On the first loop
     * through a fixed size database, we move on to the next region if the
     * page is locked.  On the second loop, we wait for locked region
     * pages.  If the database isn't fixed size, we never wait, we'll
     * eventually get to use one of the region pages we create.
     */
    lk_mode = DB_MPOOL_TRY;
find:
    while ((ret = __memp_fget(mpf, &region_pgno, dbc->thread_info, NULL, lk_mode, &rpage)) != 0 ||
           heap_page_get_type(rpage) != P_IHEAP) {
        if (ret == DB_LOCK_NOTGRANTED)
            goto next_region;
        if (ret != 0 && ret != DB_PAGE_NOTFOUND)
            return ret;
        /*
         * The region page doesn't exist, or hasn't been initialized,
         * create it, then try again.  If the page exists, we have to
         * drop it before initializing the region.
         */
        if (ret == 0 && (ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority)) != 0)
            return ret;

        ret = __heap_create_region(dbc, region_pgno);
        if (ret != 0)
            return ret;
    }

    start = h->curpgindx;
    /*
     * If this is the last region page in a fixed size db, figure out the
     * maximum pgno in the bitmap.
     */
    if (region_pgno + max > h->maxpgno)
        max = h->maxpgno - region_pgno;
    /*
     * Look in the bitmap for a page with sufficient free space.  We use i
     * in a slightly strange way.  Because the 2-bits in the bitmap are only
     * an estimate, there is a chance the data won't fit on the page we
     * choose.  In that case, we re-start the process and want to be able to
     * resume this loop where we left off.
     */
    for (; i < max; i++) {
        p = start + i;
        if (p >= max)
            p -= max;
        if ((*avail = heap_page_space(dbp, rpage, p)) > space)
            continue;
        data_pgno = region_pgno + p + 1;
        ACQUIRE_CUR(dbc, DB_LOCK_WRITE, data_pgno, DB_LOCK_NOWAIT, 0, ret);
        /*
         * If we have the lock and the page or have the lock and need to
         * create the page, we're good.  If we don't have the lock, try
         * to find different page.
         */
        if (ret == 0 || ret == DB_PAGE_NOTFOUND)
            break;
        else if (ret == DB_LOCK_NOTGRANTED || ret == DB_LOCK_DEADLOCK) {
            ret = 0;
            continue;
        } else
            goto err;
    }

    /*
     * Keep a worst case range of highest used page in the region.
     */
    if (i < max && data_pgno > rpage->high_pgno) {
        if ((ret = __memp_dirty(mpf, &rpage, dbc->thread_info, NULL, dbc->priority, 0)) != 0)
            goto err;
        /* We might have blocked, check again */
        if (data_pgno > rpage->high_pgno)
            rpage->high_pgno = data_pgno;
    }

    /* Done with the region page, even if we didn't find a page. */
    ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority);
    if (ret != 0) {
        /* Did not read the data page, so we can release its lock. */
        DISCARD(dbc, cp->common.page, cp->common.lock, 0, t_ret);
        goto err;
    }
    rpage = NULL;

    if (i >= max) {
        /*
         * No free pages on this region page, advance to the next region
         * page.  If we're at the end of a fixed size heap db, loop
         * around to the first region page.  There is not currently a
         * data page locked.
         */
next_region:
        region_pgno += HEAP_REGION_SIZE(dbp) + 1;

        if (region_pgno > h->maxpgno)
            region_pgno = FIRST_HEAP_RPAGE;

        if (region_pgno == start_region) {
            /*
             * We're in a fixed size db and we've looped through all
             * region pages.
             */

            if (lk_mode == DB_MPOOL_TRY) {
                /*
                 * We may have missed a region page with room,
                 * because we didn't wait for locked pages.  Try
                 * another loop, waiting for all pages.
                 */
                lk_mode = 0;
            } else {
                /*
                 * We've seen every region page, because we
                 * waited for all pages.  No room.
                 */
                ret = DB_HEAP_FULL;
                goto err;
            }
        }

        h->curregion = region_pgno;
        h->curpgindx = 0;
        i = 0;
        goto find;
    }

    /*
     * At this point we have the page locked.  If we have the page, we need
     * to mark it dirty.  If we don't have the page (or if the page is
     * empty) we need to create and initialize it.
     */
    if (cp->common.pgno == PGNO_INVALID || page_get_pgno(cp->common.page) == PGNO_INVALID) {
        /*
         * The data page needs to be created and the metadata page needs
         * to be updated.  Once we get the metadata page, we must not
         * jump to err, the metadata page and lock are put back here.
         *
         * It is possible that the page was created by an aborted txn,
         * in which case the page exists but is all zeros.  We still
         * need to "create" it and log the creation.
         *
         */

        meta_pgno = PGNO_BASE_MD;
        if ((ret = __db_lget(dbc, LCK_ALWAYS, meta_pgno, DB_LOCK_WRITE, DB_LOCK_NOWAIT,
                             &meta_lock)) != 0) {
            /*
             * We don't want to block while having latched
             * a page off the end of file.  This could
             * get truncated by another thread and we
             * will deadlock.
             */
            p = cp->common.page != NULL;
            DISCARD(dbc, cp->common.page, cp->common.lock, 0, t_ret);
            if (t_ret != 0 || (ret != DB_LOCK_NOTGRANTED && ret != DB_LOCK_DEADLOCK))
                goto pg_err;
            if ((ret = __db_lget(dbc, LCK_ALWAYS, meta_pgno, DB_LOCK_WRITE, 0, &meta_lock)) != 0)
                goto pg_err;
            ACQUIRE_CUR(dbc, DB_LOCK_WRITE, data_pgno, 0, DB_MPOOL_CREATE, ret);
            /*
             * We can race, having read this page when it was
             * less than last_pgno but now an aborted
             * allocation can make this page beyond last_pgno
             * so we must free it. If we can't get the
             * lock on the page again, then some other
             * thread will handle the issue.
             */
            if (ret != 0) {
pg_err:
                if (p != 0) {
                    ACQUIRE_CUR(dbc, DB_LOCK_WRITE, data_pgno, 0, 0, t_ret);
                    if (t_ret == 0 && page_get_pgno(cp->common.page) == PGNO_INVALID) {
                        (void)__memp_fput(mpf, dbc->thread_info, cp->common.page, dbc->priority);
                        (void)__memp_fget(mpf, &data_pgno, dbc->thread_info, dbc->txn,
                                          DB_MPOOL_FREE, &cp->common.page);
                    }
                    (void)__LPUT(dbc, cp->common.lock);
                }
                (void)__LPUT(dbc, meta_lock);
                goto err;
            }
            /* Check if we lost a race. */
            if (page_get_pgno(cp->common.page) != PGNO_INVALID) {
                if ((ret = __LPUT(dbc, meta_lock)) != 0)
                    goto err;
                goto check;
            }
        }

        /*
         * Before creating a new page in this region, check that the
         * region page still exists.  By this point, the transaction
         * that created the region must have aborted or committed,
         * because we now hold the metadata lock.  If we can't get the
         * latch, the page must exist.
         */
        ret = __memp_fget(mpf, &region_pgno, dbc->thread_info, NULL, DB_MPOOL_TRY, &rpage);
        if (ret == DB_LOCK_NOTGRANTED)
            ret = 0;
        else if (ret != 0) {
            /*
             * Free up the metadata lock.  If this was an error
             * other than a missing region page, bail.
             */
            if ((t_ret = __LPUT(dbc, meta_lock)) != 0)
                ret = t_ret;
            if (ret != DB_PAGE_NOTFOUND)
                goto err;
            /*
             * The region no longer exists.  Release the page's lock
             * (we haven't created the page yet) and find a new page
             * on a different region.
             */
            DISCARD(dbc, cp->common.page, cp->common.lock, 0, t_ret);
            goto find;
        } else
            ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority);
        rpage = NULL;
        if (ret != 0)
            goto meta_unlock;

        if ((ret = __memp_fget(mpf, &meta_pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                               &meta)) != 0)
            goto err;

        /* Log the page creation.  Can't jump to err if it fails. */
        if (DBC_LOGGING(dbc))
            ret = __heap_pg_alloc_log(dbp, dbc->txn, dbmeta_lsn_ref(meta), 0, dbmeta_lsn_ref(meta), meta_pgno,
                                      data_pgno, (uint32_t)P_HEAP, meta->last_pgno);
        else
            lsn_set_not_logged(dbmeta_lsn_ref(meta));

        /*
         * We may have created a page earlier with a larger page number
         * check before updating the metadata page.
         */
        if (ret == 0 && data_pgno > meta->last_pgno)
            meta->last_pgno = data_pgno;
        meta_lsn = dbmeta_get_lsn(meta);

        if ((t_ret = __memp_fput(mpf, dbc->thread_info, meta, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
        meta = NULL;
        if (ret != 0)
            goto meta_unlock;

        /* If the page doesn't actually exist we need to create it. */
        if (cp->common.pgno == PGNO_INVALID) {
            cp->common.pgno = data_pgno;
            if ((ret = __memp_fget(mpf, &cp->common.pgno, dbc->thread_info, dbc->txn,
                                   DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &cp->common.page)) != 0)
                goto meta_unlock;
            DB_ASSERT(dbp->env, cp->common.pgno == data_pgno);
        } else if ((ret = __memp_dirty(mpf, &cp->common.page, dbc->thread_info, dbc->txn, dbc->priority,
                                       0)) != 0) {
            /* Did not read the page, so we can release the lock. */
            DISCARD(dbc, cp->common.page, cp->common.lock, 0, t_ret);
            goto meta_unlock;
        }

        /* Now that we have the page we initialize it and we're done. */
        page_init(cp->common.page, dbp->pgsize, cp->common.pgno, P_INVALID, P_INVALID, 0, P_HEAP);
        page_set_lsn(cp->common.page, meta_lsn);

meta_unlock:
        if ((t_ret = __TLPUT(dbc, meta_lock)) != 0 && ret == 0)
            ret = t_ret;
        if (ret != 0)
            goto err;
    } else {
        /* Check whether we actually have enough space on this page. */
check:
        if (size + sizeof(db_indx_t) > HEAP_FREESPACE(dbp, cp->common.page)) {
            /* Put back the page and lock, they were never used. */
            DISCARD(dbc, cp->common.page, cp->common.lock, 0, ret);
            if (ret != 0)
                goto err;

            /* Re-start the bitmap check on the next page. */
            i++;
            goto find;
        }

        ret = __memp_dirty(mpf, &cp->common.page, dbc->thread_info, dbc->txn, dbc->priority, 0);
        if (ret !=
            0) {
            /* Did not read the page, so we can release the lock. */
            DISCARD(dbc, cp->common.page, cp->common.lock, 0, t_ret);
            goto err;
        }
    }

    h->curpgindx = data_pgno - region_pgno - 1;
err:
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    if (rpage != NULL && (t_ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Add an item to a heap database.
 */
int __heap_append(DBC *dbc, struct db_dbt *key, struct db_dbt *data)
{
    struct db_dbt tmp_dbt;
    struct db_heap_rid rid;
    HEAPHDR hdr;
    db_pgno_t region_pgno;
    int ret, space, t_ret;
    uint8_t avail;
    uint32_t data_size;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    ret = t_ret = 0;
    HEAPPG *rpage = NULL;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;

    /* Need data.size + header size, 4-byte aligned. */
    if (f_isset(data->flags, DB_DBT_PARTIAL))
        data_size = DB_ALIGN(data->doff + data->size + sizeof(HEAPHDR), sizeof(uint32_t));
    else
        data_size = DB_ALIGN(data->size + sizeof(HEAPHDR), sizeof(uint32_t));

    if (data_size >= HEAP_MAXDATASIZE(dbp))
        return (__heapc_split(dbc, key, data, 1));
    else if (data_size < sizeof(HEAPSPLITHDR))
        data_size = sizeof(HEAPSPLITHDR);

    ret = __heap_getpage(dbc, data_size, &avail);
    if (ret != 0)
        goto err;

    db_indx_t indx = HEAP_FREEINDX(cp->common.page);
    memset(&hdr, 0, sizeof(HEAPHDR));
    hdr.size = data->size;
    if (f_isset(data->flags, DB_DBT_PARTIAL))
        hdr.size += data->doff;
    tmp_dbt.data = &hdr;
    tmp_dbt.size = sizeof(HEAPHDR);

    /* Log the write. */
    if (DBC_LOGGING(dbc)) {
        if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP, cp->common.pgno,
                                     (uint32_t)indx, data_size, &tmp_dbt, data, page_lsn_ref(cp->common.page))) !=
            0)
            goto err;
    } else
        lsn_set_not_logged(page_lsn_ref(cp->common.page));

    ret = __heap_pitem(dbc, (PAGE *)cp->common.page, indx, data_size, &tmp_dbt, data);
    if (ret != 0)
        goto err;

    rid.pgno = cp->common.pgno;
    rid.indx = indx;
    cp->common.indx = indx;

    /* Check whether we need to update the space bitmap. */
    HEAP_CALCSPACEBITS(dbp, HEAP_FREESPACE(dbp, cp->common.page), space);

    if (space != avail) {
        /* Get the region page with an exclusive latch. */
        region_pgno = HEAP_REGION_PGNO(dbp, cp->common.pgno);
        if ((ret = __memp_fget(mpf, &region_pgno, dbc->thread_info, NULL, DB_MPOOL_DIRTY,
                               &rpage)) != 0)
            goto err;

        heap_page_setspace(dbp, rpage, cp->common.pgno - region_pgno - 1, space);
    }

err:
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    if (rpage != NULL && (t_ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;

    if (cp->common.page != NULL) {
        DISCARD(dbc, cp->common.page, cp->common.lock, 1, t_ret);
        if (ret == 0)
            ret = t_ret;
    }

    if (ret == 0 && key != NULL)
        ret = __db_retcopy(dbp->env, key, &rid, DB_HEAP_RID_SZ, &dbc->rkey->data, &dbc->rkey->ulen);

    return ret;
}

static int __heapc_split(DBC *dbc, struct db_dbt *key, struct db_dbt *data, int is_first)
{
    struct db_dbt hdr_dbt, t_data;
    struct db_heap_rid rid;
    HEAPSPLITHDR hdrs;
    db_pgno_t region_pgno;
    int ret, spacebits, t_ret;
    uint32_t buflen, doff, left, size;
    uint8_t availbits, *buf;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    memset(&hdrs, 0, sizeof(HEAPSPLITHDR));
    memset(&t_data, 0, sizeof(struct db_dbt));
    hdrs.std_hdr.flags = HEAP_RECSPLIT | HEAP_RECLAST;

    doff = data->doff;
    HEAPPG *rpage = NULL;
    ret = t_ret = 0;
    db_indx_t indx = 0;
    buf = NULL;
    buflen = 0;

    /*
     * Write the record to multiple pages, in chunks starting from the end.
     * To reconstruct during a get we need the RID of the next chunk, so if
     * work our way from back to front during writing we always know the rid
     * of the "next" chunk, it's the chunk we just wrote.
     */
    t_data.data = (uint8_t *)data->data + data->size;
    left = data->size;
    if (f_isset(data->flags, DB_DBT_PARTIAL)) {
        left += data->doff;
    }
    hdrs.tsize = left;
    while (left > 0) {
        size = DB_ALIGN(left + sizeof(HEAPSPLITHDR), sizeof(uint32_t));
        if (size < sizeof(HEAPSPLITHDR))
            size = sizeof(HEAPSPLITHDR);

        if (size > HEAP_MAXDATASIZE(dbp))
            /*
             * Data won't fit on a single page, find one at least
             * 33% free.
             */
            size = DB_ALIGN(dbp->pgsize / 3, sizeof(uint32_t));
        else
            hdrs.std_hdr.flags |= HEAP_RECFIRST;

        ret = __heap_getpage(dbc, size, &availbits);
        if (ret != 0)
            return ret;

        /*
         * size is the total number of bytes being written to the page.
         * The header holds the size of the data being written.
         */
        if (f8_isset((&(hdrs.std_hdr))->flags, HEAP_RECFIRST)) {
            hdrs.std_hdr.size = left;
            /*
             * If we're called from heapc_reloc, we are only writing
             * a piece of the full record and shouldn't set
             * HEAP_RECFIRST.
             */
            if (!is_first)
                f8_clear(&(&(hdrs.std_hdr))->flags, HEAP_RECFIRST);
        } else {
            /*
             * Figure out how much room is on the page.  If we will
             * have to expand the offset table, account for that.
             */
            size = HEAP_FREESPACE(dbp, cp->common.page);
            if (page_get_entries(cp->common.page) == 0 || HEAP_FREEINDX(cp->common.page) > HEAP_HIGHINDX(cp->common.page))
                size -= sizeof(db_indx_t);
            /* Round down to a multiple of 4. */
            size = DB_ALIGN(size - sizeof(uint32_t) + 1, sizeof(uint32_t));
            DB_ASSERT(dbp->env, size >= sizeof(HEAPSPLITHDR));
            hdrs.std_hdr.size = (uint16_t)(size - sizeof(HEAPSPLITHDR));
        }

        /*
         * t_data.data points at the end of the data left to write.  Now
         * that we know how much we're going to write to this page, we
         * can adjust the pointer to point at the start of the data to
         * be written.
         *
         * If DB_DBT_PARTIAL is set, once data->data is exhausted, we
         * have to pad with data->doff bytes (or as much as can fit on
         * this page.)  left - doff gives the number of bytes to use
         * from data->data.  Once that can't fill t_data, we have to
         * start padding.
         */
        t_data.data = (uint8_t *)(t_data.data) - hdrs.std_hdr.size;
        DB_ASSERT(dbp->env, (f_isset(data->flags, DB_DBT_PARTIAL) || t_data.data >= data->data));
        t_data.size = hdrs.std_hdr.size;
        if (f_isset(data->flags, DB_DBT_PARTIAL) && t_data.size > left - doff) {
            if (buflen < t_data.size) {
                if (__os_realloc(dbp->env, t_data.size, &buf) != 0)
                    return ENOMEM;
                buflen = t_data.size;
            }
            /*
             * We have to figure out how much data remains.  left
             * includes doff, so we need (left - doff) bytes from
             * data.  We also need the amount of padding that can
             * fit on the page.  That's the amount we can fit on the
             * page minus the bytes we're taking from data.
            */
            t_data.data = buf;
            memset(buf, '\0', t_data.size - left + doff);
            buf += t_data.size - left + doff;
            memcpy(buf, data->data, left - doff);
            doff -= t_data.size - left + doff;
            buf = t_data.data;
        }
        hdr_dbt.data = &hdrs;
        hdr_dbt.size = sizeof(HEAPSPLITHDR);
        indx = HEAP_FREEINDX(cp->common.page);

        /* Log the write. */
        if (DBC_LOGGING(dbc)) {
            if ((ret = __heap_addrem_log(dbp, dbc->txn, page_lsn_ref(cp->common.page), 0, DB_ADD_HEAP, cp->common.pgno,
                                         (uint32_t)indx, size, &hdr_dbt, &t_data,
                                         page_lsn_ref(cp->common.page))) != 0)
                goto err;
        } else
            lsn_set_not_logged(page_lsn_ref(cp->common.page));

        ret = __heap_pitem(dbc, (PAGE *)cp->common.page, indx, size, &hdr_dbt, &t_data);
        if (ret != 0)
            goto err;
        f8_clear(&(&(hdrs.std_hdr))->flags, HEAP_RECLAST);
        left -= hdrs.std_hdr.size;

        /*
         * Save the rid where we just wrote, this is the "next"
         * chunk.
         */
        hdrs.nextpg = cp->common.pgno;
        hdrs.nextindx = indx;

        /* Check whether we need to update the space bitmap. */
        HEAP_CALCSPACEBITS(dbp, HEAP_FREESPACE(dbp, cp->common.page), spacebits);

        if (spacebits != availbits) {
            /* Get the region page with an exclusive latch. */
            region_pgno = HEAP_REGION_PGNO(dbp, cp->common.pgno);
            if ((ret = __memp_fget(mpf, &region_pgno, dbc->thread_info, NULL, DB_MPOOL_DIRTY,
                                   &rpage)) != 0)
                goto err;

            heap_page_setspace(dbp, rpage, cp->common.pgno - region_pgno - 1, spacebits);
            ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority);
            rpage = NULL;
            if (ret != 0)
                goto err;
        }
    }

    rid.pgno = cp->common.pgno;
    rid.indx = indx;
    cp->common.indx = indx;

err:
    if (rpage != NULL && (t_ret = __memp_fput(mpf, dbc->thread_info, rpage, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;
    if (cp->common.page != NULL) {
        DISCARD(dbc, cp->common.page, cp->common.lock, 1, t_ret);
        if (ret == 0)
            ret = t_ret;
    }
    if (buf != NULL)
        free(buf);

    if (ret == 0 && key != NULL)
        ret = __db_retcopy(dbp->env, key, &rid, DB_HEAP_RID_SZ, &dbc->rkey->data, &dbc->rkey->ulen);
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    return ret;
}

/*
 *	Put an item on a heap page.  Copy all bytes from the header (if any)
 *	first and then copy from data.
 */
int __heap_pitem(DBC *dbc, PAGE *pagep, uint32_t indx, uint32_t nbytes, struct db_dbt *hdr, struct db_dbt *data)
{

    struct db *dbp = dbc->dbp;

    DB_ASSERT(dbp->env, page_get_type(pagep) == P_HEAP);
    DB_ASSERT(dbp->env, IS_DIRTY(pagep));
    DB_ASSERT(dbp->env, nbytes == DB_ALIGN(nbytes, sizeof(uint32_t)));
    DB_ASSERT(dbp->env, DB_ALIGN(((HEAPHDR *)hdr->data)->size, sizeof(uint32_t)) >= data->size);
    DB_ASSERT(dbp->env, nbytes >= hdr->size + data->size);

    /*
     * We're writing data either as a result of struct db->put or as a result of
     * undo-ing a delete.	If we're undo-ing a delete we just need to write
     * the bytes from hdr to the page.  Otherwise, we need to construct a
     * heap header, etc.
     */
    HEAP_OFFSETTBL(dbp, pagep)[indx] = page_get_hf_offset(pagep) - nbytes;
    uint8_t *buf = p_entry(dbp, pagep, indx);
    DB_ASSERT(dbp->env, buf > (uint8_t *)&HEAP_OFFSETTBL(dbp, pagep)[indx]);

    if (hdr != NULL) {
        memcpy(buf, hdr->data, hdr->size);
        buf += hdr->size;
    }
    if (f_isset(data->flags, DB_DBT_PARTIAL)) {
        memset(buf, 0, data->doff);
        buf += data->doff;
    }
    memcpy(buf, data->data, data->size);

    /*
     * Update data page header.  If DEBUG/DIAGNOSTIC is set, the page might
     * be filled with 0xdb, so we can't just look for a 0 in the offset
     * table.  We used the first available index, so start there and scan
     * forward.  If the table is full, the first available index is the
     * highest index plus one.
     */
    if (indx > HEAP_HIGHINDX(pagep)) {
        if (page_get_entries(pagep) == 0)
            HEAP_FREEINDX(pagep) = 0;
        else if (HEAP_FREEINDX(pagep) >= indx) {
            if (indx > (uint32_t)HEAP_HIGHINDX(pagep) + 1)
                HEAP_FREEINDX(pagep) = HEAP_HIGHINDX(pagep) + 1;
            else
                HEAP_FREEINDX(pagep) = indx + 1;
        }
        while (++HEAP_HIGHINDX(pagep) < indx)
            HEAP_OFFSETTBL(dbp, pagep)[HEAP_HIGHINDX(pagep)] = 0;
    } else {
        for (; indx <= HEAP_HIGHINDX(pagep); indx++)
            if (HEAP_OFFSETTBL(dbp, pagep)[indx] == 0)
                break;
        HEAP_FREEINDX(pagep) = indx;
    }
    page_sub_hf_offset(pagep, nbytes);
    page_postinc_entries(pagep);

    return 0;
}

/*
 *      Duplicate a heap cursor, such that the new one holds appropriate
 *      locks for the position of the original.
 */
int __heapc_dup(DBC *orig_dbc, DBC *new_dbc)
{

    HEAP_CURSOR *orig = (HEAP_CURSOR *)orig_dbc->internal;
    HEAP_CURSOR *new = (HEAP_CURSOR *)new_dbc->internal;
    new->flags = orig->flags;
    return 0;
}

/*
 *      Get a heap split record.  The page pointed to by the cursor must
 *	be the first segment of this record.
 */
int __heapc_gsplit(DBC *dbc, struct db_dbt *dbt, void **bpp, uint32_t *bpsz)
{
    struct db_heap_rid rid;
    struct db_lock data_lock;
    db_indx_t bytes;
    uint32_t curoff, needed, start, tlen;
    uint8_t *p, *src;
    int putpage, ret, t_ret;

    lock_init(&data_lock);
    struct db *dbp = dbc->dbp;
    ENV *env = dbp->env;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;
    putpage = FALSE;
    ret = 0;

    /*
     * We should have first page, locked already in cursor.  Get the
     * record id out of the cursor and set up local variables.
     */
    DB_ASSERT(env, cp->common.page != NULL);
    rid.pgno = cp->common.pgno;
    rid.indx = cp->common.indx;
    HEAPPG *dpage = cp->common.page;
    HEAPSPLITHDR *hdr = (HEAPSPLITHDR *)heap_page_entry(dbp, dpage, rid.indx);
    DB_ASSERT(env, hdr->tsize != 0);
    tlen = hdr->tsize;

    /*
     * If we doing a partial retrieval, figure out how much we are
     * actually going to get.
     */
    if (f_isset(dbt->flags, DB_DBT_PARTIAL)) {
        start = dbt->doff;
        if (start > tlen)
            needed = 0;
        else if (dbt->dlen > tlen - start)
            needed = tlen - start;
        else
            needed = dbt->dlen;
    } else {
        start = 0;
        needed = tlen;
    }

    /*
     * If the caller has not requested any data, return success. This
     * "early-out" also avoids setting up the streaming optimization when
     * no page would be retrieved. If it were removed, the streaming code
     * should only initialize when needed is not 0.
     */
    if (needed == 0) {
        dbt->size = 0;
        return 0;
    }

    /*
     * Check if the buffer is big enough; if it is not and we are
     * allowed to malloc space, then we'll malloc it.  If we are
     * not (DB_DBT_USERMEM), then we'll set the dbt and return
     * appropriately.
     */
    if (f_isset(dbt->flags, DB_DBT_USERCOPY))
        goto skip_alloc;

    /* Allocate any necessary memory. */
    if (f_isset(dbt->flags, DB_DBT_USERMEM)) {
        if (needed > dbt->ulen) {
            dbt->size = needed;
            return DB_BUFFER_SMALL;
        }
    } else if (f_isset(dbt->flags, DB_DBT_MALLOC)) {
        ret = __os_umalloc(env, needed, &dbt->data);
        if (ret != 0)
            return ret;
    } else if (f_isset(dbt->flags, DB_DBT_REALLOC)) {
        ret = __os_urealloc(env, needed, &dbt->data);
        if (ret != 0)
            return ret;
    } else if (bpsz != NULL && (*bpsz == 0 || *bpsz < needed)) {
        ret = __os_realloc(env, needed, bpp);
        if (ret != 0)
            return ret;
        *bpsz = needed;
        dbt->data = *bpp;
    } else if (bpp != NULL)
        dbt->data = *bpp;
    else {
        DB_ASSERT(env, f_isset(dbt->flags, DB_DBT_USERMEM | DB_DBT_MALLOC | DB_DBT_REALLOC) ||
                           bpsz != NULL || bpp != NULL);
        return DB_BUFFER_SMALL;
    }

skip_alloc:
    /*
     * Go through each of the pieces, copying the data on each one
     * into the buffer.  Never copy more than the total data length.
     * We are starting off with the page that is currently pointed to by
     * the cursor,
     */
    curoff = 0;
    dbt->size = needed;
    for (p = dbt->data; needed > 0;) {
        /* Check if we need any bytes from this page */
        if (curoff + hdr->std_hdr.size >= start) {
            bytes = hdr->std_hdr.size;
            src = (uint8_t *)hdr + P_TO_UINT16(sizeof(HEAPSPLITHDR));
            if (start > curoff) {
                src += start - curoff;
                bytes -= start - curoff;
            }
            if (bytes > needed)
                bytes = needed;
            if (f_isset(dbt->flags, DB_DBT_USERCOPY)) {
                /*
                 * The offset into the struct db_dbt is the total size
                 * less the amount of data still needed.  Care
                 * needs to be taken if doing a partial copy
                 * beginning at an offset other than 0.
                 */
                if ((ret = env->dbt_usercopy(dbt, dbt->size - needed, src, bytes,
                                             DB_USERCOPY_SETDATA)) != 0) {
                    if (putpage)
                        (void)__memp_fput(mpf, dbc->thread_info, dpage, dbp->priority);

                    return ret;
                }
            } else
                memcpy(p, src, bytes);
            p += bytes;
            needed -= bytes;
        }
        curoff += hdr->std_hdr.size;

        /* Find next record piece as long as it exists */
        if (!f8_isset(((HEAPHDR *)hdr)->flags, HEAP_RECLAST)) {
            rid.pgno = hdr->nextpg;
            rid.indx = hdr->nextindx;

            /*
             * First pass through here, we are using the
             * page pointed to by the cursor, and this page
             * will get put when the cursor is is closed.
             * Only pages specifically gotten in this loop
             * need to be put back.
             */
            if (putpage) {
                ret = __memp_fput(mpf, dbc->thread_info, dpage, dbp->priority);
                if (ret != 0)
                    goto err;
                dpage = NULL;
                if ((ret = __TLPUT(dbc, data_lock)) != 0)
                    goto err;
            }

            ret = __db_lget(dbc, 0, rid.pgno, DB_LOCK_READ, 0, &data_lock);
            if (ret != 0)
                goto err;
            ret = __memp_fget(mpf, &rid.pgno, dbc->thread_info, dbc->txn, 0, &dpage);
            if (ret != 0)
                goto err;
            hdr = (HEAPSPLITHDR *)heap_page_entry(dbp, dpage, rid.indx);
            putpage = TRUE;

            /*
             * If we have the last piece of this record and we're
             * reading the entire record, then what we need should
             * equal what is remaining.
             */
            if (f8_isset(((HEAPHDR *)hdr)->flags, HEAP_RECLAST) && !f_isset(dbt->flags, DB_DBT_PARTIAL) &&
                (hdr->std_hdr.size != needed)) {
                __db_errx(env,
                          DB_STR_A("1167", "Incorrect record size in header: %s: rid %lu.%lu",
                                   "%s %lu %lu"),
                          dbc->dbp->fname, (unsigned long)(cp->common.pgno), (unsigned long)(cp->common.indx));
                ret = __env_panic(env, DB_RUNRECOVERY);
                goto err;
            }
        }
    }

err:
    DB_ASSERT(dbp->env, ret != DB_PAGE_NOTFOUND);
    if (putpage && dpage != NULL &&
        (t_ret = __memp_fput(mpf, dbc->thread_info, dpage, dbp->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __TLPUT(dbc, data_lock)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}
/*
 *      do the proper set up for cursor reuse.
 */
int __heapc_refresh(DBC *dbc)
{

    HEAP_CURSOR *cp = (HEAP_CURSOR *)dbc->internal;

    lock_init(&cp->common.lock);
    cp->common.lock_mode = DB_LOCK_NG;
    cp->flags = 0;

    return 0;
}
