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
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/db_swap.h"
#include "dbinc/fop.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"

static void __heap_init_meta(struct db *, HEAPMETA *, db_pgno_t, struct db_lsn *);

/*
 *	Open a heap.
 */
int __heap_open(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name __attribute__((unused)), db_pgno_t base_pgno,
    uint32_t flags)
{
    db_pgno_t npgs;

    HEAP *h = (HEAP *)dbp->heap_internal;

    int ret = __heap_read_meta(dbp, ip, txn, base_pgno, flags);

    if (h->gbytes != 0 || h->bytes != 0) {
        /*
         * We don't have to worry about rounding with gbytes, as pgsize
         * is always a multiple of 2, but we round up if bytes isn't
         * a multiple of the page size.
         */
        npgs = (db_pgno_t)(h->gbytes * (GIGABYTE / dbp->pgsize));
        npgs += (db_pgno_t)((h->bytes + dbp->pgsize - 1) / dbp->pgsize);
        h->maxpgno = npgs - 1;
        if (h->maxpgno < FIRST_HEAP_DPAGE) {
            __db_errx(dbp->env, "requested database size is too small");
            return EINVAL;
        }
    } else
        /* If not fixed size heap, set maxregion to maximum value */
        h->maxpgno = UINT32_MAX;

    return ret;
}

int __heap_metachk(struct db *dbp, const char *name, HEAPMETA *hm)
{
    int ret;

    struct __env *env = dbp->env;
    HEAP *h = (HEAP *)dbp->heap_internal;

    /*
     * At this point, all we know is that the magic number is for a Heap.
     * Check the version, the database may be out of date.
     */
    uint32_t vers = hm->dbmeta.version;
    if (f_isset(dbp->flags, DB_AM_SWAP))
        M_32_SWAP(vers);
    switch (vers) {
    case 1:
        break;
    default:
        __db_errx(env, "%s: unsupported heap version: %lu", name, (unsigned long)vers);
        return EINVAL;
    }

    /* Swap the page if needed. */
    if (f_isset(dbp->flags, DB_AM_SWAP) && (ret = __heap_mswap((PAGE *)hm)) != 0)
        return ret;

    /* Check application info against metadata info. */
    if (h->gbytes != 0 || h->bytes != 0)
        if (h->gbytes != hm->gbytes || h->bytes != hm->bytes) {
            __db_errx(env,
                      DB_STR_A("1155",
                               "%s: specified heap size does not match size set in database", "%s"),
                      name);
            return EINVAL;
        }

    /* Set the page size. */
    dbp->pgsize = hm->dbmeta.pagesize;

    /* Copy the file's ID. */
    memcpy(dbp->fileid, hm->dbmeta.uid, DB_FILE_ID_LEN);

    return 0;
}

/*
 *	Read the meta page and set up the internal structure.
 */
