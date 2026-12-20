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

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/hash.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/btree.h"
#include "dbinc/fop.h"


int __ham_open(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, db_pgno_t base_pgno,
    uint32_t flags)
{
    int ret, t_ret;

    struct __env *env = dbp->env;
    DBC *dbc = NULL;

    /*
     * Get a cursor.  If DB_CREATE is specified, we may be creating
     * pages, and to do that safely in CDB we need a write cursor.
     * In STD_LOCKING mode, we'll synchronize using the meta page
     * lock instead.
     */
    if ((ret = __db_cursor(dbp, ip, txn, &dbc,
                           (flags_isset(flags, DB_CREATE) && env_cdb_locking(env) ? DB_WRITECURSOR : 0) |
                               (f_isset(dbp->flags, DB_AM_RECOVER) ? DB_RECOVER : 0))) != 0)
        return ret;

    HASH_CURSOR *hcp = (HASH_CURSOR *)dbc->internal;
    HASH *hashp = dbp->h_internal;
    hashp->meta_pgno = base_pgno;
    hashp->revision = dbp->mpf->mfp->revision;
    ret = __ham_get_meta(dbc);
    if (ret != 0)
        goto err;

    /* Initialize the hdr structure.  */
    DBMETA *dbmeta = &hcp->hdr->dbmeta;
    if (dbmeta->magic == DB_HASHMAGIC) {
        /* File exists, verify the data in the header. */
        if (hashp->h_hash == NULL)
            hashp->h_hash = dbmeta->version < 5 ? __ham_func4 : __ham_func5;
        hashp->h_nelem = hcp->hdr->nelem;
        if (f_isset(dbmeta->flags, DB_HASH_DUP))
            f_set(&dbp->flags, DB_AM_DUP);
        if (f_isset(dbmeta->flags, DB_HASH_DUPSORT))
            f_set(&dbp->flags, DB_AM_DUPSORT);
        if (f_isset(dbmeta->flags, DB_HASH_SUBDB))
            f_set(&dbp->flags, DB_AM_SUBDB);
        if (dbmeta_get_pgno(&hcp->hdr->dbmeta) == PGNO_BASE_MD && !f_isset(dbp->flags, DB_AM_RECOVER) &&
            (txn == NULL || !f_isset(txn->flags, TXN_SNAPSHOT)) &&
            (ret = __memp_set_last_pgno(dbp->mpf, dbmeta->last_pgno)) != 0)
            goto err;
    } else if (!env_is_recovering(env) && !f_isset(dbp->flags, DB_AM_RECOVER)) {
        __db_errx(env, DB_STR_A("1124", "%s: Invalid hash meta page %lu", "%s %lu"), name,
                  (unsigned long)base_pgno);
        ret = EINVAL;
    }

    /* Release the meta data page */
    if ((t_ret = __ham_release_meta(dbc)) != 0 && ret == 0)
        ret = t_ret;
err:
    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

int __ham_metachk(struct db *dbp, const char *name, HMETA *hashm)
{
    int ret;

    struct __env *env = dbp->env;

    /*
     * At this point, all we know is that the magic number is for a Hash.
     * Check the version, the database may be out of date.
     */
    uint32_t vers = hashm->dbmeta.version;
    if (f_isset(dbp->flags, DB_AM_SWAP))
        M_32_SWAP(vers);
    switch (vers) {
    case 4:
    case 5:
    case 6:
        __db_errx(env,
                  DB_STR_A("1125", "%s: hash version %lu requires a version upgrade", "%s %lu"),
                  name, (unsigned long)vers);
        return DB_OLD_VERSION;
    case 7:
    case 8:
    case 9:
        break;
    default:
        __db_errx(env, DB_STR_A("1126", "%s: unsupported hash version: %lu", "%s %lu"), name,
                  (unsigned long)vers);
        return EINVAL;
    }

    /* Swap the page if we need to. */
    if (f_isset(dbp->flags, DB_AM_SWAP) && (ret = __ham_mswap(env, (PAGE *)hashm)) != 0)
        return ret;

    /* Check the type. */
    if (dbp->type != DB_HASH && dbp->type != DB_UNKNOWN)
        return EINVAL;
    dbp->type = DB_HASH;
    DB_ILLEGAL_METHOD(dbp, DB_OK_HASH);

    /*
     * Check application info against metadata info, and set info, flags,
     * and type based on metadata info.
     */
    if ((ret = __db_fchk(env, "struct db->open", hashm->dbmeta.flags,
                         DB_HASH_DUP | DB_HASH_SUBDB | DB_HASH_DUPSORT)) != 0)
        return ret;

    if (f_isset((&hashm->dbmeta)->flags, DB_HASH_DUP))
        f_set(&dbp->flags, DB_AM_DUP);
    else if (f_isset(dbp->flags, DB_AM_DUP)) {
        __db_errx(
            env,
            DB_STR_A("1127", "%s: DB_DUP specified to open method but not set in database", "%s"),
            name);
        return EINVAL;
    }

    if (f_isset((&hashm->dbmeta)->flags, DB_HASH_SUBDB))
        f_set(&dbp->flags, DB_AM_SUBDB);
    else if (f_isset(dbp->flags, DB_AM_SUBDB)) {
        __db_errx(
            env,
            DB_STR_A("1128", "%s: multiple databases specified but not supported in file", "%s"),
            name);
        return EINVAL;
    }

    if (f_isset((&hashm->dbmeta)->flags, DB_HASH_DUPSORT)) {
        if (dbp->dup_compare == NULL)
            dbp->dup_compare = __bam_defcmp;
    } else if (dbp->dup_compare != NULL) {
        __db_errx(
            env,
            DB_STR_A("1129", "%s: duplicate sort function specified but not set in database", "%s"),
            name);
        return EINVAL;
    }

    /* Set the page size. */
    dbp->pgsize = hashm->dbmeta.pagesize;

    /* Copy the file's ID. */
    memcpy(dbp->fileid, hashm->dbmeta.uid, DB_FILE_ID_LEN);

    return 0;
}

/*
 * Initialize a hash meta-data page.  We assume that the meta-data page is
 * contiguous with the initial buckets that we create.  If that turns out
 * to be false, we'll fix it up later.  Return the initial number of buckets
 * allocated.
 */
static db_pgno_t __ham_init_meta(struct db *dbp, HMETA *meta, db_pgno_t pgno, struct db_lsn *lsnp)
{
#ifdef HAVE_PARTITION
    DB_PARTITION *part;
#endif
    db_pgno_t nbuckets;
    unsigned int i, l2;

    struct __env *env = dbp->env;
    HASH *hashp = dbp->h_internal;

    if (hashp->h_hash == NULL)
        hashp->h_hash = DB_HASHVERSION < 5 ? __ham_func4 : __ham_func5;

    if (hashp->h_nelem != 0 && hashp->h_ffactor != 0) {
        nbuckets = (hashp->h_nelem - 1) / hashp->h_ffactor + 1;
        l2 = __db_log2(nbuckets > 2 ? nbuckets : 2);
    } else
        l2 = 1;

    /* Now make number of buckets a power of two. */
    nbuckets = (db_pgno_t)(1 << l2);

    memset(meta, 0, sizeof(HMETA));
    meta->dbmeta.lsn = *lsnp;
    meta->dbmeta.pgno = pgno;
    meta->dbmeta.magic = DB_HASHMAGIC;
    meta->dbmeta.version = DB_HASHVERSION;
    meta->dbmeta.pagesize = dbp->pgsize;
    if (f_isset(dbp->flags, DB_AM_CHKSUM))
        fld8_set(&meta->dbmeta.metaflags, DBMETA_CHKSUM);
    if (f_isset(dbp->flags, DB_AM_ENCRYPT)) {
        meta->dbmeta.encrypt_alg = env->env_crypto_handle->alg;
        DB_ASSERT(env, meta->dbmeta.encrypt_alg != 0);
        meta->crypto_magic = meta->dbmeta.magic;
    }
    meta->dbmeta.type = P_HASHMETA;
    meta->dbmeta.free = PGNO_INVALID;
    meta->dbmeta.last_pgno = pgno;
    meta->max_bucket = nbuckets - 1;
    meta->high_mask = nbuckets - 1;
    meta->low_mask = (nbuckets >> 1) - 1;
    meta->ffactor = hashp->h_ffactor;
    meta->nelem = hashp->h_nelem;
    meta->h_charkey = hashp->h_hash(dbp, CHARKEY, sizeof(CHARKEY));
    memcpy(meta->dbmeta.uid, dbp->fileid, DB_FILE_ID_LEN);

    if (f_isset(dbp->flags, DB_AM_DUP))
        f_set(&(&meta->dbmeta)->flags, DB_HASH_DUP);
    if (f_isset(dbp->flags, DB_AM_SUBDB))
        f_set(&(&meta->dbmeta)->flags, DB_HASH_SUBDB);
    if (dbp->dup_compare != NULL)
        f_set(&(&meta->dbmeta)->flags, DB_HASH_DUPSORT);

#ifdef HAVE_PARTITION
    if ((part = dbp->p_internal) != NULL) {
        meta->dbmeta.nparts = part->nparts;
        if (f_isset(part->flags, PART_CALLBACK))
            fld8_set(&meta->dbmeta.metaflags, DBMETA_PART_CALLBACK);
        if (f_isset(part->flags, PART_RANGE))
            fld8_set(&meta->dbmeta.metaflags, DBMETA_PART_RANGE);
    }
#endif

    /*
     * Create the first and second buckets pages so that we have the
     * page numbers for them and we can store that page number in the
     * meta-data header (spares[0]).
     */
    meta->spares[0] = pgno + 1;

    /* Fill in the last fields of the meta data page. */
    for (i = 1; i <= l2; i++)
        meta->spares[i] = meta->spares[0];
    for (; i < NCACHED; i++)
        meta->spares[i] = PGNO_INVALID;

    return nbuckets;
}

/*
 *	Create the necessary pages to begin a new database file.  If name
 * is NULL, then this is an unnamed file, the mpf has been set in the dbp
 * and we simply create the pages using mpool.  In this case, we don't log
 * because we never have to redo an unnamed create and the undo simply
 * frees resources.
 *
 * This code appears more complex than it is because of the two cases (named
 * and unnamed).  The way to read the code is that for each page being created,
 * there are three parts: 1) a "get page" chunk (which either uses malloc'd
 * memory or calls __memp_fget), 2) the initialization, and 3) the "put page"
 * chunk which either does a fop write or an __memp_fput.
 */
int __ham_new_file(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, DB_FH *fhp, const char *name)
{
    struct db_dbt pdbt;
    struct db_lsn lsn;
    DB_PGINFO pginfo;
    int ret;
    db_pgno_t lpgno;

    struct __env *env = dbp->env;
    DB_MPOOLFILE *mpf = dbp->mpf;
    HMETA *meta = NULL;
    PAGE *page = NULL;
    void *buf = NULL;

    if (f_isset(dbp->flags, DB_AM_INMEM)) {
        /* Build meta-data page. */
        lpgno = PGNO_BASE_MD;
        if ((ret = __memp_fget(mpf, &lpgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &meta)) != 0)
            return ret;
        lsn_set_not_logged(&lsn);
        lpgno = __ham_init_meta(dbp, meta, PGNO_BASE_MD, &lsn);
        meta->dbmeta.last_pgno = lpgno;
        ret = __db_log_page(dbp, txn, &lsn, meta->dbmeta.pgno, (PAGE *)meta);
        if (ret != 0)
            goto err;
        ret = __memp_fput(mpf, ip, meta, dbp->priority);
        meta = NULL;
        if (ret != 0)
            goto err;

        /* Allocate the final hash bucket. */
        if ((ret = __memp_fget(mpf, &lpgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &page)) != 0)
            goto err;
        page_init(page, dbp->pgsize, lpgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
        lsn_set_not_logged(&page->lsn);
        ret = __db_log_page(dbp, txn, &page->lsn, lpgno, page);
        if (ret != 0)
            goto err;
        ret = __memp_fput(mpf, ip, page, dbp->priority);
        page = NULL;
        if (ret != 0)
            goto err;
    } else {
        memset(&pdbt, 0, sizeof(pdbt));

        /* Build meta-data page. */
        pginfo.db_pagesize = dbp->pgsize;
        pginfo.type = dbp->type;
        pginfo.flags = f_isset(dbp->flags, (DB_AM_CHKSUM | DB_AM_ENCRYPT | DB_AM_SWAP));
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
                __db_err(dbp->env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
            }
        }
        if (ret != 0)
            return ret;
        meta = (HMETA *)buf;
        lsn_set_not_logged(&lsn);
        lpgno = __ham_init_meta(dbp, meta, PGNO_BASE_MD, &lsn);
        meta->dbmeta.last_pgno = lpgno;
        if ((ret = __db_pgout(env->env_dbenv, PGNO_BASE_MD, meta, &pdbt)) != 0)
            goto err;
        if ((ret = __fop_write(env, txn, name, dbp->dirname, DB_APP_DATA, fhp, dbp->pgsize, 0, 0,
                               buf, dbp->pgsize, 1,
                               f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
            goto err;
        meta = NULL;

        /* Allocate the final hash bucket. */
#ifndef NDEBUG
        memset(buf, 0, dbp->pgsize);
#endif
        page = (PAGE *)buf;
        page_init(page, dbp->pgsize, lpgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
        lsn_set_not_logged(&page->lsn);
        ret = __db_pgout(env->env_dbenv, lpgno, buf, &pdbt);
        if (ret != 0)
            goto err;
        if ((ret = __fop_write(env, txn, name, dbp->dirname, DB_APP_DATA, fhp, dbp->pgsize, lpgno,
                               0, buf, dbp->pgsize, 1,
                               f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
            goto err;
        page = NULL;
    }

err:
    if (buf != NULL)
        free(buf);
    else {
        if (meta != NULL)
            (void)__memp_fput(mpf, ip, meta, dbp->priority);
        if (page != NULL)
            (void)__memp_fput(mpf, ip, page, dbp->priority);
    }
    return ret;
}

/*
 *	Create the necessary pages to begin a new subdatabase.
 */
int __ham_new_subdb(struct db *mdbp, struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn)
{
    struct db_lock lock, metalock, mmlock;
    PAGE *h;
    int i, ret, t_ret;

    struct __env *env = mdbp->env;
    DB_MPOOLFILE *mpf = mdbp->mpf;
    DBC *dbc = NULL;
    HMETA *meta = NULL;
    DBMETA *mmeta = NULL;
    lock_init(&lock);
    lock_init(&metalock);
    lock_init(&mmlock);

    if ((ret = __db_cursor(mdbp, ip, txn, &dbc, env_cdb_locking(env) ? DB_WRITECURSOR : 0)) != 0)
        return ret;

    /* Get and lock the new meta data page. */
    ret = __db_lget(dbc, 0, dbp->meta_pgno, DB_LOCK_WRITE, 0, &metalock);
    if (ret != 0)
        goto err;
    if ((ret = __memp_fget(mpf, &dbp->meta_pgno, ip, dbc->txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY,
                           &meta)) != 0)
        goto err;

    /* Initialize the new meta-data page. */
    struct db_lsn lsn = meta->dbmeta.lsn;
    db_pgno_t lpgno = __ham_init_meta(dbp, meta, dbp->meta_pgno, &lsn);

    /*
     * We are about to allocate a set of contiguous buckets (lpgno
     * worth).  We need to get the master meta-data page to figure
     * out where these pages are and to allocate them.  So, lock and
     * get the master meta data page.
     */
    db_pgno_t mpgno = PGNO_BASE_MD;
    ret = __db_lget(dbc, 0, mpgno, DB_LOCK_WRITE, 0, &mmlock);
    if (ret != 0)
        goto err;
    if ((ret = __memp_fget(mpf, &mpgno, ip, dbc->txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &mmeta)) !=
        0)
        goto err;

    /*
     * Now update the hash meta-data page to reflect where the first
     * set of buckets are actually located.
     */
    meta->spares[0] = mmeta->last_pgno + 1;
    for (i = 0; i < NCACHED && meta->spares[i] != PGNO_INVALID; i++)
        meta->spares[i] = meta->spares[0];

    /* The new meta data page is now complete; log it. */
    ret = __db_log_page(mdbp, txn, &meta->dbmeta.lsn, dbp->meta_pgno, (PAGE *)meta);
    if (ret != 0)
        goto err;

    /* Reflect the group allocation. */
    if (DBENV_LOGGING(env)
#if !defined(DEBUG_WOP)
        && txn != NULL
#endif
    )
        if ((ret = __ham_groupalloc_log(mdbp, txn, dbmeta_lsn_ref(mmeta), 0, dbmeta_lsn_ref(mmeta), meta->spares[0],
                                        meta->max_bucket + 1, 0, mmeta->last_pgno)) != 0)
            goto err;

    /* Release the new meta-data page. */
    ret = __memp_fput(mpf, ip, meta, dbc->priority);
    if (ret != 0)
        goto err;
    meta = NULL;

    lpgno += mmeta->last_pgno;

    /* Now allocate the final hash bucket. */
    ret = __db_lget(dbc, 0, lpgno, DB_LOCK_WRITE, 0, &lock);
    if (ret != 0)
        goto err;
    if ((ret = __memp_fget(mpf, &lpgno, ip, dbc->txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &h)) != 0)
        goto err;

    mmeta->last_pgno = lpgno;
    page_init(h, dbp->pgsize, lpgno, PGNO_INVALID, PGNO_INVALID, 0, P_HASH);
    page_set_lsn(h, dbmeta_get_lsn(mmeta));
    ret = __memp_fput(mpf, ip, h, dbc->priority);
    if (ret != 0)
        goto err;

err: /* Now put the master-metadata page back. */
    if (mmeta != NULL && (t_ret = __memp_fput(mpf, ip, mmeta, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __LPUT(dbc, mmlock)) != 0 && ret == 0)
        ret = t_ret;
    if (meta != NULL && (t_ret = __memp_fput(mpf, ip, meta, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __LPUT(dbc, lock)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __LPUT(dbc, metalock)) != 0 && ret == 0)
        ret = t_ret;
    if (dbc != NULL)
        if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
            ret = t_ret;
    return ret;
}
