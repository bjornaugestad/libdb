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
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/db_swap.h"
#include "dbinc/btree.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/fop.h"


/*
 *	Open a btree.
 */
int __bam_open(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name __attribute__((unused)), db_pgno_t base_pgno,
    uint32_t flags)
{

    BTREE *t = dbp->bt_internal;

    /*
     * We don't permit the user to specify a prefix routine if they didn't
     * also specify a comparison routine, they can't know enough about our
     * comparison routine to get it right.
     */
    if (t->bt_compare == __bam_defcmp && t->bt_prefix != __bam_defpfx) {
        __db_errx(dbp->env,
                  DB_STR("1006",
                         "prefix comparison may not be specified for default comparison routine"));
        return EINVAL;
    }

    /*
     * Verify that the bt_minkey value specified won't cause the
     * calculation of ovflsize to underflow [#2406] for this pagesize.
     */
    if (B_MINKEY_TO_OVFLSIZE(dbp, t->bt_minkey, dbp->pgsize) >
        B_MINKEY_TO_OVFLSIZE(dbp, DEFMINKEYPAGE, dbp->pgsize)) {
        __db_errx(
            dbp->env,
            DB_STR_A("1007", "bt_minkey value of %lu too high for page size of %lu", "%lu %lu"),
            (unsigned long)t->bt_minkey, (unsigned long)dbp->pgsize);
        return EINVAL;
    }

    /* Start up the tree. */
    return (__bam_read_root(dbp, ip, txn, base_pgno, flags));
}

int __bam_metachk(struct db *dbp, const char *name, BTMETA *btm)
{
    int ret;

    struct __env *env = dbp->env;

    /*
     * At this point, all we know is that the magic number is for a Btree.
     * Check the version, the database may be out of date.
     */
    uint32_t vers = btm->dbmeta.version;
    if (f_isset(dbp->flags, DB_AM_SWAP))
        M_32_SWAP(vers);
    switch (vers) {
    case 6:
    case 7:
        __db_errx(env,
                  DB_STR_A("1008", "%s: btree version %lu requires a version upgrade", "%s %lu"),
                  name, (unsigned long)vers);
        return DB_OLD_VERSION;
    case 8:
    case 9:
        break;
    default:
        __db_errx(env, DB_STR_A("1009", "%s: unsupported btree version: %lu", "%s %lu"), name,
                  (unsigned long)vers);
        return EINVAL;
    }

    /* Swap the page if we need to. */
    if (f_isset(dbp->flags, DB_AM_SWAP) && (ret = __bam_mswap(env, (PAGE *)btm)) != 0)
        return ret;

    /*
     * Check application info against metadata info, and set info, flags,
     * and type based on metadata info.
     */
    if ((ret = __db_fchk(env, "struct db->open", btm->dbmeta.flags, BTM_MASK)) != 0)
        return ret;

    if (f_isset((&btm->dbmeta)->flags, BTM_RECNO)) {
        if (dbp->type == DB_BTREE)
            goto wrong_type;
        dbp->type = DB_RECNO;
        DB_ILLEGAL_METHOD(dbp, DB_OK_RECNO);
    } else {
        if (dbp->type == DB_RECNO)
            goto wrong_type;
        dbp->type = DB_BTREE;
        DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);
    }

    if (f_isset((&btm->dbmeta)->flags, BTM_DUP))
        f_set(&dbp->flags, DB_AM_DUP);
    else if (f_isset(dbp->flags, DB_AM_DUP)) {
        __db_errx(
            env,
            DB_STR_A("1010", "%s: DB_DUP specified to open method but not set in database", "%s"),
            name);
        return EINVAL;
    }

    if (f_isset((&btm->dbmeta)->flags, BTM_RECNUM)) {
        if (dbp->type != DB_BTREE)
            goto wrong_type;
        f_set(&dbp->flags, DB_AM_RECNUM);

        if ((ret = __db_fcchk(env, "struct db->open", dbp->flags, DB_AM_DUP, DB_AM_RECNUM)) != 0)
            return ret;
    } else if (f_isset(dbp->flags, DB_AM_RECNUM)) {
        __db_errx(env,
                  DB_STR_A("1011", "%s: DB_RECNUM specified to open method but not set in database",
                           "%s"),
                  name);
        return EINVAL;
    }

    if (f_isset((&btm->dbmeta)->flags, BTM_FIXEDLEN)) {
        if (dbp->type != DB_RECNO)
            goto wrong_type;
        f_set(&dbp->flags, DB_AM_FIXEDLEN);
    } else if (f_isset(dbp->flags, DB_AM_FIXEDLEN)) {
        __db_errx(env,
                  DB_STR_A("1012",
                           "%s: DB_FIXEDLEN specified to open method but not set in database",
                           "%s"),
                  name);
        return EINVAL;
    }

    if (f_isset((&btm->dbmeta)->flags, BTM_RENUMBER)) {
        if (dbp->type != DB_RECNO)
            goto wrong_type;
        f_set(&dbp->flags, DB_AM_RENUMBER);
    } else if (f_isset(dbp->flags, DB_AM_RENUMBER)) {
        __db_errx(env,
                  DB_STR_A("1013",
                           "%s: DB_RENUMBER specified to open method but not set in database",
                           "%s"),
                  name);
        return EINVAL;
    }

    if (f_isset((&btm->dbmeta)->flags, BTM_SUBDB))
        f_set(&dbp->flags, DB_AM_SUBDB);
    else if (f_isset(dbp->flags, DB_AM_SUBDB)) {
        __db_errx(
            env,
            DB_STR_A("1014", "%s: multiple databases specified but not supported by file", "%s"),
            name);
        return EINVAL;
    }

    if (f_isset((&btm->dbmeta)->flags, BTM_DUPSORT)) {
        if (dbp->dup_compare == NULL)
            dbp->dup_compare = __bam_defcmp;
        f_set(&dbp->flags, DB_AM_DUPSORT);
    } else if (dbp->dup_compare != NULL) {
        __db_errx(
            env,
            DB_STR_A("1015", "%s: duplicate sort specified but not supported in database", "%s"),
            name);
        return EINVAL;
    }

