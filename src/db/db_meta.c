#include "dbinc/db_dbt.h"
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

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_lock_ilock.h"
#include "dbinc/db_lockreq.h"
#include "dbinc/db_compact.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/lock.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"
#include "dbinc/db_am.h"
#include "dbinc/hash.h"

/*
 *	Helper function for __db_new that initializes the important fields in
 * a meta-data page (used instead of P_INIT).  We need to make sure that we
 * retain the page number and LSN of the existing page.
 */
static void __db_init_meta(struct db *dbp, void *p, db_pgno_t pgno, uint32_t pgtype)
{

    DBMETA *meta = (DBMETA *)p;
    struct db_lsn save_lsn = meta->lsn;
    memset(meta, 0, sizeof(DBMETA));
    meta->lsn = save_lsn;
    meta->pagesize = dbp->pgsize;
    if (f_isset(dbp->flags, DB_AM_CHKSUM))
        fld8_set(&meta->metaflags, DBMETA_CHKSUM);
    meta->pgno = pgno;
    meta->type = (uint8_t)pgtype;
}

/*
 *	Get a new page, preferably from the freelist.
 */
int __db_new(DBC *dbc, uint32_t type, struct db_lock *lockp, PAGE **pagepp)
{
    struct db_lock metalock;
    struct db_lsn lsn;
    db_pgno_t *list, pgno, newnext;
    int extend, hash, ret;

    DBMETA *meta = NULL;
    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;
    DB_MPOOLFILE *mpf = dbp->mpf;
    PAGE *h = NULL;
    newnext = PGNO_INVALID;
    if (lockp != NULL)
        lock_init(&(*lockp));

    hash = 0;
    ret = 0;
    lock_init(&metalock);

#ifdef HAVE_HASH
    if (dbp->type == DB_HASH) {
        if ((ret = __ham_return_meta(dbc, DB_MPOOL_DIRTY, &meta)) != 0)
            goto err;
        if (meta != NULL)
            hash = 1;
    }
#endif
    if (meta == NULL) {
        pgno = PGNO_BASE_MD;
        if ((ret = __db_lget(dbc, LCK_ALWAYS, pgno, DB_LOCK_WRITE, 0, &metalock)) != 0)
            goto err;
        if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY, &meta)) != 0)
            goto err;
    }

    if (meta->free == PGNO_INVALID) {
        if (fld_isset(type, P_DONTEXTEND)) {
            *pagepp = NULL;
            goto err;
        }
        pgno = meta->last_pgno + 1;
        lsn_set_zero(&lsn);
        extend = 1;
    } else {
        pgno = meta->free;
        /*
         * Lock the new page.  Do this here because we must do it
         * before getting the page and the caller may need the lock
         * to keep readers from seeing the page before the transaction
         * commits.  We can do this because no one will hold a free
         * page locked.
         */
        if (lockp != NULL && (ret = __db_lget(dbc, 0, pgno, DB_LOCK_WRITE, 0, lockp)) != 0)
            goto err;
        if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY, &h)) != 0)
            goto err;

        /*
         * We want to take the first page off the free list and
         * then set meta->free to the that page's next_pgno, but
         * we need to log the change first.
         */
        newnext = h->next_pgno;
        lsn = h->lsn;
        extend = 0;
        DB_ASSERT(env, page_get_type(h) == P_INVALID);

        if (page_get_type(h) != P_INVALID) {
            __db_errx(env,
                      DB_STR_A("0689", "%s page %lu is on free list with type %lu", "%s %lu %lu"),
                      dbp->fname, (unsigned long)page_get_pgno(h), (unsigned long)page_get_type(h));
            return (__env_panic(env, EINVAL));
        }
    }

    fld_clear(&(type), P_DONTEXTEND);

    /*
     * Log the allocation before fetching the new page.  If we
     * don't have room in the log then we don't want to tell
     * mpool to extend the file.
     */
    if (DBC_LOGGING(dbc)) {
        if ((ret = __db_pg_alloc_log(dbp, dbc->txn, dbmeta_lsn_ref(meta), 0, dbmeta_lsn_ref(meta), PGNO_BASE_MD, &lsn,
                                     pgno, (uint32_t)type, newnext, meta->last_pgno)) != 0)
            goto err;
    } else
        lsn_set_not_logged(dbmeta_lsn_ref(meta));

    meta->free = newnext;

    if (extend == 1) {
#ifndef NDEBUG
        db_pgno_t last = pgno;
#endif
        if (lockp != NULL && (ret = __db_lget(dbc, 0, pgno, DB_LOCK_WRITE, 0, lockp)) != 0)
            goto err;
        if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_NEW, &h)) != 0)
            goto err;
        DB_ASSERT(env, last == pgno);
        meta->last_pgno = pgno;
        lsn_set_zero(&h->lsn);
        h->pgno = pgno;

        /*
         * If the file was extended for the first time in this
         * transaction, set the MPOOLFILE's file extension
         * watermark.
         */
        __txn_add_fe_watermark(dbc->txn, dbp, h->pgno);
    }
    page_set_lsn(h, dbmeta_get_lsn(meta));

    if (hash == 0 && (ret = __memp_fput(mpf, dbc->thread_info, meta, dbc->priority)) != 0)
        goto err;
    meta = NULL;

    switch (type) {
    case P_BTREEMETA:
    case P_HASHMETA:
    case P_QAMMETA:
        __db_init_meta(dbp, h, h->pgno, type);
        break;
    default:
        page_init(h, dbp->pgsize, h->pgno, PGNO_INVALID, PGNO_INVALID, 0, type);
        break;
    }

    /* Fix up the sorted free list if necessary. */
    if (extend == 0) {
        uint32_t nelems = 0;

        ret = __memp_get_freelist(dbp->mpf, &nelems, &list);
        if (ret != 0)
            goto err;
        if (nelems != 0) {
            DB_ASSERT(env, h->pgno == list[0]);
            memmove(list, &list[1], (nelems - 1) * sizeof(*list));
            ret = __memp_extend_freelist(dbp->mpf, nelems - 1, &list);
            if (ret != 0)
                goto err;
        }
    }

    if ((ret = __TLPUT(dbc, metalock)) != 0)
        return ret;
    *pagepp = h;
    return 0;

