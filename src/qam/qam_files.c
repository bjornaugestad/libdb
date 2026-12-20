#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include <ctype.h>
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/fop.h"
#include "dbinc/mp.h"
#include "dbinc/qam.h"

#define QAM_EXNAME(Q, I, B, L)                                                                     \
    snprintf((B), (L), QUEUE_EXTENT, (Q)->dir, (Q)->name, (I))

/*
 * calculate and open extent
 *
 * Calculate which extent the page is in, open and create if necessary.
 */
int __qam_fprobe(DBC *dbc, db_pgno_t pgno, void *addrp, qam_probe_mode mode,
    DB_CACHE_PRIORITY priority, uint32_t flags)
{
    struct db *dbp;
    DB_MPOOLFILE *mpf;
    struct __env *env;
    MPFARRAY *array;
    QUEUE *qp;
    uint8_t fid[DB_FILE_ID_LEN];
    uint32_t i, extid, maxext, numext, lflags, offset, oldext, openflags;
    char buf[DB_MAXPATHLEN];
    int ftype, less, ret, t_ret;

    dbp = dbc->dbp;
    env = dbp->env;
    qp = (QUEUE *)dbp->q_internal;
    ret = 0;

    if (qp->page_ext == 0) {
        mpf = dbp->mpf;
        switch (mode) {
        case QAM_PROBE_GET:
            return (__memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, flags, addrp));
        case QAM_PROBE_PUT:
            return (__memp_fput(mpf, dbc->thread_info, addrp, priority));
        case QAM_PROBE_DIRTY:
            return (__memp_dirty(mpf, addrp, dbc->thread_info, dbc->txn, priority, flags));
        case QAM_PROBE_MPF:
            *(DB_MPOOLFILE **)addrp = mpf;
            return 0;
        }
    }

    mpf = NULL;

    /*
     * Need to lock long enough to find the mpf or create the file.
     * The file cannot go away because we must have a record locked
     * in that file.
     */
    if ((dbp->mutex) != MUTEX_INVALID && mutex_lock(env, dbp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    extid = QAM_PAGE_EXTENT(dbp, pgno);

    /* Array1 will always be in use if array2 is in use. */
    array = &qp->array1;
    if (array->n_extent == 0) {
        /* Start with 4 extents */
        array->n_extent = 4;
        array->low_extent = extid;
        numext = offset = oldext = 0;
        less = 0;
        goto alloc;
    }

retry:
    if (extid < array->low_extent) {
        less = 1;
        offset = array->low_extent - extid;
    } else {
        less = 0;
        offset = extid - array->low_extent;
    }
    if (qp->array2.n_extent != 0 &&
        (extid >= qp->array2.low_extent ? offset > extid - qp->array2.low_extent
                                        : offset > qp->array2.low_extent - extid)) {
        array = &qp->array2;
        if (extid < array->low_extent) {
            less = 1;
            offset = array->low_extent - extid;
        } else {
            less = 0;
            offset = extid - array->low_extent;
        }
    }

    /*
     * Check to see if the requested extent is outside the range of
     * extents in the array.  This is true by default if there are
     * no extents here yet.
     */
    if (less == 1 || offset >= array->n_extent) {
        oldext = array->n_extent;
        numext = (array->hi_extent - array->low_extent) + 1;
        if (less == 1 && offset + numext <= array->n_extent) {
            /*
             * If we can fit this one into the existing array by
             * shifting the existing entries then we do not have
             * to allocate.
             */
            memmove(&array->mpfarray[offset], array->mpfarray, numext * sizeof(array->mpfarray[0]));
            memset(array->mpfarray, 0, offset * sizeof(array->mpfarray[0]));
            offset = 0;
        } else if (less == 0 && offset == array->n_extent &&
                   (mode == QAM_PROBE_GET || mode == QAM_PROBE_PUT) &&
                   array->mpfarray[0].pinref == 0) {
            /*
             * If this is at the end of the array and the file at
             * the beginning has a zero pin count we can close
             * the bottom extent and put this one at the end.
             */
            mpf = array->mpfarray[0].mpf;
            if (mpf != NULL && (ret = __memp_fclose(mpf, 0)) != 0)
                goto err;
            memmove(&array->mpfarray[0], &array->mpfarray[1],
                    (array->n_extent - 1) * sizeof(array->mpfarray[0]));
            array->low_extent++;
            array->hi_extent++;
            offset--;
            array->mpfarray[offset].mpf = NULL;
            array->mpfarray[offset].pinref = 0;
        } else {
            /*
             * See if we have wrapped around the queue.
             * If it has then allocate the second array.
             * Otherwise just expand the one we are using.
             */
            maxext = (uint32_t)UINT32_MAX / (qp->page_ext * qp->rec_page);
            if (offset >= maxext / 2) {
                array = &qp->array2;
                DB_ASSERT(env, array->n_extent == 0);
                oldext = 0;
                array->n_extent = 4;
                array->low_extent = extid;
                offset = 0;
                numext = 0;
            } else if (array->mpfarray[0].pinref == 0) {
                /*
                 * Check to see if there are extents marked
                 * for deletion at the beginning of the cache.
                 * If so close them so they will go away.
                 */
                for (i = 0; i < array->n_extent; i++) {
                    if (array->mpfarray[i].pinref != 0)
                        break;
                    mpf = array->mpfarray[i].mpf;
                    if (mpf == NULL)
                        continue;
                    (void)__memp_get_flags(mpf, &lflags);
                    if (!fld_isset(lflags, DB_MPOOL_UNLINK))
                        break;

                    array->mpfarray[i].mpf = NULL;
                    ret = __memp_fclose(mpf, 0);
                    if (ret != 0)
                        goto err;
                }
                if (i == 0)
                    goto increase;
                memmove(&array->mpfarray[0], &array->mpfarray[i],
                        (array->n_extent - i) * sizeof(array->mpfarray[0]));
                memset(&array->mpfarray[array->n_extent - i], '\0', i * sizeof(array->mpfarray[0]));
                array->low_extent += i;
                array->hi_extent += i;
                goto retry;
            } else {
                /*
                 * Increase the size to at least include
                 * the new one and double it.
                 */
increase:
                array->n_extent += offset;
                array->n_extent <<= 2;
            }
alloc:
            if ((ret = __os_realloc(env, array->n_extent * sizeof(struct __qmpf),
                                    &array->mpfarray)) != 0)
                goto err;

            if (less == 1) {
                /*
                 * Move the array up and put the new one
                 * in the first slot.
                 */
                memmove(&array->mpfarray[offset], array->mpfarray,
                        numext * sizeof(array->mpfarray[0]));
                memset(array->mpfarray, 0, offset * sizeof(array->mpfarray[0]));
                memset(&array->mpfarray[numext + offset], 0,
                       (array->n_extent - (numext + offset)) * sizeof(array->mpfarray[0]));
                offset = 0;
            } else
                /* Clear the new part of the array. */
                memset(&array->mpfarray[oldext], 0,
                       (array->n_extent - oldext) * sizeof(array->mpfarray[0]));
        }
    }

    /* Update the low and hi range of saved extents. */
    if (extid < array->low_extent)
        array->low_extent = extid;
    if (extid > array->hi_extent)
        array->hi_extent = extid;

    /* If the extent file is not yet open, open it. */
    if (array->mpfarray[offset].mpf == NULL) {
        /*
         * Stop a runaway walk before it touches the filesystem.
         *
         * first_recno/cur_recno come from the meta page, and a corrupt or
         * hostile one can describe a range spanning most of the recno
         * space (QAM_OUTSIDE_QUEUE treats cur < first as a wrapped queue,
         * so nearly every recno reads as "inside").  A walk over that
         * range asks for one page per record, and each miss costs a
         * filename construction plus a stat(2) -- billions of them.
         * Issue #159.
         *
         * The extent files actually present are the only independent
         * evidence of how far the queue really goes, so bound by them.
         *
         * Three things about the placement, each learned the hard way:
         *
         * - This must come AFTER the extent-array management above, which
         *   closes idle extent files when their pinref drops to zero.
         *   Returning before it leaks extents until __memp_alloc() spins
         *   waiting for buffer-cache space -- a hang, not a fix.
         * - Only when not creating: a writer legitimately extends past
         *   every existing extent.
         * - From the CACHED bound only.  __qam_extent_maxpage() reads the
         *   directory, so consulting it per probe would replace one
         *   stat(2) with a whole readdir and make the DoS worse.  The
         *   cache is dropped below when an extent is created, which is the
         *   only way a legitimately higher page can appear.
         *
         * PGNO_INVALID means no extent exists at all, so no page can be
         * found; treating that as "in range" is how the scan stayed
         * unbounded.
         */
        if (!flags_isset(flags, DB_MPOOL_CREATE)) {
            if (!qp->q_maxpage_valid && __qam_extent_maxpage(dbp, &qp->q_maxpage) == 0)
                qp->q_maxpage_valid = 1;
            if (qp->q_maxpage_valid && (qp->q_maxpage == PGNO_INVALID || pgno > qp->q_maxpage)) {
                ret = DB_PAGE_NOTFOUND;
                goto err;
            }
        }
        QAM_EXNAME(qp, extid, buf, sizeof(buf));
        ret = __memp_fcreate(env, &array->mpfarray[offset].mpf);
        if (ret != 0)
            goto err;
        mpf = array->mpfarray[offset].mpf;
        (void)__memp_set_lsn_offset(mpf, 0);
        (void)__memp_set_pgcookie(mpf, &qp->pgcookie);
        (void)__memp_get_ftype(dbp->mpf, &ftype);
        (void)__memp_set_ftype(mpf, ftype);
        (void)__memp_set_clear_len(mpf, dbp->pgsize);

        /* Set up the fileid for this extent. */
        __qam_exid(dbp, fid, extid);
        (void)__memp_set_fileid(mpf, fid);
        openflags = DB_EXTENT;
        if (flags_isset(flags, DB_MPOOL_CREATE)) {
            openflags |= DB_CREATE;
            /* A new extent may exceed the cached bound. */
            qp->q_maxpage_valid = 0;
        }
        if (f_isset(dbp->flags, DB_AM_RDONLY))
            openflags |= DB_RDONLY;
        if (f_isset((env->env_dbenv)->flags, DB_ENV_DIRECT_DB))
            openflags |= DB_DIRECT;
        if ((ret = __memp_fopen(mpf, NULL, buf, NULL, openflags, qp->mode, dbp->pgsize)) != 0) {
            array->mpfarray[offset].mpf = NULL;
            (void)__memp_fclose(mpf, 0);
            goto err;
        }
    }

    /*
     * We have found the right file.  Update its ref count
     * before dropping the dbp mutex so it does not go away.
     */
    mpf = array->mpfarray[offset].mpf;
    if (mode == QAM_PROBE_GET)
        array->mpfarray[offset].pinref++;

    /*
     * If we may create the page, then we are writing,
     * the file may nolonger be empty after this operation
     * so we clear the UNLINK flag.
     */
    if (flags_isset(flags, DB_MPOOL_CREATE))
        (void)__memp_set_flags(mpf, DB_MPOOL_UNLINK, 0);

err:
    do { if ((dbp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbp->mutex) != 0) return DB_RUNRECOVERY; } while (0);

    if (ret == 0) {
        pgno--;
        pgno %= qp->page_ext;
        switch (mode) {
        case QAM_PROBE_GET:
            ret = __memp_fget(mpf, &pgno, dbc->thread_info, dbc->txn, flags, addrp);
            if (ret == 0)
                return 0;
            break;
        case QAM_PROBE_PUT:
            ret = __memp_fput(mpf, dbc->thread_info, addrp, dbp->priority);
            break;
        case QAM_PROBE_DIRTY:
            return (__memp_dirty(mpf, addrp, dbc->thread_info, dbc->txn, dbp->priority, flags));
        case QAM_PROBE_MPF:
            *(DB_MPOOLFILE **)addrp = mpf;
            return 0;
        }

        if ((dbp->mutex) != MUTEX_INVALID && mutex_lock(env, dbp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        /* Recalculate because we dropped the lock. */
        offset = extid - array->low_extent;
        DB_ASSERT(env, array->mpfarray[offset].pinref > 0);
        if (--array->mpfarray[offset].pinref == 0 && (mode == QAM_PROBE_GET || ret == 0)) {
            /* Check to see if this file will be unlinked. */
            (void)__memp_get_flags(mpf, &flags);
            if (flags_isset(flags, DB_MPOOL_UNLINK)) {
                array->mpfarray[offset].mpf = NULL;
                if ((t_ret = __memp_fclose(mpf, 0)) != 0 && ret == 0)
                    ret = t_ret;
            }
        }
        if ((dbp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbp->mutex) != 0)
            return DB_RUNRECOVERY;
    }
    return ret;
}

/*
 *	Find the highest page number that any extent file present on disk can
 *	hold.
 *
 * A queue's meta page records first_recno/cur_recno, and the page numbers
 * derived from them are trusted from the file.  For a queue with extents the
 * main .db file holds only the meta page -- every data page lives in a separate
 * __dbq.<name>.<extid> file -- so the main file's size says nothing at all about
 * which pages may exist.  The only on-disk evidence of the queue's true extent
 * is which extent files are actually there, so read the directory once and take
 * the largest id.
 *
 * A missing extent is NOT an error: consuming from a queue unlinks extents and
 * legitimately leaves holes.  This gives a bound on where the queue *ends*, not
 * a claim that everything below it is present.
 *
 * *maxpagep is set to PGNO_INVALID when no extent file exists at all, which is
 * a legitimate state (a newly created or fully consumed queue).
 */
int __qam_extent_maxpage(struct db *dbp, db_pgno_t *maxpagep)
{
    unsigned long extid, maxextid;
    int cnt, i, found, ret;
    char *buf, *dirbuf, **names;

    struct __env *env = dbp->env;
    QUEUE *qp = (QUEUE *)dbp->q_internal;
    buf = dirbuf = NULL;
    names = NULL;
    cnt = 0;
    found = 0;
    maxextid = 0;
    *maxpagep = PGNO_INVALID;

    /* No extents configured, or nothing to look at: nothing to bound. */
    if (qp->page_ext == 0 || qp->name == NULL || f_isset(dbp->flags, DB_AM_INMEM))
        return 0;

    if ((ret = __db_appname(env, DB_APP_DATA, qp->dir, NULL, &dirbuf)) != 0)
        return ret;
    ret = __os_dirlist(env, dirbuf, 0, &names, &cnt);
    if (ret != 0)
        goto err;

    /* Build the "__dbq.<name>." prefix that this queue's extents share. */
    size_t len = strlen(QUEUE_EXTENT_HEAD) + strlen(qp->name) + 1;
    ret = __os_malloc(env, len, &buf);
    if (ret != 0)
        goto err;
    len = (size_t)snprintf(buf, len, QUEUE_EXTENT_HEAD, qp->name);

    for (i = 0; i < cnt; i++) {
        if (strncmp(names[i], buf, len) != 0)
            continue;
        extid = strtoul(&names[i][len], NULL, 10);
        if (!found || extid > maxextid) {
            maxextid = extid;
            found = 1;
        }
    }

    /*
     * Pages in extent e are e*page_ext+1 .. (e+1)*page_ext, since
     * QAM_PAGE_EXTENT() is (pgno - 1) / page_ext.  Saturate rather than
     * wrap: a bogus extent file name can be any 32-bit value, and a bound
     * that overflowed to a small number would reject real pages.
     */
    if (found) {
        if (maxextid >= (unsigned long)(PGNO_INVALID - 1) / qp->page_ext)
            *maxpagep = (db_pgno_t)PGNO_INVALID - 1;
        else
            *maxpagep = (db_pgno_t)((maxextid + 1) * qp->page_ext);
    }

err:
    if (names != NULL)
        __os_dirfree(names, cnt);

    free(buf);
    free(dirbuf);
    return ret;
}

/*
 * close an extent.
 *
 * Calculate which extent the page is in and close it.
 * We assume the mpf entry is present.
 */
int __qam_fclose(struct db *dbp, db_pgno_t pgnoaddr)
{

    int ret = 0;
    struct __env *env = dbp->env;
    QUEUE *qp = (QUEUE *)dbp->q_internal;

    if ((dbp->mutex) != MUTEX_INVALID && mutex_lock(env, dbp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;

    uint32_t extid = QAM_PAGE_EXTENT(dbp, pgnoaddr);
    MPFARRAY *array = &qp->array1;
    if (array->low_extent > extid || array->hi_extent < extid)
        array = &qp->array2;
    uint32_t offset = extid - array->low_extent;

    DB_ASSERT(env, extid >= array->low_extent && offset < array->n_extent);

    /* If other threads are still using this file, leave it. */
    if (array->mpfarray[offset].pinref != 0)
        goto done;

    DB_MPOOLFILE *mpf = array->mpfarray[offset].mpf;
    array->mpfarray[offset].mpf = NULL;
    ret = __memp_fclose(mpf, 0);

done:
    do { if ((dbp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbp->mutex) != 0) return DB_RUNRECOVERY; } while (0);
    return ret;
}

/*
 * remove an extent.
 *
 * Calculate which extent the page is in and remove it.  There is no way
 * to remove an extent without probing it first and seeing that is is empty
 * so we assume the mpf entry is present.
 */
int __qam_fremove(struct db *dbp, db_pgno_t pgnoaddr)
{

    QUEUE *qp = (QUEUE *)dbp->q_internal;
    struct __env *env = dbp->env;
    int ret = 0;

    if ((dbp->mutex) != MUTEX_INVALID && mutex_lock(env, dbp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;

    uint32_t extid = QAM_PAGE_EXTENT(dbp, pgnoaddr);
    MPFARRAY *array = &qp->array1;
    if (array->low_extent > extid || array->hi_extent < extid)
        array = &qp->array2;
    uint32_t offset = extid - array->low_extent;

    DB_ASSERT(env, extid >= array->low_extent && offset < array->n_extent);

    DB_MPOOLFILE *mpf = array->mpfarray[offset].mpf;
    /* This extent my already be marked for delete and closed. */
    if (mpf == NULL)
        goto err;

    /*
     * The log must be flushed before the file is deleted.  We depend on
     * the log record of the last delete to recreate the file if we crash.
     */
    if (env_logging_on(env) && (ret = __log_flush(env, NULL)) != 0)
        goto err;

    (void)__memp_set_flags(mpf, DB_MPOOL_UNLINK, 1);
    /* Someone could be real slow, let them close it down. */
    if (array->mpfarray[offset].pinref != 0)
        goto err;
    array->mpfarray[offset].mpf = NULL;
    ret = __memp_fclose(mpf, 0);
    if (ret != 0)
        goto err;

    /*
     * If the file is at the bottom of the array
     * shift things down and adjust the end points.
     */
    if (offset == 0) {
        memmove(array->mpfarray, &array->mpfarray[1],
                (array->hi_extent - array->low_extent) * sizeof(array->mpfarray[0]));
        array->mpfarray[array->hi_extent - array->low_extent].mpf = NULL;
        if (array->low_extent != array->hi_extent)
            array->low_extent++;
    } else {
        if (extid == array->hi_extent)
            array->hi_extent--;
    }

err:
    do { if ((dbp->mutex) != MUTEX_INVALID && mutex_unlock(env, dbp->mutex) != 0) return DB_RUNRECOVERY; } while (0);

    return ret;
}

/*
 *	Flush the database cache.
 */
int __qam_sync(struct db *dbp)
{
    int ret;
    /*
     * We can't easily identify the extent files associated with a specific
     * Queue file, so flush all Queue extent files.
     */
    ret = __memp_fsync(dbp->mpf);
    if (ret != 0)
        return ret;
    if (((QUEUE *)dbp->q_internal)->page_ext != 0)
        return (__memp_sync_int(dbp->env, NULL, 0, DB_SYNC_QUEUE_EXTENT, NULL, NULL));
    return 0;
}

/*
 * generate a list of extent files.
 *	Another thread may close the handle so this should only
 *	be used single threaded or with care.
 */
int __qam_gen_filelist(struct db *dbp, DB_THREAD_INFO *ip, QUEUE_FILELIST **filelistp)
{
    DBC *dbc;
    QMETA *meta;
    size_t extent_cnt;
    db_recno_t i, current, first, stop, rec_extent;
    int ret;

    struct __env *env = dbp->env;
    DB_MPOOLFILE *mpf = dbp->mpf;
    QUEUE *qp = (QUEUE *)dbp->q_internal;
    *filelistp = NULL;

    if (qp->page_ext == 0)
        return 0;

    /* This may happen during metapage recovery. */
    if (qp->name == NULL)
        return 0;

    /* Find out the first and last record numbers in the database. */
    i = PGNO_BASE_MD;
    if ((ret = __memp_fget(mpf, &i, ip, NULL, 0, &meta)) != 0)
        return ret;

    current = meta->cur_recno;
    first = meta->first_recno;

    ret = __memp_fput(mpf, ip, meta, dbp->priority);
    if (ret != 0)
        return ret;

    /*
     * Allocate the extent array.  Calculate the worst case number of
     * pages and convert that to a count of extents.   The count of
     * extents has 3 or 4 extra slots:
     *   roundoff at first (e.g., current record in extent);
     *   roundoff at current (e.g., first record in extent);
     *   NULL termination; and
     *   UINT32_MAX wraparound (the last extent can be small).
     */
    rec_extent = qp->rec_page * qp->page_ext;
    if (current >= first)
        extent_cnt = (current - first) / rec_extent + 3;
    else
        extent_cnt = (current + (UINT32_MAX - first)) / rec_extent + 4;

    if (extent_cnt == 0)
        return 0;
    {
        size_t alloc_num = extent_cnt;
        size_t alloc_size = sizeof(QUEUE_FILELIST);
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        *filelistp = calloc(alloc_num, alloc_size);
        ret = 0;
        if (*filelistp == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0)
        return ret;
    QUEUE_FILELIST *fp = *filelistp;
    if ((ret = __db_cursor(dbp, ip, NULL, &dbc, 0)) != 0)
        return ret;

again:
    if (current >= first)
        stop = current;
    else
        stop = UINT32_MAX;

    /*
     * Make sure that first is at the same offset in the extent as stop.
     * This guarantees that the stop will be reached in the loop below,
     * even if it is the only record in its extent.  This calculation is
     * safe because first won't move out of its extent.
     */
    first -= first % rec_extent;
    first += stop % rec_extent;

    for (i = first; i >= first && i <= stop; i += rec_extent) {
        if ((ret = __qam_fprobe(dbc, QAM_RECNO_PAGE(dbp, i), &fp->mpf, QAM_PROBE_MPF, dbp->priority,
                                0)) != 0) {
            if (ret == ENOENT)
                continue;
            goto err;
        }
        fp->id = QAM_RECNO_EXTENT(dbp, i);
        fp++;
        DB_ASSERT(env, (size_t)(fp - *filelistp) < extent_cnt);
    }

    if (current < first) {
        first = 1;
        goto again;
    }

err:
    (void)__dbc_close(dbc);
    return ret;
}

/*
 * generate a list of extent files names.
 */
int __qam_extent_names(struct __env *env, char *name, char ***namelistp)
{
    struct db *dbp;
    DB_THREAD_INFO *ip;
    QUEUE *qp;
    QUEUE_FILELIST *filelist, *fp;
    size_t len;
    int cnt, ret, t_ret;
    char buf[DB_MAXPATHLEN], **cp, *freep;

    *namelistp = NULL;
    filelist = NULL;
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __db_create_internal(&dbp, env, 0);
    if (ret != 0)
        return ret;
    if ((ret = __db_open(dbp, ip, NULL, name, NULL, DB_QUEUE, DB_RDONLY, 0, PGNO_BASE_MD)) != 0)
        goto done;
    qp = dbp->q_internal;
    if (qp->page_ext == 0)
        goto done;

    ret = __qam_gen_filelist(dbp, ip, &filelist);
    if (ret != 0)
        goto done;

    if (filelist == NULL)
        goto done;

    cnt = 0;
    for (fp = filelist; fp->mpf != NULL; fp++)
        cnt++;

    /* Preserve the name buffer allowance with the literal separator. */
    len = (size_t)cnt *
          (sizeof(**namelistp) + strlen(QUEUE_EXTENT) + strlen(qp->dir) + strlen(qp->name) + 7);

    ret = __os_malloc(dbp->env, len, namelistp);
    if (ret != 0)
        goto done;
    cp = *namelistp;
    freep = (char *)(cp + cnt + 1);
    for (fp = filelist; fp->mpf != NULL; fp++) {
        QAM_EXNAME(qp, fp->id, buf, sizeof(buf));
        len = strlen(buf);
        *cp++ = freep;
        (void)strcpy(freep, buf);
        freep += len + 1;
    }
    *cp = NULL;

done:
    if (filelist != NULL)
        free(filelist);
    if ((t_ret = __db_close(dbp, NULL, DB_NOSYNC)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Generate a fileid for an extent based on the fileid of the main
 * file.  Since we do not log schema creates/deletes explicitly, the log
 * never captures the fileid of an extent file.  In order that masters and
 * replicas have the same fileids (so they can explicitly delete them), we
 * use computed fileids for the extent files of Queue files.
 *
 * An extent file id retains the low order 12 bytes of the file id and
 * overwrites the dev/inode fields, placing a 0 in the inode field, and
 * the extent number in the dev field.
 */
void __qam_exid(struct db *dbp, uint8_t *fidp, uint32_t exnum)
{
    int i;
    uint8_t *p;

    /* Copy the fileid from the master. */
    memcpy(fidp, dbp->fileid, DB_FILE_ID_LEN);

    /* The first four bytes are the inode or the FileIndexLow; 0 it. */
    for (i = sizeof(uint32_t); i > 0; --i)
        *fidp++ = 0;

    /* The next four bytes are the dev/FileIndexHigh; insert the exnum . */
    for (p = (uint8_t *)&exnum, i = sizeof(uint32_t); i > 0; --i)
        *fidp++ = *p++;
}

/*
 *	Remove or rename  extent files associated with a particular file.
 * This is to remove or rename (both in mpool and the file system) any
 * extent files associated with the given dbp.
 * This is either called from the QUEUE remove or rename methods or
 * when undoing a transaction that created the database.
 */
int __qam_nameop(struct db *dbp, DB_TXN *txn, const char *newname, qam_name_op op)
{
    struct __env *env;
    QUEUE *qp;
    size_t exlen, fulllen, len;
    uint8_t fid[DB_FILE_ID_LEN];
    uint32_t exid;
    int cnt, i, ret, t_ret;
    char buf[DB_MAXPATHLEN], nbuf[DB_MAXPATHLEN], sepsave;
    char *endname, *endpath, *exname, *fullname, **names;
    char *ndir, *namep, *new, *cp;

    env = dbp->env;
    qp = (QUEUE *)dbp->q_internal;
    cnt = ret = t_ret = 0;
    namep = exname = fullname = NULL;
    names = NULL;

    /* If this isn't a queue with extents, we're done. */
    if (qp->page_ext == 0)
        return 0;

    /*
     * Generate the list of all queue extents for this file (from the
     * file system) and then cycle through removing them and evicting
     * from mpool.  We have two modes of operation here.  If we are
     * undoing log operations, then do not write log records and try
     * to keep going even if we encounter failures in nameop.  If we
     * are in mainline code, then return as soon as we have a problem.
     * Memory allocation errors (__db_appname, __os_malloc) are always
     * considered failure.
     *
     * Set buf to : dir/__dbq.NAME.0 and fullname to HOME/dir/__dbq.NAME.0
     * or, in the case of an absolute path: /dir/__dbq.NAME.0
     */
    QAM_EXNAME(qp, 0, buf, sizeof(buf));
    ret = __db_appname(env, DB_APP_DATA, buf, &dbp->dirname, &fullname);
    if (ret != 0)
        return ret;

    /* We should always have a path separator here. */
    endpath = __db_rpath(fullname);
    if (endpath == NULL) {
        ret = EINVAL;
        goto err;
    }
    sepsave = *endpath;
    *endpath = '\0';

    /*
     * Get the list of all names in the directory and restore the
     * path separator.
     */
    ret = __os_dirlist(env, fullname, 0, &names, &cnt);
    if (ret != 0)
        goto err;
    *endpath = sepsave;

    /* If there aren't any names, don't allocate any space. */
    if (cnt == 0)
        goto err;

    /*
     * Now, make endpath reference the queue extent names upon which
     * we can match.  Then we set the end of the path to be the
     * beginning of the extent number, and we can compare the bytes
     * between endpath and endname (__dbq.NAME.).
     */
    endpath++;
    endname = strrchr(endpath, '.');
    if (endname == NULL) {
        ret = EINVAL;
        goto err;
    }
    ++endname;
    *endname = '\0';
    len = strlen(endpath);
    fulllen = strlen(fullname);

    /* Allocate space for a full extent name.  */
    exlen = fulllen + 20;
    ret = __os_malloc(env, exlen, &exname);
    if (ret != 0)
        goto err;

    ndir = new = NULL;
    if (newname != NULL) {
        ret = __os_strdup(env, newname, &namep);
        if (ret != 0)
            goto err;
        ndir = namep;
        new = __db_rpath(namep);
        if (new != NULL)
            *new ++= '\0';
        else {
            new = namep;
            ndir = PATH_DOT;
        }
    }
    for (i = 0; i < cnt; i++) {
        /* Check if this is a queue extent file. */
        if (strncmp(names[i], endpath, len) != 0)
            continue;
        /* Make sure we have all numbers. foo.db vs. foo.db.0. */
        for (cp = &names[i][len]; *cp != '\0'; cp++)
            if (!isdigit((int)*cp))
                break;
        if (*cp != '\0')
            continue;

        /*
         * We have a queue extent file.  We need to generate its
         * name and its fileid.
         */
        exid = (uint32_t)strtoul(names[i] + len, NULL, 10);
        __qam_exid(dbp, fid, exid);

        switch (op) {
        case QAM_NAME_DISCARD:
            snprintf(exname, exlen, "%s%s", fullname, names[i] + len);
            if ((t_ret = __memp_nameop(dbp->env, fid, NULL, exname, NULL,
                                       f_isset(dbp->flags, DB_AM_INMEM))) != 0 &&
                ret == 0)
                ret = t_ret;
            break;

        case QAM_NAME_RENAME:
            snprintf(nbuf, sizeof(nbuf), QUEUE_EXTENT, ndir, new, exid);
            QAM_EXNAME(qp, exid, buf, sizeof(buf));
            if ((ret = __fop_rename(env, txn, buf, nbuf, &dbp->dirname, fid, DB_APP_DATA, 1,
                                    f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
                goto err;
            break;

        case QAM_NAME_REMOVE:
            QAM_EXNAME(qp, exid, buf, sizeof(buf));
            if ((ret = __fop_remove(env, txn, fid, buf, &dbp->dirname, DB_APP_DATA,
                                    f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
                goto err;
            break;
        }
    }

err:
    free(fullname);
    free(exname);
    free(namep);
    if (names != NULL)
        __os_dirfree(names, cnt);
    return ret;
}

/*
 * reset the lsns for extents.
 */
int __qam_lsn_reset(struct db *dbp, DB_THREAD_INFO *ip)
{
    QUEUE_FILELIST *filelist, *fp;
    int ret;

    QUEUE *qp = dbp->q_internal;
    if (qp->page_ext == 0)
        return 0;

    ret = __qam_gen_filelist(dbp, ip, &filelist);
    if (ret != 0)
        return ret;

    if (filelist == NULL)
        return ret;

    for (fp = filelist; fp->mpf != NULL; fp++)
        if ((ret = __db_lsn_reset(fp->mpf, ip)) != 0)
            break;

    free(filelist);
    return ret;
}

/*
 * __qam_backup_extents--
 *	Routine to safely copy the active queue extents of a database.
 */
int __qam_backup_extents(struct db *dbp, DB_THREAD_INFO *ip, const char *target, uint32_t flags)
{
    DB_FH *filep;
    QUEUE *qp;
    QUEUE_FILELIST *fp, *filelist;
    int ret, t_ret;
    char buf[DB_MAXPATHLEN];
    void *handle;

    ret = __qam_gen_filelist(dbp, ip, &filelist);
    if (ret != 0)
        return ret;

    if (filelist == NULL)
        return 0;

    qp = dbp->q_internal;

    for (fp = filelist; fp->mpf != NULL; fp++) {
        QAM_EXNAME(qp, fp->id, buf, sizeof(buf));
        ret = __memp_backup_open(dbp->dbenv->env, fp->mpf, buf, target, flags, &filep,
                                      &handle);
        if (ret == 0)
            ret = __memp_backup_mpf(dbp->dbenv->env, fp->mpf, ip, 0, fp->mpf->mfp->last_pgno, filep,
                                    handle, flags);
        if ((t_ret = __memp_backup_close(dbp->dbenv->env, fp->mpf, buf, filep, handle)) != 0 &&
            ret == 0)
            ret = t_ret;
        if (ret != 0)
            break;
    }

    free(filelist);

    return ret;
}