#ifdef HAVE_COMPRESSION
    if (f_isset((&btm->dbmeta)->flags, BTM_COMPRESS)) {
        f_set(&dbp->flags, DB_AM_COMPRESS);
        if ((BTREE *)dbp->bt_internal != NULL && !DB_IS_COMPRESSED(dbp) &&
            (ret = __bam_set_bt_compress(dbp, NULL, NULL)) != 0)
            return ret;
    } else {
        if ((BTREE *)dbp->bt_internal != NULL && DB_IS_COMPRESSED(dbp)) {
            __db_errx(env,
                      DB_STR_A("1016",
                               "%s: compresssion specified to open method but not set in database",
                               "%s"),
                      name);
            return EINVAL;
        }
    }
#else
    if (f_isset((&btm->dbmeta)->flags, BTM_COMPRESS)) {
        __db_errx(env, DB_STR_A("1017", "%s: compression support has not been compiled in", "%s"),
                  name);
        return EINVAL;
    }
#endif

    /* Set the page size. */
    dbp->pgsize = btm->dbmeta.pagesize;

    /* Copy the file's ID. */
    memcpy(dbp->fileid, btm->dbmeta.uid, DB_FILE_ID_LEN);

    return 0;

wrong_type:
    if (dbp->type == DB_BTREE)
        __db_errx(env, DB_STR("1018", "open method type is Btree, database type is Recno"));
    else
        __db_errx(env, DB_STR("1019", "open method type is Recno, database type is Btree"));
    return EINVAL;
}

/*
 *	Read the root page and check a tree.
 */