err:
    if (h != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, h, dbc->priority);
    if (meta != NULL && hash == 0)
        (void)__memp_fput(mpf, dbc->thread_info, meta, dbc->priority);
    (void)__TLPUT(dbc, metalock);
    if (lockp != NULL)
        (void)__LPUT(dbc, *lockp);
    /* Failure return - report 0 pgno, null page address. */
    return ret;
}

static int __db_truncate_freelist(DBC *dbc, DBMETA *meta, PAGE *h, db_pgno_t *list, uint32_t start,
    uint32_t nelem)
{
    struct db_dbt ddbt;
    struct db_lsn null_lsn;
    db_pgno_t *lp, free_pgno, lpgno;
    db_pglist_t *plist, *pp, *spp;
    uint32_t elem, log_size;
    int last, ret;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    plist = NULL;
    PAGE *last_free = NULL;
    PAGE *pg = NULL;

    if (start != 0 && (ret = __memp_fget(mpf, &list[start - 1], dbc->thread_info, dbc->txn,
                                         DB_MPOOL_DIRTY, &last_free)) != 0)
        goto err;

    if (DBC_LOGGING(dbc)) {
        ret = __os_malloc(dbp->env, (nelem - start) * sizeof(*pp), &plist);
        if (ret != 0)
            goto err;

        pp = plist;
        for (lp = &list[start]; lp < &list[nelem]; lp++) {
            pp->pgno = *lp;
            ret = __memp_fget(mpf, lp, dbc->thread_info, dbc->txn, 0, &pg);
            if (ret != 0)
                goto err;
            pp->lsn = page_get_lsn(pg);
            pp->next_pgno = page_get_next_pgno(pg);
            ret = __memp_fput(mpf, dbc->thread_info, pg, DB_PRIORITY_VERY_LOW);
            if (ret != 0)
                goto err;
            pg = NULL;
            pp++;
        }
        lsn_set_zero(&null_lsn);
        pp = plist;
        elem = nelem - start;
        log_size = ((LOG *)dbc->env->env_lg_handle->reginfo.primary)->log_size;
again:
        ddbt.data = spp = pp;
        free_pgno = pp->pgno;
        lpgno = meta->last_pgno;
        ddbt.size = elem * sizeof(*pp);
        if (ddbt.size > log_size / 2) {
            elem = (log_size / 2) / (uint32_t)sizeof(*pp);
            ddbt.size = elem * sizeof(*pp);
            pp += elem;
            elem = (nelem - start) - (uint32_t)(pp - plist);
            lpgno = pp[-1].pgno;
            last = 0;
        } else
            last = 1;
        /*
         * Get the page which will link to this section if we abort.
         * If this is the first segment then its last_free.
         */
        if (spp == plist)
            pg = last_free;
        else if ((ret = __memp_fget(mpf, &spp[-1].pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY,
                                    &pg)) != 0)
            goto err;

        if ((ret = __db_pg_trunc_log(dbp, dbc->txn, dbmeta_lsn_ref(meta), last == 1 ? DB_FLUSH : 0,
                                     dbmeta_get_pgno(meta), dbmeta_lsn_ref(meta), pg != NULL ? page_get_pgno(pg) : PGNO_INVALID,
                                     pg != NULL ? page_lsn_ref(pg) : &null_lsn, free_pgno, lpgno, &ddbt)) !=
            0)
            goto err;
        if (pg != NULL) {
            page_set_lsn(pg, dbmeta_get_lsn(meta));
            if (pg != last_free &&
                (ret = __memp_fput(mpf, dbc->thread_info, pg, DB_PRIORITY_VERY_LOW)) != 0)
                goto err;
            pg = NULL;
        }
        if (last == 0)
            goto again;
    } else
        lsn_set_not_logged(dbmeta_lsn_ref(meta));

    ret = __memp_fput(mpf, dbc->thread_info, h, DB_PRIORITY_VERY_LOW);
    if (ret != 0)
        goto err;
    h = NULL;
    ret = __memp_ftruncate(mpf, dbc->txn, dbc->thread_info, list[start], 0);
    if (ret != 0)
        goto err;
    meta->last_pgno = list[start] - 1;

    if (start == 0)
        meta->free = PGNO_INVALID;
    else {
        page_set_next_pgno(last_free, PGNO_INVALID);
        ret = __memp_fput(mpf, dbc->thread_info, last_free, dbc->priority);
        if (ret != 0)
            goto err;
        last_free = NULL;
    }

    /* Shrink the number of elements in the list. */
    ret = __memp_extend_freelist(mpf, start, &list);

err:
    free(plist);

    /* We need to put the page on error. */
    if (h != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, h, dbc->priority);
    if (pg != NULL && pg != last_free)
        (void)__memp_fput(mpf, dbc->thread_info, pg, dbc->priority);
    if (last_free != NULL)
        (void)__memp_fput(mpf, dbc->thread_info, last_free, dbc->priority);

    return ret;
}