int __heap_read_meta(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, db_pgno_t meta_pgno, uint32_t flags __attribute__((unused)))
{
    DBC *dbc;
    struct db_lock metalock;
    int ret, t_ret;


    HEAPMETA *meta = NULL;
    HEAP *h = dbp->heap_internal;
    lock_init(&metalock);
    DB_MPOOLFILE *mpf = dbp->mpf;
    ret = 0;

    /* Get a cursor.  */
    ret = __db_cursor(dbp, ip, txn, &dbc, 0);
    if (ret != 0)
        return ret;

    /* Get the metadata page. */
    ret = __db_lget(dbc, 0, meta_pgno, DB_LOCK_READ, 0, &metalock);
    if (ret != 0)
        goto err;
    ret = __memp_fget(mpf, &meta_pgno, ip, dbc->txn, 0, &meta);
    if (ret != 0)
        goto err;

    /*
     * If the magic number is set, the heap has been created.  Correct
     * any fields that may not be right.  Note, all of the local flags
     * were set by struct db->open.
     *
     * Otherwise, we'd better be in recovery or abort, in which case the
     * metadata page will be created/initialized elsewhere.
     */
    if (meta->dbmeta.magic == DB_HEAPMAGIC) {
        /*
         * region_size comes from the (possibly corrupt) on-disk meta
         * page and is used as a divisor via HEAP_REGION_SIZE(dbp)+1 in
         * HEAP_REGION_PGNO / HEAP_REGION_NUM.  A region_size of 0 or of
         * UINT32_MAX (so the +1 wraps to 0) would divide by zero; any
         * value larger than the per-page region count is impossible for
         * this page size.  Reject it before it is trusted, mirroring the
         * bound __heap_new_file already enforces on creation.
         */
        if (meta->region_size == 0 || meta->region_size > HEAP_REGION_COUNT(dbp, dbp->pgsize)) {
            __db_errx(dbp->env, DB_STR_A("1169", "region size may not be larger than %lu", "%lu"),
                      (unsigned long)HEAP_REGION_COUNT(dbp, dbp->pgsize));
            ret = EINVAL;
            goto err;
        }
        h->curregion = meta->curregion;
        h->curpgindx = 0;
        h->gbytes = meta->gbytes;
        h->bytes = meta->bytes;
        h->region_size = meta->region_size;

        if (dbmeta_get_pgno(&meta->dbmeta) == PGNO_BASE_MD && !f_isset(dbp->flags, DB_AM_RECOVER))
            __memp_set_last_pgno(mpf, meta->dbmeta.last_pgno);
    } else {
        DB_ASSERT(dbp->env, env_is_recovering(dbp->env) || f_isset(dbp->flags, DB_AM_RECOVER));
    }

err: /* Put the metadata page back. */
    if (meta != NULL && (t_ret = __memp_fput(mpf, ip, meta, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __LPUT(dbc, metalock)) != 0 && ret == 0)
        ret = t_ret;

    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

/*
 * Create the necessary pages to begin a new database file.
 */
int __heap_new_file(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, DB_FH *fhp, const char *name)
{
    struct db_dbt pdbt;
    struct db_lsn lsn;
    DB_PGINFO pginfo;
    HEAPMETA *meta;
    HEAPPG *region;
    db_pgno_t pgno;
    int ret, t_ret;

    struct __env *env = dbp->env;
    DB_MPOOLFILE *mpf = dbp->mpf;
    void *buf = NULL;
    HEAP *h = (HEAP *)dbp->heap_internal;
    uint32_t max_size = HEAP_REGION_COUNT(dbp, dbp->pgsize);

    if (h->region_size == 0)
        h->region_size =
            HEAP_DEFAULT_REGION_MAX(dbp) > max_size ? max_size : HEAP_DEFAULT_REGION_MAX(dbp);
    else if (h->region_size > max_size) {
        __db_errx(dbp->env, DB_STR_A("1177", "region size may not be larger than %lu", "%lu"),
                  (unsigned long)max_size);
        return EINVAL;
    }

    if (f_isset(dbp->flags, DB_AM_INMEM)) {
        /* Build the meta-data page. */
        pgno = PGNO_BASE_MD;
        if ((ret = __memp_fget(mpf, &pgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &meta)) != 0)
            return ret;
        lsn_set_not_logged(&lsn);
        __heap_init_meta(dbp, meta, PGNO_BASE_MD, &lsn);
        ret = __db_log_page(dbp, txn, &lsn, pgno, (PAGE *)meta);
        if ((t_ret = __memp_fput(mpf, ip, meta, dbp->priority)) != 0 && ret == 0)
            ret = t_ret;
        meta = NULL;
        if (ret != 0)
            goto err;

        /* Build the first region page. */
        pgno = 1;
        if ((ret = __memp_fget(mpf, &pgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &region)) !=
            0)
            goto err;
        memset(region, 0, dbp->pgsize);

        heap_page_init(region, dbp->pgsize, 1, P_IHEAP);
        lsn_set_not_logged(&region->lsn);
        ret = __db_log_page(dbp, txn, &region->lsn, pgno, (PAGE *)region);
        if ((t_ret = __memp_fput(mpf, ip, region, dbp->priority)) != 0 && ret == 0)
            ret = t_ret;
        region = NULL;
        if (ret != 0)
            goto err;
    } else {
        memset(&pdbt, 0, sizeof(pdbt));

        /* Build the meta-data page. */
        pginfo.db_pagesize = dbp->pgsize;
        pginfo.flags = f_isset(dbp->flags, (DB_AM_CHKSUM | DB_AM_ENCRYPT | DB_AM_SWAP));
        pginfo.type = dbp->type;
        pdbt.data = &pginfo;
        pdbt.size = sizeof(pginfo);
        {
            size_t alloc_num = 1;
            size_t alloc_size = dbp->pgsize;
            if (alloc_num == 0 || alloc_size == 0)
                alloc_num = alloc_size = 1;
            buf = calloc(alloc_num, alloc_size);
            ret = 0;
            if (buf == NULL) {
                ret = errno;
                __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
            }
        }
        if (ret != 0)
            return ret;
        meta = (HEAPMETA *)buf;
        lsn_set_not_logged(&lsn);
        __heap_init_meta(dbp, meta, PGNO_BASE_MD, &lsn);
        if ((ret = __db_pgout(dbp->dbenv, PGNO_BASE_MD, meta, &pdbt)) != 0)
            goto err;
        if ((ret = __fop_write(env, txn, name, dbp->dirname, DB_APP_DATA, fhp, dbp->pgsize, 0, 0,
                               buf, dbp->pgsize, 1,
                               f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
            goto err;
        meta = NULL;

        /* Build the first region page */
        memset(buf, 0, dbp->pgsize);
        region = (HEAPPG *)buf;
        heap_page_init(region, dbp->pgsize, 1, P_IHEAP);
        lsn_set_not_logged(&region->lsn);
        ret = __db_pgout(dbp->dbenv, region->pgno, region, &pdbt);
        if (ret != 0)
            goto err;
        if ((ret = __fop_write(env, txn, name, dbp->dirname, DB_APP_DATA, fhp, dbp->pgsize, 1, 0,
                               buf, dbp->pgsize, 1,
                               f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
            goto err;
        region = NULL;
    }

err:
    if (buf != NULL)
        free(buf);
    return ret;
}

/*
 * Create a region page
 */
int __heap_create_region(DBC *dbc, db_pgno_t pgno)
{
    struct db_lock meta_lock;
    HEAPMETA *meta;
    int ret, t_ret;

    lock_init(&meta_lock);
    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HEAPPG *region = NULL;

    /* We may need to update the last page number on the metadata page. */
    db_pgno_t meta_pgno = PGNO_BASE_MD;
    if ((ret = __db_lget(dbc, LCK_ALWAYS, meta_pgno, DB_LOCK_WRITE, 0, &meta_lock)) != 0)
        return ret;
    if ((ret = __memp_fget(mpf, &meta_pgno, dbc->thread_info, NULL, DB_MPOOL_DIRTY, &meta)) != 0) {
        (void)__LPUT(dbc, meta_lock);
        return ret;
    }

    ret =
        __memp_fget(mpf, &pgno, dbc->thread_info, NULL, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &region);

    if (ret != 0 || region->pgno != 0)
        /*
         * There's been an error or someone got here before us and
         * created the page. Either way, our work here is done.
         */
        goto done;

    /* Log the page creation. */
    if (DBC_LOGGING(dbc)) {
        if ((ret = __heap_pg_alloc_log(dbp, dbc->txn, dbmeta_lsn_ref(&meta->dbmeta), 0, dbmeta_lsn_ref(&meta->dbmeta), meta_pgno, pgno,
                                       (uint32_t)P_IHEAP, meta->dbmeta.last_pgno)) != 0)
            goto done;
    } else
        lsn_set_not_logged(dbmeta_lsn_ref(&meta->dbmeta));

    memset((void *)region, 0, dbp->pgsize);
    heap_page_init(region, dbp->pgsize, pgno, P_IHEAP);
    heap_page_set_lsn(region, dbmeta_get_lsn(&meta->dbmeta));

    /*
     * We may have created a page earlier with a larger page number
     * check before updating the metadata page.
     */
    if (pgno > meta->dbmeta.last_pgno)
        meta->dbmeta.last_pgno = pgno;
    if (HEAP_REGION_NUM(dbp, pgno) > meta->nregions)
        meta->nregions = HEAP_REGION_NUM(dbp, pgno);

done:
    if (region != NULL &&
        (t_ret = __memp_fput(mpf, dbc->thread_info, region, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;

    ret = __memp_fput(mpf, dbc->thread_info, meta, dbc->priority);
    if ((t_ret = __TLPUT(dbc, meta_lock)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

static void __heap_init_meta(struct db *dbp, HEAPMETA *meta, db_pgno_t pgno, struct db_lsn *lsnp)
{

    struct __env *env = dbp->env;
    HEAP *h = dbp->heap_internal;

    memset(meta, 0, sizeof(HEAPMETA));
    meta->dbmeta.lsn = *lsnp;
    meta->dbmeta.pgno = pgno;
    meta->dbmeta.magic = DB_HEAPMAGIC;
    meta->dbmeta.version = DB_HEAPVERSION;
    meta->dbmeta.pagesize = dbp->pgsize;
    if (f_isset(dbp->flags, DB_AM_CHKSUM))
        fld8_set(&meta->dbmeta.metaflags, DBMETA_CHKSUM);
    if (f_isset(dbp->flags, DB_AM_ENCRYPT)) {
        meta->dbmeta.encrypt_alg = env->env_crypto_handle->alg;
        DB_ASSERT(env, meta->dbmeta.encrypt_alg != 0);
        meta->crypto_magic = meta->dbmeta.magic;
    }
    meta->dbmeta.type = P_HEAPMETA;
    meta->dbmeta.free = PGNO_INVALID;
    meta->dbmeta.last_pgno = FIRST_HEAP_RPAGE;
    memcpy(meta->dbmeta.uid, dbp->fileid, DB_FILE_ID_LEN);
    meta->gbytes = h->gbytes;
    meta->bytes = h->bytes;
    meta->region_size = h->region_size;
    meta->nregions = 1;
    meta->curregion = 1;
}