int __bam_read_root(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, db_pgno_t base_pgno, uint32_t flags __attribute__((unused)))
{
    DBC *dbc;
    struct db_lock metalock;
    int ret, t_ret;

    BTMETA *meta = NULL;
    BTREE *t = dbp->bt_internal;
    lock_init(&metalock);
    DB_MPOOLFILE *mpf = dbp->mpf;
    ret = 0;

    /* Get a cursor.  */
    if ((ret = __db_cursor(dbp, ip, txn, &dbc, f_isset(dbp->flags, DB_AM_RECOVER) ? DB_RECOVER : 0)) != 0)
        return ret;

    /* Get the metadata page. */
    ret = __db_lget(dbc, 0, base_pgno, DB_LOCK_READ, 0, &metalock);
    if (ret != 0)
        goto err;
    ret = __memp_fget(mpf, &base_pgno, ip, dbc->txn, 0, &meta);
    if (ret != 0)
        goto err;

    /*
     * If the magic number is set, the tree has been created.  Correct
     * any fields that may not be right.  Note, all of the local flags
     * were set by struct db->open.
     *
     * Otherwise, we'd better be in recovery or abort, in which case the
     * metadata page will be created/initialized elsewhere.
     *
     * Ignore the last_pgno on the metadata page for snapshot transactions:
     * we may be reading an old version of the page, and we've already
     * set last_pgno from the file size.  The only time this would matter
     * is if we don't have ftruncate and there are some free pages at the
     * end of the file: we could end up with holes.
     */
    if (meta->dbmeta.magic == DB_BTREEMAGIC) {
        t->bt_minkey = meta->minkey;
        /*
         * minkey comes from a possibly corrupt meta page and is used
         * as a divisor by B_MINKEY_TO_OVFLSIZE; a zero value there is
         * a divide-by-zero (SIGFPE).  Reject an impossible minkey now.
         */
        if (t->bt_minkey < 2) {
            __db_errx(dbp->env, DB_STR("1175", "minimum bt_minkey value is 2"));
            ret = EINVAL;
            goto err;
        }
        t->re_pad = (int)meta->re_pad;
        t->re_len = meta->re_len;

        t->bt_meta = base_pgno;
        t->bt_root = meta->root;
        t->revision = dbp->mpf->mfp->revision;
        if (dbmeta_get_pgno(&meta->dbmeta) == PGNO_BASE_MD && !f_isset(dbp->flags, DB_AM_RECOVER) &&
            (txn == NULL || !f_isset(txn->flags, TXN_SNAPSHOT)) &&
            (ret = __memp_set_last_pgno(mpf, meta->dbmeta.last_pgno)) != 0)
            goto err;
    } else {
        DB_ASSERT(dbp->env, env_is_recovering(dbp->env) || f_isset(dbp->flags, DB_AM_RECOVER));
    }

    /*
     * !!!
     * If creating a subdatabase, we've already done an insert when
     * we put the subdatabase's entry into the master database, so
     * our last-page-inserted value is wrongly initialized for the
     * master database, not the subdatabase we're creating.  I'm not
     * sure where the *right* place to clear this value is, it's not
     * intuitively obvious that it belongs here.
     */
    t->bt_lpgno = PGNO_INVALID;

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
 * Initialize a btree meta-data page.  The following fields may need
 * to be updated later: last_pgno, root.
 */
static void __bam_init_meta(struct db *dbp, BTMETA *meta, db_pgno_t pgno, struct db_lsn *lsnp)
{
    BTREE *t;
#ifdef HAVE_PARTITION
    DB_PARTITION *part;
#endif

    struct __env *env = dbp->env;
    t = dbp->bt_internal;

    memset(meta, 0, sizeof(BTMETA));
    meta->dbmeta.lsn = *lsnp;
    meta->dbmeta.pgno = pgno;
    meta->dbmeta.magic = DB_BTREEMAGIC;
    meta->dbmeta.version = DB_BTREEVERSION;
    meta->dbmeta.pagesize = dbp->pgsize;
    if (f_isset(dbp->flags, DB_AM_CHKSUM))
        fld8_set(&meta->dbmeta.metaflags, DBMETA_CHKSUM);
    if (f_isset(dbp->flags, DB_AM_ENCRYPT)) {
        meta->dbmeta.encrypt_alg = env->env_crypto_handle->alg;
        DB_ASSERT(env, meta->dbmeta.encrypt_alg != 0);
        meta->crypto_magic = meta->dbmeta.magic;
    }
    meta->dbmeta.type = P_BTREEMETA;
    meta->dbmeta.free = PGNO_INVALID;
    meta->dbmeta.last_pgno = pgno;
    if (f_isset(dbp->flags, DB_AM_DUP))
        f_set(&(&meta->dbmeta)->flags, BTM_DUP);
    if (f_isset(dbp->flags, DB_AM_FIXEDLEN))
        f_set(&(&meta->dbmeta)->flags, BTM_FIXEDLEN);
    if (f_isset(dbp->flags, DB_AM_RECNUM))
        f_set(&(&meta->dbmeta)->flags, BTM_RECNUM);
    if (f_isset(dbp->flags, DB_AM_RENUMBER))
        f_set(&(&meta->dbmeta)->flags, BTM_RENUMBER);
    if (f_isset(dbp->flags, DB_AM_SUBDB))
        f_set(&(&meta->dbmeta)->flags, BTM_SUBDB);
    if (dbp->dup_compare != NULL)
        f_set(&(&meta->dbmeta)->flags, BTM_DUPSORT);
#ifdef HAVE_COMPRESSION
    if (DB_IS_COMPRESSED(dbp))
        f_set(&(&meta->dbmeta)->flags, BTM_COMPRESS);
#endif
    if (dbp->type == DB_RECNO)
        f_set(&(&meta->dbmeta)->flags, BTM_RECNO);
    memcpy(meta->dbmeta.uid, dbp->fileid, DB_FILE_ID_LEN);

    meta->minkey = t->bt_minkey;
    meta->re_len = t->re_len;
    meta->re_pad = (uint32_t)t->re_pad;

#ifdef HAVE_PARTITION
    if ((part = dbp->p_internal) != NULL) {
        meta->dbmeta.nparts = part->nparts;
        if (f_isset(part->flags, PART_CALLBACK))
            fld8_set(&meta->dbmeta.metaflags, DBMETA_PART_CALLBACK);
        if (f_isset(part->flags, PART_RANGE))
            fld8_set(&meta->dbmeta.metaflags, DBMETA_PART_RANGE);
    }
#endif
}

/*
 * Create the necessary pages to begin a new database file.
 *
 * This code appears more complex than it is because of the two cases (named
 * and unnamed).  The way to read the code is that for each page being created,
 * there are three parts: 1) a "get page" chunk (which either uses malloc'd
 * memory or calls __memp_fget), 2) the initialization, and 3) the "put page"
 * chunk which either does a fop write or an __memp_fput.
 */
int __bam_new_file(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, DB_FH *fhp, const char *name)
{
    struct db_dbt pdbt;
    struct db_lsn lsn;
    DB_PGINFO pginfo;
    db_pgno_t pgno;
    int ret, t_ret;

    struct __env *env = dbp->env;
    DB_MPOOLFILE *mpf = dbp->mpf;
    PAGE *root = NULL;
    BTMETA *meta = NULL;
    void *buf = NULL;

    if (f_isset(dbp->flags, DB_AM_INMEM)) {
        /* Build the meta-data page. */
        pgno = PGNO_BASE_MD;
        if ((ret = __memp_fget(mpf, &pgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &meta)) != 0)
            return ret;
        lsn_set_not_logged(&lsn);
        __bam_init_meta(dbp, meta, PGNO_BASE_MD, &lsn);
        meta->root = 1;
        meta->dbmeta.last_pgno = 1;
        ret = __db_log_page(dbp, txn, &lsn, pgno, (PAGE *)meta);
        if (ret != 0)
            goto err;
        ret = __memp_fput(mpf, ip, meta, dbp->priority);
        meta = NULL;
        if (ret != 0)
            goto err;

        /* Build the root page. */
        pgno = 1;
        if ((ret = __memp_fget(mpf, &pgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &root)) != 0)
            goto err;
        page_init(root, dbp->pgsize, 1, PGNO_INVALID, PGNO_INVALID, LEAFLEVEL,
               dbp->type == DB_RECNO ? P_LRECNO : P_LBTREE);
        lsn_set_not_logged(&root->lsn);
        ret = __db_log_page(dbp, txn, &root->lsn, pgno, root);
        if (ret != 0)
            goto err;
        ret = __memp_fput(mpf, ip, root, dbp->priority);
        root = NULL;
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
        meta = (BTMETA *)buf;
        lsn_set_not_logged(&lsn);
        __bam_init_meta(dbp, meta, PGNO_BASE_MD, &lsn);
        meta->root = 1;
        meta->dbmeta.last_pgno = 1;
        if ((ret = __db_pgout(dbp->dbenv, PGNO_BASE_MD, meta, &pdbt)) != 0)
            goto err;
        if ((ret = __fop_write(env, txn, name, dbp->dirname, DB_APP_DATA, fhp, dbp->pgsize, 0, 0,
                               buf, dbp->pgsize, 1,
                               f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
            goto err;
        meta = NULL;

        /* Build the root page. */
#ifndef NDEBUG
        memset(buf, CLEAR_BYTE, dbp->pgsize);
#endif
        root = (PAGE *)buf;
        page_init(root, dbp->pgsize, 1, PGNO_INVALID, PGNO_INVALID, LEAFLEVEL,
               dbp->type == DB_RECNO ? P_LRECNO : P_LBTREE);
        lsn_set_not_logged(&root->lsn);
        ret = __db_pgout(dbp->dbenv, root->pgno, root, &pdbt);
        if (ret != 0)
            goto err;
        if ((ret = __fop_write(env, txn, name, dbp->dirname, DB_APP_DATA, fhp, dbp->pgsize, 1, 0,
                               buf, dbp->pgsize, 1,
                               f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0)) != 0)
            goto err;
        root = NULL;
    }

err:
    if (buf != NULL)
        free(buf);
    else {
        if (meta != NULL && (t_ret = __memp_fput(mpf, ip, meta, dbp->priority)) != 0 && ret == 0)
            ret = t_ret;
        if (root != NULL && (t_ret = __memp_fput(mpf, ip, root, dbp->priority)) != 0 && ret == 0)
            ret = t_ret;
    }
    return ret;
}

/*
 *	Create a metadata page and a root page for a new btree.
 */
int __bam_new_subdb(struct db *mdbp, struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn)
{
    struct db_lock metalock;
    int ret, t_ret;

    struct __env *env = mdbp->env;
    DB_MPOOLFILE *mpf = mdbp->mpf;
    DBC *dbc = NULL;
    BTMETA *meta = NULL;
    PAGE *root = NULL;

    if ((ret = __db_cursor(mdbp, ip, txn, &dbc, env_cdb_locking(env) ? DB_WRITECURSOR : 0)) != 0)
        return ret;

    /* Get, and optionally create the metadata page. */
    ret = __db_lget(dbc, 0, dbp->meta_pgno, DB_LOCK_WRITE, 0, &metalock);
    if (ret != 0)
        goto err;
    if ((ret = __memp_fget(mpf, &dbp->meta_pgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY,
                           &meta)) != 0)
        goto err;

    /* Build meta-data page. */
    struct db_lsn lsn = meta->dbmeta.lsn;
    __bam_init_meta(dbp, meta, dbp->meta_pgno, &lsn);
    ret = __db_log_page(mdbp, txn, &meta->dbmeta.lsn, dbp->meta_pgno, (PAGE *)meta);
    if (ret != 0)
        goto err;

    /* Create and initialize a root page. */
    if ((ret = __db_new(dbc, dbp->type == DB_RECNO ? P_LRECNO : P_LBTREE, NULL, &root)) != 0)
        goto err;
    root->level = LEAFLEVEL;

    if (DBENV_LOGGING(env) &&
#if !defined(DEBUG_WOP)
        txn != NULL &&
#endif

        (ret = __bam_root_log(mdbp, txn, &meta->dbmeta.lsn, 0, meta->dbmeta.pgno, root->pgno,
                              &meta->dbmeta.lsn)) != 0)
        goto err;

    meta->root = root->pgno;
    ret = __db_log_page(mdbp, txn, &root->lsn, root->pgno, root);
    if (ret != 0)
        goto err;

    /* Release the metadata and root pages. */
    ret = __memp_fput(mpf, ip, meta, dbc->priority);
    if (ret != 0)
        goto err;
    meta = NULL;
    ret = __memp_fput(mpf, ip, root, dbc->priority);
    if (ret != 0)
        goto err;
    root = NULL;
err:
    if (meta != NULL)
        if ((t_ret = __memp_fput(mpf, ip, meta, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
    if (root != NULL)
        if ((t_ret = __memp_fput(mpf, ip, root, dbc->priority)) != 0 && ret == 0)
            ret = t_ret;
    if ((t_ret = __LPUT(dbc, metalock)) != 0 && ret == 0)
        ret = t_ret;
    if (dbc != NULL)
        if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
            ret = t_ret;
    return ret;
}