/*
 *	Add a page to the head of the freelist.
 */
int __db_free(DBC *dbc, PAGE *h, uint32_t flags)
{
    struct db_dbt ddbt, ldbt;
    struct db_lock metalock;
    struct db_lsn *lsnp;
    db_pgno_t last_pgno, next_pgno, pgno, prev_pgno;
    uint32_t lflag;
    int hash, ret, t_ret;
    db_pgno_t *list, *lp;
    uint32_t nelem, start;
    uint32_t position = 0;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    prev_pgno = PGNO_INVALID;
    DBMETA *meta = NULL;
    PAGE *prev = NULL;
    lock_init(&metalock);

    /*
     * The page is being freed back to the file; if it was wired
     * (a B-tree internal page) clear that so the frame can be reused.
     */
    (void)__memp_unwire(mpf, h);
    lp = NULL;
    nelem = 0;
    int do_truncate = 0;

    /*
     * Retrieve the metadata page.  If we are not keeping a sorted
     * free list put the page at the head of the the free list.
     * If we are keeping a sorted free list, for truncation,
     * then figure out where this page belongs and either
     * link it in or truncate the file as much as possible.
     * If either the lock get or page get routines
     * fail, then we need to put the page with which we were called
     * back because our caller assumes we take care of it.
     */
    hash = 0;

    pgno = PGNO_BASE_MD;
    if ((ret = __db_lget(dbc, LCK_ALWAYS, pgno, DB_LOCK_WRITE, 0, &metalock)) != 0)
        goto err;

#ifdef HAVE_HASH
    if (dbp->type == DB_HASH) {
        ret = __ham_return_meta(dbc,
                                     0,
                                     &meta);
        if (ret != 0)
            goto err;
        if (meta != NULL)
            hash = 1;
    }
#endif
    if (meta == NULL) {
        /* If we support truncate, we might not dirty the meta page. */
        ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn,
                               0,
                               &meta);
        if (ret != 0)
            goto err1;
    }

    last_pgno = meta->last_pgno;
    next_pgno = meta->free;
    /*
     * Assign lsnp here so it always initialized when
     * HAVE_FTRUNCATE is not defined.
     */
    lsnp = dbmeta_lsn_ref(meta);

    DB_ASSERT(dbp->env, h->pgno != next_pgno);

    /*
     * If we are maintaining a sorted free list see if we either have a
     * new truncation point or the page goes somewhere in the middle of
     * the list.  If it goes in the middle of the list, we will drop the
     * meta page and get the previous page.
     */
    ret = __memp_get_freelist(mpf, &nelem, &list);
    if (ret != 0)
        goto err1;
    if (list == NULL)
        goto no_sort;

    if (h->pgno != last_pgno) {
        /*
         * Put the page number in the sorted list.  Find its
         * position and the previous page.  After logging we
         * will extend the list, make room and insert the page in
         * the list.
         */
        if (nelem != 0) {
            __db_freelist_pos(h->pgno, list, nelem, &position);

            DB_ASSERT(dbp->env, h->pgno != list[position]);

            /* Get the previous page if this is not the smallest. */
            if (position != 0 || h->pgno > list[0])
                prev_pgno = list[position];
        }

    } else if (nelem != 0) {
        /* Find the truncation point. */
        for (lp = &list[nelem - 1]; lp >= list; lp--)
            if (--last_pgno != *lp)
                break;
        if (lp < list || last_pgno < h->pgno - 1)
            do_truncate = 1;
        last_pgno = meta->last_pgno;
    }

no_sort:
    if (prev_pgno == PGNO_INVALID) {
#ifdef HAVE_HASH
        if (hash) {
            if ((ret = __ham_return_meta(dbc, DB_MPOOL_DIRTY, &meta)) != 0)
                goto err1;
        } else
#endif
            if ((ret = __memp_dirty(mpf, &meta, dbc->thread_info, dbc->txn, dbc->priority, 0)) != 0)
            goto err1;
        lsnp = dbmeta_lsn_ref(meta);
    } else {
        pgno = prev_pgno;
        if ((ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, DB_MPOOL_DIRTY, &prev)) != 0)
            goto err1;
        next_pgno = page_get_next_pgno(prev);
        lsnp = page_lsn_ref(prev);
    }

    /*
     * Log the change.
     *	We are either logging an update to the metapage or to the
     * previous page in the sorted list.
     */
    if (DBC_LOGGING(dbc)) {
        memset(&ldbt, 0, sizeof(ldbt));
        ldbt.data = h;
        ldbt.size = p_overhead(dbp);
        /*
         * If we are removing pages from the file, we need to make
         * sure the logging happens before the truncation.  If we
         * are truncating multiple pages we don't need to flush the
         * log here as it will be flushed by __db_truncate_freelist.
         */
        lflag = 0;

        if (h->pgno == last_pgno && do_truncate == 0)
            lflag = DB_FLUSH;
        switch (h->type) {
        case P_HASH:
        case P_IBTREE:
        case P_IRECNO:
        case P_LBTREE:
        case P_LRECNO:
        case P_LDUP:
            if (h->entries > 0 && (h->pgno == last_pgno || !flags_isset(flags, DB_LOG_NO_DATA))) {
                ldbt.size += h->entries * sizeof(db_indx_t);
                ddbt.data = (uint8_t *)h + page_get_hf_offset(h);
                ddbt.size = dbp->pgsize - page_get_hf_offset(h);
                ret = __db_pg_freedata_log(dbp, dbc->txn, lsnp, lflag, h->pgno, lsnp, pgno,
                                                &ldbt, next_pgno, last_pgno, &ddbt);
                if (ret != 0)
                    goto err1;
                goto logged;
            }
            break;
        case P_HASHMETA:
            ldbt.size = sizeof(HMETA);
            break;
        case P_BTREEMETA:
            ldbt.size = sizeof(BTMETA);
            break;
        case P_OVERFLOW:
            ldbt.size += OV_LEN(h);
            break;
        default:
            DB_ASSERT(dbp->env, h->type != P_QAMDATA);
        }

        ret = __db_pg_free_log(dbp, dbc->txn, lsnp, lflag, h->pgno, lsnp, pgno, &ldbt,
                                    next_pgno, last_pgno);
        if (ret != 0)
            goto err1;
    } else
        lsn_set_not_logged(lsnp);

logged:
    if (do_truncate) {
        start = (uint32_t)(lp - list) + 1;
        meta->last_pgno--;
        ret = __db_truncate_freelist(dbc, meta, h, list, start, nelem);
        h = NULL;
    } else if (h->pgno == last_pgno) {
        /*
         * We are going to throw this page away, but if we are
         * using MVCC then this version may stick around and we
         * might have to make a copy.
         */
        if (atomic_read(&mpf->mfp->multiversion) &&
            (ret = __memp_dirty(mpf, &h, dbc->thread_info, dbc->txn, dbc->priority, 0)) != 0)
            goto err1;
        page_set_lsn(h, *lsnp);
        page_init(h, dbp->pgsize, h->pgno, PGNO_INVALID, next_pgno, 0, P_INVALID);
        ret = __memp_fput(mpf, dbc->thread_info, h, DB_PRIORITY_VERY_LOW);
        if (ret != 0)
            goto err1;
        h = NULL;
        /* Give the page back to the OS. */
        ret = __memp_ftruncate(mpf, dbc->txn, dbc->thread_info, last_pgno, 0);
        if (ret != 0)
            goto err1;
        DB_ASSERT(dbp->env, meta->pgno == PGNO_BASE_MD);
        meta->last_pgno--;
    } else {
        if (list != NULL) {
            /* Put the page number into the list. */
            ret = __memp_extend_freelist(mpf, nelem + 1, &list);
            if (ret != 0)
                goto err1;
            if (prev_pgno != PGNO_INVALID)
                lp = &list[position + 1];
            else
                lp = list;
            if (nelem != 0 && position != nelem)
                memmove(lp + 1, lp, (size_t)((uint8_t *)&list[nelem] - (uint8_t *)lp));
            *lp = h->pgno;
        }
        /*
         * If we are not truncating the page then we
         * reinitialize it and put it at the head of
         * the free list.
         */
        ret = __memp_dirty(mpf, &h, dbc->thread_info, dbc->txn, dbc->priority, 0);
        if (ret != 0)
            goto err1;
        page_set_lsn(h, *lsnp);
        page_init(h, dbp->pgsize, h->pgno, PGNO_INVALID, next_pgno, 0, P_INVALID);
#ifndef NDEBUG
        memset((uint8_t *)h + p_overhead(dbp), CLEAR_BYTE, dbp->pgsize - p_overhead(dbp));
#endif
        if (prev_pgno == PGNO_INVALID)
            meta->free = h->pgno;
        else
            page_set_next_pgno(prev, h->pgno);
    }

    /* Discard the metadata or previous page. */
err1:
    if (hash == 0 && meta != NULL &&
        (t_ret = __memp_fput(mpf, dbc->thread_info, (PAGE *)meta, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __TLPUT(dbc, metalock)) != 0 && ret == 0)
        ret = t_ret;
    if (prev != (PAGE *)meta && prev != NULL &&
        (t_ret = __memp_fput(mpf, dbc->thread_info, prev, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;

    /* Discard the caller's page reference. */
err:
    if (h != NULL && (t_ret = __memp_fput(mpf, dbc->thread_info, h, dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;

    /*
     * XXX
     * We have to unlock the caller's page in the caller!
     */
    return ret;
}

/*
 * find the position of a page in the freelist.
 *	The list is sorted, we do a binary search.
 */
void __db_freelist_pos(db_pgno_t pgno, db_pgno_t *list, uint32_t nelem, uint32_t *posp)
{
    uint32_t base, indx, lim;

    indx = 0;
    for (base = 0, lim = nelem; lim != 0; lim >>= 1) {
        indx = base + (lim >> 1);
        if (pgno == list[indx]) {
            *posp = indx;
            return;
        }
        if (pgno > list[indx]) {
            base = indx + 1;
            --lim;
        }
    }
    if (base != 0)
        base--;
    *posp = base;
    return;
}

static int __db_pglistcmp(const void *a, const void *b)
{
    const db_pglist_t *ap = a;
    const db_pglist_t *bp = b;

    return ((ap->pgno > bp->pgno) ? 1 : (ap->pgno < bp->pgno) ? -1 : 0);
}

/*
 * sort a list of free pages.
 */
void __db_freelist_sort(db_pglist_t *list, uint32_t nelems)
{
    qsort(list, (size_t)nelems, sizeof(db_pglist_t), __db_pglistcmp);
}

/*
 * find the truncation point in a sorted freelist.
 */
int __db_pg_truncate(DBC *dbc, DB_TXN *txn, db_pglist_t *list, struct db_compact *c_data, uint32_t *nelemp,
    db_pgno_t free_pgno, db_pgno_t *last_pgno, struct db_lsn *lsnp, int in_recovery)
{
    struct db_dbt ddbt;
    struct db_lsn null_lsn;
    db_pgno_t lpgno, pgno;
    uint32_t elems, log_size, tpoint;

    int ret = 0;
    PAGE *h = NULL;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    elems = tpoint = *nelemp;

    /*
     * Figure out what (if any) pages can be truncated immediately and
     * record the place from which we can truncate, so we can do the
     * memp_ftruncate below.  We also use this to avoid ever putting
     * these pages on the freelist, which we are about to relink.
     */
    pgno = *last_pgno;
    db_pglist_t *lp = &list[elems - 1];
    int last = 1;
    while (tpoint != 0) {
        if (lp->pgno != pgno)
            break;
        pgno--;
        tpoint--;
        lp--;
    }

    lp = list;
    db_pglist_t *slp = &list[elems];
    /*
     * Log the sorted list. We log the whole list so it can be rebuilt.
     * Don't overflow the log file.
     */
again:
    if (DBC_LOGGING(dbc)) {
        last = 1;
        lpgno = *last_pgno;
        ddbt.size = elems * sizeof(*lp);
        ddbt.data = lp;
        log_size = ((LOG *)dbc->env->env_lg_handle->reginfo.primary)->log_size;
        if (ddbt.size > log_size / 2) {
            elems = (log_size / 2) / sizeof(*lp);
            ddbt.size = elems * sizeof(*lp);
            last = 0;
            /*
             * If we stopped after the truncation point
             * then we need to truncate from here.
             */
            if (lp + elems >= &list[tpoint])
                lpgno = lp[elems - 1].pgno;
        }
        /*
         * If this is not the beginning of the list fetch the end
         * of the previous segment.  This page becomes the last_free
         * page and will link to this segment if it is not truncated.
         */
        if (lp != list) {
            ret = __memp_fget(mpf, &lp[-1].pgno, dbc->thread_info, txn, 0, &h);
            if (ret != 0)
                goto err;
        }

        slp = &lp[elems];

        lsn_set_zero(&null_lsn);
        if ((ret = __db_pg_trunc_log(dbp, dbc->txn, lsnp, last == 1 ? DB_FLUSH : 0, PGNO_BASE_MD,
                                     lsnp, h != NULL ? page_get_pgno(h) : PGNO_INVALID,
                                     h != NULL ? page_lsn_ref(h) : &null_lsn, free_pgno, lpgno, &ddbt)) !=
            0)
            goto err;
        if (h != NULL) {
            page_set_lsn(h, *lsnp);
            ret = __memp_fput(mpf, dbc->thread_info, h, dbc->priority);
            if (ret != 0)
                goto err;
        }
        h = NULL;
    } else if (!in_recovery)
        lsn_set_not_logged(lsnp);

    for (; lp < slp && lp < &list[tpoint]; lp++) {
        if ((ret = __memp_fget(mpf, &lp->pgno, dbc->thread_info, txn,
                               !in_recovery ? DB_MPOOL_DIRTY : 0, &h)) != 0) {
            /* Page may have been truncated later. */
            if (in_recovery && ret == DB_PAGE_NOTFOUND) {
                ret = 0;
                continue;
            }
            goto err;
        }
        if (in_recovery) {
            if (log_compare(page_lsn_ref(h), &lp->lsn) == 0) {
                ret = __memp_dirty(mpf, &h, dbc->thread_info, txn, dbp->priority, 0);
                if (ret != 0) {
                    (void)__memp_fput(mpf, dbc->thread_info, h, dbp->priority);
                    goto err;
                }
            } else
                goto skip;
        }

        if (lp == &list[tpoint - 1])
            page_set_next_pgno(h, PGNO_INVALID);
        else
            page_set_next_pgno(h, lp[1].pgno);
        DB_ASSERT(mpf->env, page_get_next_pgno(h) < *last_pgno);

        page_set_lsn(h, *lsnp);
skip:
        if ((ret = __memp_fput(mpf, dbc->thread_info, h, dbp->priority)) != 0)
            goto err;
        h = NULL;
    }

    /*
     * If we did not log everything try again.  We start from slp and
     * try to go to the end of the list.
     */
    if (last == 0) {
        elems = (uint32_t)(&list[*nelemp] - slp);
        lp = slp;
        goto again;
    }

    /*
     * Truncate the file.  Its possible that the last page is the
     * only one that got truncated and that's done in the caller.
     */
    if (pgno != *last_pgno) {
        if (tpoint != *nelemp && (ret = __memp_ftruncate(mpf, dbc->txn, dbc->thread_info, pgno + 1,
                                                         in_recovery ? MP_TRUNC_RECOVER : 0)) != 0)
            goto err;
        if (c_data)
            c_data->compact_pages_truncated += *last_pgno - pgno;
        *last_pgno = pgno;
    }
    *nelemp = tpoint;

    if (0) {
err:
        if (h != NULL)
            (void)__memp_fput(mpf, dbc->thread_info, h, dbc->priority);
    }
    return ret;
}

/*
 *	  Build a sorted free list and truncate free pages at the end
 *	  of the file.
 */
int __db_free_truncate(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, uint32_t flags __attribute__((unused)), struct db_compact *c_data,
    db_pglist_t **listp, uint32_t *nelemp, db_pgno_t *last_pgnop)
{
    DBC *dbc;
    struct db_lock metalock;
    int ret, t_ret;

    db_pglist_t *list = NULL;
    DBMETA *meta = NULL;
    struct __env *env = dbp->env;
    DB_MPOOLFILE *mpf = dbp->mpf;
    PAGE *h = NULL;
    uint32_t nelems = 0;
    if (listp != NULL) {
        *listp = NULL;
        DB_ASSERT(env, nelemp != NULL);
        *nelemp = 0;
    }

    if ((ret = __db_cursor(dbp, ip, txn, &dbc, DB_WRITELOCK)) != 0)
        return ret;

    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __db_lget(dbc, LCK_ALWAYS, pgno, DB_LOCK_WRITE, 0, &metalock)) != 0)
        goto err;
    ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, 0, &meta);
    if (ret != 0)
        goto err;

    if (last_pgnop != NULL)
        *last_pgnop = meta->last_pgno;
    if ((pgno = meta->free) == PGNO_INVALID)
        goto done;

    size_t size = 128;
    ret = __os_malloc(env, size * sizeof(*list), &list);
    if (ret != 0)
        goto err;
    db_pglist_t *lp = list;

    do {
        if (lp == &list[size]) {
            size *= 2;
            ret = __os_realloc(env, size * sizeof(*list), &list);
            if (ret != 0)
                goto err;
            lp = &list[size / 2];
        }
        ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, 0, &h);
        if (ret != 0)
            goto err;

        lp->pgno = pgno;
        lp->next_pgno = page_get_next_pgno(h);
        lp->lsn = page_get_lsn(h);
        pgno = page_get_next_pgno(h);
        ret = __memp_fput(mpf, dbc->thread_info, h, dbc->priority);
        if (ret != 0)
            goto err;
        lp++;
    } while (pgno != PGNO_INVALID);
    nelems = (uint32_t)(lp - list);

    ret = __memp_dirty(mpf, &meta, dbc->thread_info, dbc->txn, dbc->priority, 0);
    if (ret != 0)
        goto err;

    /* Sort the list */
    __db_freelist_sort(list, nelems);

    ret = __db_pg_truncate(dbc, txn, list, c_data, &nelems, meta->free, &meta->last_pgno,
                                dbmeta_lsn_ref(meta), 0);
    if (ret != 0)
        goto err;

    if (nelems == 0)
        meta->free = PGNO_INVALID;
    else
        meta->free = list[0].pgno;

done:
    if (last_pgnop != NULL)
        *last_pgnop = meta->last_pgno;

    /*
     * Set the truncation point which determines which pages may be
     * relocated. Pages above are candidates to be swapped with a lower one
     * from the freelist by __db_exchange_page(); pages before the truncate
     * point are not relocated.
     * The truncation point starts as N pages less than the last_pgno, where
     * N is the size of the free list. This is reduced by 1/4 in the hope
     * that partially full pages will be coalesced together, creating
     * additional free pages during the compact.
     */
    if (c_data) {
        c_data->compact_truncate = (uint32_t)meta->last_pgno - nelems;
        if (c_data->compact_truncate > nelems >> 2)
            c_data->compact_truncate -= nelems >> 2;
    }

    if (nelems != 0 && listp != NULL) {
        *listp = list;
        *nelemp = nelems;
        list = NULL;
    }

err:
    free(list);
    if (meta != NULL &&
        (t_ret = __memp_fput(mpf, dbc->thread_info, (PAGE *)meta, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __TLPUT(dbc, metalock)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

#ifdef DEBUG
/*
 *	Print out the list of locks currently held by a cursor.
 */
int __db_lprint(DBC *dbc)
{
    struct db *dbp;
    struct db_lockreq req;
    struct __env *env;

    dbp = dbc->dbp;
    env = dbp->env;

    if (env_locking_on(env)) {
        req.op = DB_LOCK_DUMP;
        (void)__lock_vec(env, dbc->locker, 0, &req, 1, NULL);
    }
    return 0;
}
#endif

/*
 *	The standard lock get call.
 */
int __db_lget(DBC *dbc, int action, db_pgno_t pgno, db_lockmode_t mode, uint32_t lkflags,
    struct db_lock *lockp)
{
    struct db *dbp;
    struct db_lockreq couple[3], *reqp;
    int has_timeout, i, ret;

    dbp = dbc->dbp;
    struct __env *env = dbp->env;
    DB_TXN *txn = dbc->txn;

    /*
     * We do not always check if we're configured for locking before
     * calling __db_lget to acquire the lock.
     */
    if (env_cdb_locking(env) || !env_locking_on(env) || f_isset(dbc->flags, DBC_DONTLOCK) ||
        (f_isset(dbc->flags, DBC_RECOVER) && (action != LCK_ROLLBACK || IS_REP_CLIENT(env))) ||
        (action != LCK_ALWAYS && f_isset(dbc->flags, DBC_OPD))) {
        lock_init(&(*lockp));
        return 0;
    }

    /*
     * SSI: under multiversion (snapshot) isolation a plain snapshot read
     * takes no lock (unchanged behavior).  A snapshot-safe (SSI) read
     * instead acquires a SIREAD marker, and SSI writes are flagged so the
     * lock manager can track read/write antidependencies.
     */
    if (MULTIVERSION(dbp) && mode == DB_LOCK_READ && txn != NULL && f_isset(txn->flags, TXN_SNAPSHOT)) {
        if (!f_isset(txn->flags, TXN_SNAPSHOT_SAFE)) {
            lock_init(&(*lockp));
            return 0;
        }
        lkflags |= DB_LOCK_SNAPSHOT_SAFE;
        mode = DB_LOCK_SIREAD;
    } else if (MULTIVERSION(dbp) && txn != NULL && f_isset(txn->flags, TXN_SNAPSHOT_SAFE))
        lkflags |= DB_LOCK_SNAPSHOT_SAFE;

    /*
     * If the transaction enclosing this cursor has DB_LOCK_NOWAIT set,
     * pass that along to the lock call.
     */
    if (dbc_is_nonblocking(dbc))
        lkflags |= DB_LOCK_NOWAIT;

    /*
     * If we're trying to run in exclusive mode, attempt to get an
     * exclusive database lock.  If it is not available then wait
     * for the lock on the database and clear the exclusive bit.
     *
     * If we get an exclusive lock on the database, mark the cursor
     * with DBC_DONTLOCK to avoid any further locking.
     */
    if (f_isset((dbp->mpf->mfp)->flags, MP_DATABASE_LOCKING)) {
        dbc->lock.type = DB_DATABASE_LOCK;
        dbc->lock.pgno = PGNO_BASE_MD;
        if ((ret = __lock_get(env, dbc->locker, DB_LOCK_NOWAIT, &dbc->lock_dbt,
                              f_isset(dbp->flags, DB_AM_RDONLY) ? DB_LOCK_READ : DB_LOCK_WRITE, lockp)) ==
            0) {
            if (f_isset((dbp->mpf->mfp)->flags, MP_DATABASE_LOCKING)) {
                f_set(&dbc->flags, DBC_DONTLOCK);
                if (!txn_is_real(txn))
                    dbc->mylock = *lockp;
                lock_init(&(*lockp));
                return 0;
            }
        } else if (ret == DB_LOCK_NOTGRANTED && (lkflags & DB_LOCK_NOWAIT) == 0) {
            ret = __lock_get(env, dbc->locker, 0, &dbc->lock_dbt, DB_LOCK_WRITE, lockp);
            if (ret != 0)
                return ret;
            f_clear(&(dbp->mpf->mfp)->flags, MP_DATABASE_LOCKING);
            ret = __lock_put(env, lockp);
            if (ret != 0)
                return ret;
            lock_init(&(*lockp));
        } else if (ret != 0)
            return ret;
    }

    dbc->lock.pgno = pgno;
    if (lkflags & DB_LOCK_RECORD)
        dbc->lock.type = DB_RECORD_LOCK;
    else
        dbc->lock.type = DB_PAGE_LOCK;
    lkflags &= ~DB_LOCK_RECORD;

    if (f_isset(dbc->flags, DBC_READ_UNCOMMITTED) && mode == DB_LOCK_READ)
        mode = DB_LOCK_READ_UNCOMMITTED;

    has_timeout = f_isset(dbc->flags, DBC_RECOVER) || (txn != NULL && f_isset(txn->flags, TXN_LOCKTIMEOUT));

    /*
     * Transactional locking.
     * Hold on to the previous read lock only if we are in full isolation.
     * COUPLE_ALWAYS indicates we are holding an interior node which need
     *	not be isolated.
     * Downgrade write locks if we are supporting dirty readers and the
     * update did not have an error.
     */
    if ((action != LCK_COUPLE && action != LCK_COUPLE_ALWAYS) || !lock_isset(&(*lockp)))
        action = 0;
    else if (dbc->txn == NULL || action == LCK_COUPLE_ALWAYS)
        action = LCK_COUPLE;
    else if (f_isset(dbc->flags, DBC_READ_COMMITTED | DBC_WAS_READ_COMMITTED) &&
             lockp->mode == DB_LOCK_READ)
        action = LCK_COUPLE;
    else if (lockp->mode == DB_LOCK_READ_UNCOMMITTED)
        action = LCK_COUPLE;
    else if (f_isset((dbc->dbp)->flags, DB_AM_READ_UNCOMMITTED) && !f_isset(dbc->flags, DBC_ERROR) &&
             lockp->mode == DB_LOCK_WRITE)
        action = LCK_DOWNGRADE;
    else
        action = 0;

    i = 0;
    switch (action) {
    default:
        if (has_timeout)
            goto do_couple;
        ret = __lock_get(env, dbc->locker, lkflags, &dbc->lock_dbt, mode, lockp);
        break;

    case LCK_DOWNGRADE:
        couple[0].op = DB_LOCK_GET;
        couple[0].obj = NULL;
        couple[0].lock = *lockp;
        couple[0].mode = DB_LOCK_WWRITE;
        couple[0].timeout = 0;
        i++;
        /* FALLTHROUGH */
    case LCK_COUPLE:
do_couple:
        couple[i].op = has_timeout ? DB_LOCK_GET_TIMEOUT : DB_LOCK_GET;
        couple[i].obj = &dbc->lock_dbt;
        couple[i].mode = mode;
        couple[i].timeout = 0;
        i++;
        if (has_timeout)
            couple[0].timeout = f_isset(dbc->flags, DBC_RECOVER) ? 0 : txn->lock_timeout;
        if (action == LCK_COUPLE || action == LCK_DOWNGRADE) {
            couple[i].op = DB_LOCK_PUT;
            couple[i].lock = *lockp;
            i++;
        }

        ret = __lock_vec(env, dbc->locker, lkflags, couple, i, &reqp);
        if (ret == 0 || reqp == &couple[i - 1])
            *lockp = i == 1 ? couple[0].lock : couple[i - 2].lock;
        break;
    }

    if (txn != NULL && ret == DB_LOCK_DEADLOCK)
        f_set(&txn->flags, TXN_DEADLOCK);
    return ((ret == DB_LOCK_NOTGRANTED && !f_isset((env->env_dbenv)->flags, DB_ENV_TIME_NOTGRANTED))
                ? DB_LOCK_DEADLOCK
                : ret);
}

#ifndef NDEBUG
/*
 *	Determine if this locker holds a particular lock.
 *	Returns 0 if lock is held, non-zero otherwise.
 */
int __db_haslock(struct __env *env, DB_LOCKER *locker, DB_MPOOLFILE *dbmfp, db_pgno_t pgno,
    db_lockmode_t mode, uint32_t type)
{
    struct db_dbt lkdata;
    struct db_lock lock;
    struct db_lock_ilock ilock;

    memset(&lkdata, 0, sizeof(lkdata));
    lkdata.data = &ilock;
    lkdata.size = sizeof(ilock);

    memcpy(ilock.fileid, dbmfp->fileid, DB_FILE_ID_LEN);
    ilock.pgno = pgno;
    ilock.type = type;

    return (__lock_get(env, locker, DB_LOCK_CHECK, &lkdata, mode, &lock));
}
/*
 *	Determine if this locker holds a particular page lock.
 *	Returns 0 if lock is held, non-zero otherwise.
 */
int __db_has_pagelock(struct __env *env, DB_LOCKER *locker, DB_MPOOLFILE *dbmfp, PAGE *pagep,
    db_lockmode_t mode)
{
    int ret;

    switch (pagep->type) {
    case P_OVERFLOW:
    case P_INVALID:
    case P_QAMDATA:
    case P_QAMMETA:
    case P_IHEAP:
        return 0;
    case P_HASH:
        if (page_get_prev_pgno(pagep) != PGNO_INVALID)
            return 0;
        break;
    default:
        break;
    }
    if ((ret = __db_haslock(env, locker, dbmfp, pagep->pgno, mode, DB_PAGE_LOCK)) != 0)
        ret = __db_haslock(env, locker, dbmfp, PGNO_BASE_MD, mode, DB_DATABASE_LOCK);
    return ret;
}
#endif

/*
 *	The standard lock put call.
 */
int __db_lput(DBC *dbc, struct db_lock *lockp)
{
    struct db_lockreq couple[2], *reqp;
    int action, ret;

    /*
     * Transactional locking.
     * Hold on to the read locks only if we are in full isolation.
     * Downgrade write locks if we are supporting dirty readers unless
     * there was an error.
     */
    if (f_isset((dbc->dbp)->flags, DB_AM_READ_UNCOMMITTED) && !f_isset(dbc->flags, DBC_ERROR) &&
        lockp->mode == DB_LOCK_WRITE)
        action = LCK_DOWNGRADE;
    else if (dbc->txn == NULL)
        action = LCK_COUPLE;
    else if (f_isset(dbc->flags, DBC_READ_COMMITTED | DBC_WAS_READ_COMMITTED) &&
             lockp->mode == DB_LOCK_READ)
        action = LCK_COUPLE;
    else if (lockp->mode == DB_LOCK_READ_UNCOMMITTED)
        action = LCK_COUPLE;
    else
        action = 0;

    struct __env *env = dbc->env;
    switch (action) {
    case LCK_COUPLE:
        ret = __lock_put(env, lockp);
        break;
    case LCK_DOWNGRADE:
        couple[0].op = DB_LOCK_GET;
        couple[0].obj = NULL;
        couple[0].mode = DB_LOCK_WWRITE;
        couple[0].lock = *lockp;
        couple[0].timeout = 0;
        couple[1].op = DB_LOCK_PUT;
        couple[1].lock = *lockp;
        ret = __lock_vec(env, dbc->locker, 0, couple, 2, &reqp);
        if (ret == 0 || reqp == &couple[1])
            *lockp = couple[0].lock;
        break;
    default:
        ret = 0;
        break;
    }

    return ret;
}
