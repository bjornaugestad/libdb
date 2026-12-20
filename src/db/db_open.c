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
#include "dbinc/db_lock.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/db_swap.h"
#include "dbinc/btree.h"
#include "dbinc/crypto.h"
#include "dbinc/hmac.h"
#include "dbinc/fop.h"
#include "dbinc/hash.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"

static int __db_handle_lock(struct db *);

/*
 *	struct db->open method.
 *
 * This routine gets called in three different ways:
 *
 * 1. It can be called to open a file/database.  In this case, subdb will
 *    be NULL and meta_pgno will be PGNO_BASE_MD.
 * 2. It can be called to open a subdatabase during normal operation.  In
 *    this case, name and subname will both be non-NULL and meta_pgno will
 *    be PGNO_BASE_MD (also PGNO_INVALID).
 * 3. It can be called to open an in-memory database (name == NULL;
 *    subname = name).
 * 4. It can be called during recovery to open a file/database, in which case
 *    name will be non-NULL, subname will be NULL, and meta-pgno will be
 *    PGNO_BASE_MD.
 * 5. It can be called during recovery to open a subdatabase, in which case
 *    name will be non-NULL, subname may be NULL and meta-pgno will be
 *    a valid pgno (i.e., not PGNO_BASE_MD).
 * 6. It can be called during recovery to open an in-memory database.
 */
int __db_open(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *fname, const char *dname,
    DBTYPE type, uint32_t flags, int mode, db_pgno_t meta_pgno)
{
    struct db *tdbp;
    int ret;

    ENV *env = dbp->env;
    uint32_t id = TXN_INVALID;

    /*
     * We must flush any existing pages before truncating the file
     * since they could age out of mpool and overwrite new pages.
     */
    if (flags_isset(flags, DB_TRUNCATE)) {
        ret = __db_create_internal(&tdbp, dbp->env, 0);
        if (ret != 0)
            goto err;
        ret = __db_open(tdbp, ip, txn, fname, dname, DB_UNKNOWN,
                        DB_NOERROR | (flags & ~(DB_TRUNCATE | DB_CREATE)), mode, meta_pgno);
        if (ret == 0)
            ret = __memp_ftruncate(tdbp->mpf, txn, ip, 0, 0);
        (void)__db_close(tdbp, txn, DB_NOSYNC);
        if (ret != 0 && ret != ENOENT && ret != EINVAL)
            goto err;
        ret = 0;
    }

    DB_TEST_RECOVERY(dbp, DB_TEST_PREOPEN, ret, fname);

    /*
     * If the environment was configured with threads, the struct db handle
     * must also be free-threaded, so we force the DB_THREAD flag on.
     * (See SR #2033 for why this is a requirement--recovery needs
     * to be able to grab a dbp using __db_fileid_to_dbp, and it has
     * no way of knowing which dbp goes with which thread, so whichever
     * one it finds has to be usable in any of them.)
     */
    if (env_isset_flags(env, ENV_THREAD))
        flags_set(&flags, DB_THREAD);

    /* Convert any struct db->open flags. */
    if (flags_isset(flags, DB_RDONLY))
        f_set(&dbp->flags, DB_AM_RDONLY);
    if (flags_isset(flags, DB_READ_UNCOMMITTED))
        f_set(&dbp->flags, DB_AM_READ_UNCOMMITTED);

    if (txn_is_real(txn))
        f_set(&dbp->flags, DB_AM_TXN);

    /* Fill in the type. */
    dbp->type = type;

    /* Save the file and database names. */
    if ((fname != NULL && (ret = __os_strdup(env, fname, &dbp->fname)) != 0))
        goto err;
    if ((dname != NULL && (ret = __os_strdup(env, dname, &dbp->dname)) != 0))
        goto err;

    /*
     * If both fname and subname are NULL, it's always a create, so make
     * sure that we have both DB_CREATE and a type specified.  It would
     * be nice if this checking were done in __db_open where most of the
     * interface checking is done, but this interface (__db_dbopen) is
     * used by the recovery and limbo system, so we need to safeguard
     * this interface as well.
     */
    if (fname == NULL) {
        if (dbp->p_internal != NULL) {
            __db_errx(env, DB_STR("0634", "Partitioned databases may not be in memory."));
            return ENOENT;
        }
        if (dname == NULL) {
            if (!flags_isset(flags, DB_CREATE)) {
                __db_errx(env, DB_STR("0635", "DB_CREATE must be specified to create databases."));
                return ENOENT;
            }

            f_set(&dbp->flags, DB_AM_INMEM);
            f_set(&dbp->flags, DB_AM_CREATED);

            if (dbp->type == DB_UNKNOWN) {
                __db_errx(env, DB_STR("0636", "DBTYPE of unknown without existing file"));
                return EINVAL;
            }

            if (dbp->pgsize == 0)
                dbp->pgsize = DB_DEF_IOSIZE;

            /*
             * If the file is a temporary file and we're
             * doing locking, then we have to create a
             * unique file ID.  We can't use our normal
             * dev/inode pair (or whatever this OS uses
             * in place of dev/inode pairs) because no
             * backing file will be created until the
             * mpool cache is filled forcing the buffers
             * to disk.  Grab a random locker ID to use
             * as a file ID.  The created ID must never
             * match a potential real file ID -- we know
             * it won't because real file IDs contain a
             * time stamp after the dev/inode pair, and
             * we're simply storing a 4-byte value.

             * !!!
             * Store the locker in the file id structure
             * -- we can get it from there as necessary,
             * and it saves having two copies.
            */
            if (env_locking_on(env) && (ret = __lock_id(env, (uint32_t *)dbp->fileid, NULL)) != 0)
                return ret;
        } else
            MAKE_INMEM(dbp);

        /*
         * Normally we would do handle locking here, however, with
         * in-memory files, we cannot do any database manipulation
         * until the mpool is open, so it happens later.
         */
    } else if (dname == NULL && meta_pgno == PGNO_BASE_MD) {
        /* Open/create the underlying file.  Acquire locks. */
        ret = __fop_file_setup(dbp, ip, txn, fname, mode, flags, &id);
        if (ret != 0)
            return ret;
        /*
         * If we are creating the first sub-db then this is the
         * call to create the master db and we tried to open it
         * read-only.  The create will force it to be read/write
         * So clear the RDONLY flag if we just created it.
         */
        if (!f_isset(dbp->flags, DB_AM_RDONLY))
            flags_clear(&flags, DB_RDONLY);
    } else {
        if (dbp->p_internal != NULL) {
            __db_errx(env,
                      DB_STR("0637",
                             "Partitioned databases may not be included with multiple databases."));
            return ENOENT;
        }
        ret = __fop_subdb_setup(dbp, ip, txn, fname, dname, mode, flags);
        if (ret != 0)
            return ret;
        meta_pgno = dbp->meta_pgno;
    }

    /* Set up the underlying environment. */
    ret = __env_setup(dbp, txn, fname, dname, id, flags);
    if (ret != 0)
        return ret;

    /* For in-memory databases, we now need to open/create the database. */
    if (f_isset(dbp->flags, DB_AM_INMEM)) {
        if (dname == NULL)
            ret = __db_new_file(dbp, ip, txn, NULL, NULL);
        else {
            id = TXN_INVALID;
            ret = __fop_file_setup(dbp, ip, txn, dname, mode, flags, &id);
        }
        if (ret != 0)
            goto err;
    }

    /*
     * Internal exclusive databases need to use the shared
     * memory pool to lock out existing database handles before
     * it gets its handle lock.  So getting the lock is delayed
     * until after the memory pool is allocated.
     */
    if (f2_isset(dbp, DB2_AM_INTEXCL) && (ret = __db_handle_lock(dbp)) != 0)
        goto err;

    switch (dbp->type) {
    case DB_BTREE:
        ret = __bam_open(dbp, ip, txn, fname, meta_pgno, flags);
        break;
    case DB_HASH:
        ret = __ham_open(dbp, ip, txn, fname, meta_pgno, flags);
        break;
    case DB_HEAP:
        ret = __heap_open(dbp, ip, txn, fname, meta_pgno, flags);
        break;
    case DB_RECNO:
        ret = __ram_open(dbp, ip, txn, fname, meta_pgno, flags);
        break;
    case DB_QUEUE:
        ret = __qam_open(dbp, ip, txn, fname, meta_pgno, mode, flags);
        break;
    case DB_UNKNOWN:
        return (__db_unknown_type(env, "__db_dbopen", dbp->type));
    }
    if (ret != 0)
        goto err;

#ifdef HAVE_PARTITION
    if (dbp->p_internal != NULL &&
        (ret = __partition_open(dbp, ip, txn, fname, type, flags, mode, 1)) != 0)
        goto err;
#endif
    DB_TEST_RECOVERY(dbp, DB_TEST_POSTOPEN, ret, fname);

    /*
     * Temporary files don't need handle locks, so we only have to check
     * for a handle lock downgrade or lockevent in the case of named
     * files.
     */
    if (!f_isset(dbp->flags, DB_AM_RECOVER) && (fname != NULL || dname != NULL) &&
        lock_isset(&dbp->handle_lock)) {
        if (txn_is_real(txn))
            ret = __txn_lockevent(env, txn, dbp, &dbp->handle_lock, dbp->locker);
        else if (env_locking_on(env) && !f2_isset(dbp, DB2_AM_EXCL))
            /*
             * Trade write handle lock for read handle lock,
             * unless this is an exclusive database handle.
             */
            ret = __lock_downgrade(env, &dbp->handle_lock, DB_LOCK_READ, 0);
    }
    DB_TEST_RECOVERY_LABEL
err:
    return ret;
}

/*
 *	Accessor for flags passed into struct db->open call
 */
int __db_get_open_flags(struct db *dbp, uint32_t *flagsp)
{
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->get_open_flags");

    *flagsp = dbp->open_flags;
    return 0;
}

/*
 *	Create a new database file.
 */
int __db_new_file(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, DB_FH *fhp, const char *name)
{
    int ret;

    /*
     * For in-memory database, it is created by mpool and doesn't
     * take any lock, so temporarily turn off the lock checking here.
     */
    if (f_isset(dbp->flags, DB_AM_INMEM))
        LOCK_CHECK_OFF(ip);

    switch (dbp->type) {
    case DB_BTREE:
    case DB_RECNO:
        ret = __bam_new_file(dbp, ip, txn, fhp, name);
        break;
    case DB_HASH:
        ret = __ham_new_file(dbp, ip, txn, fhp, name);
        break;
    case DB_HEAP:
        ret = __heap_new_file(dbp, ip, txn, fhp, name);
        break;
    case DB_QUEUE:
        ret = __qam_new_file(dbp, ip, txn, fhp, name);
        break;
    case DB_UNKNOWN:
    default:
        __db_errx(dbp->env, DB_STR_A("0638", "%s: Invalid type %d specified", "%s %d"), name,
                  dbp->type);
        ret = EINVAL;
        break;
    }

    DB_TEST_RECOVERY(dbp, DB_TEST_POSTLOGMETA, ret, name);
    /* Sync the file in preparation for moving it into place. */
    if (ret == 0 && fhp != NULL)
        ret = __os_fsync(dbp->env, fhp);

    DB_TEST_RECOVERY(dbp, DB_TEST_POSTSYNC, ret, name);

    if (f_isset(dbp->flags, DB_AM_INMEM))
        LOCK_CHECK_ON(ip);

    DB_TEST_RECOVERY_LABEL
    return ret;
}

/*
 *	Initialize the dbp for a subdb.
 */
int __db_init_subdb(struct db *mdbp, struct db *dbp, const char *name, DB_THREAD_INFO *ip, DB_TXN *txn)
{
    DBMETA *meta;
    DB_MPOOLFILE *mpf;
    int ret, t_ret;

    ret = 0;
    if (!f_isset(dbp->flags, DB_AM_CREATED)) {
        /* Subdb exists; read meta-data page and initialize. */
        mpf = mdbp->mpf;
        ret = __memp_fget(mpf, &dbp->meta_pgno, ip, txn, 0, &meta);
        if (ret != 0)
            goto err;
        ret = __db_meta_setup(mdbp->env, dbp, name, meta, 0, 0);
        if ((t_ret = __memp_fput(mpf, ip, meta, dbp->priority)) != 0 && ret == 0)
            ret = t_ret;
        /*
         * If __db_meta_setup found that the meta-page hadn't
         * been written out during recovery, we can just return.
         */
        if (ret == ENOENT)
            ret = 0;
        goto err;
    }

    /* Handle the create case here. */
    switch (dbp->type) {
    case DB_BTREE:
    case DB_RECNO:
        ret = __bam_new_subdb(mdbp, dbp, ip, txn);
        break;
    case DB_HASH:
        ret = __ham_new_subdb(mdbp, dbp, ip, txn);
        break;
    case DB_QUEUE:
        ret = EINVAL;
        break;
    case DB_UNKNOWN:
    default:
        __db_errx(dbp->env, DB_STR_A("0639", "Invalid subdatabase type %d specified", "%d"),
                  dbp->type);
        return EINVAL;
    }

err:
    return ret;
}

/*
 *	Take a buffer containing a meta-data page and check it for a valid LSN,
 *	checksum (and verify the checksum if necessary) and possibly decrypt it.
 *
 *	Return 0 on success, >0 (errno).
 */
int __db_chk_meta(ENV *env, struct db *dbp, DBMETA *meta, uint32_t flags)
{
    struct db_lsn swap_lsn;
    int is_hmac, ret, swapped;
    uint32_t magic, orig_chk;
    uint8_t *chksum;

    ret = 0;
    swapped = 0;

    if (fld_isset(meta->metaflags, DBMETA_CHKSUM)) {
        if (dbp != NULL)
            f_set(&dbp->flags, DB_AM_CHKSUM);

        is_hmac = meta->encrypt_alg == 0 ? 0 : 1;
        chksum = ((BTMETA *)meta)->chksum;

        /*
         * If we need to swap, the checksum function overwrites the
         * original checksum with 0, so we need to save a copy of the
         * original for swapping later.
         */
        orig_chk = *(uint32_t *)chksum;

        /*
         * We cannot add this to __db_metaswap because that gets done
         * later after we've verified the checksum or decrypted.
         */
        if (flags_isset(flags, DB_CHK_META)) {
            swapped = 0;
chk_retry:
            if ((ret = __db_check_chksum(env, NULL, env->env_crypto_handle, chksum, meta, DBMETASIZE,
                                         is_hmac)) != 0) {
                if (is_hmac || swapped)
                    return DB_CHKSUM_FAIL;

                M_32_SWAP(orig_chk);
                swapped = 1;
                *(uint32_t *)chksum = orig_chk;
                goto chk_retry;
            }
        }
    } else if (dbp != NULL)
        f_clear(&dbp->flags, DB_AM_CHKSUM);

#ifdef HAVE_CRYPTO
    if (__crypto_decrypt_meta(env, dbp, (uint8_t *)meta, flags_isset(flags, DB_CHK_META)) != 0)
        ret = DB_CHKSUM_FAIL;
    else
#endif

        /* Now that we're decrypted, we can check LSN. */
        if (env_logging_on(env) && !flags_isset(flags, DB_CHK_NOLSN)) {
            /*
         * This gets called both before and after swapping, so we
         * need to check ourselves.  If we already swapped it above,
         * we'll know that here.
         */

            swap_lsn = meta->lsn;
            magic = meta->magic;
lsn_retry:
            if (swapped) {
                M_32_SWAP(swap_lsn.file);
                M_32_SWAP(swap_lsn.offset);
                M_32_SWAP(magic);
            }
            switch (magic) {
            case DB_BTREEMAGIC:
            case DB_HASHMAGIC:
            case DB_HEAPMAGIC:
            case DB_QAMMAGIC:
            case DB_RENAMEMAGIC:
                break;
            default:
                if (swapped)
                    return EINVAL;
                swapped = 1;
                goto lsn_retry;
            }
            if (!IS_REP_CLIENT(env) && !lsn_is_not_logged(swap_lsn) && !lsn_is_zero(swap_lsn))
                /* Need to do check. */
                ret = __log_check_page_lsn(env, dbp, &swap_lsn);
        }
    return ret;
}

/*
 * Take a buffer containing a meta-data page and figure out if it's
 * valid, and if so, initialize the dbp from the meta-data page.
 */
int __db_meta_setup(ENV *env, struct db *dbp, const char *name, DBMETA *meta, uint32_t oflags,
    uint32_t flags)
{

    int ret = 0;

    /*
     * Figure out what access method we're dealing with, and then
     * call access method specific code to check error conditions
     * based on conflicts between the found file and application
     * arguments.  A found file overrides some user information --
     * we don't consider it an error, for example, if the user set
     * an expected byte order and the found file doesn't match it.
     */
    f_clear(&dbp->flags, DB_AM_SWAP | DB_AM_IN_RENAME);
    uint32_t magic = meta->magic;

swap_retry:
    switch (magic) {
    case DB_BTREEMAGIC:
    case DB_HASHMAGIC:
    case DB_HEAPMAGIC:
    case DB_QAMMAGIC:
    case DB_RENAMEMAGIC:
        break;
    case 0:
        /*
         * The only time this should be 0 is if we're in the
         * midst of opening a subdb during recovery and that
         * subdatabase had its meta-data page allocated, but
         * not yet initialized.
         */
        if (f_isset(dbp->flags, DB_AM_SUBDB) &&
            ((env_is_recovering(env) && f_isset((env->env_lg_handle)->flags, DBLOG_FORCE_OPEN)) ||
             meta->pgno != PGNO_INVALID))
            return ENOENT;

        goto bad_format;
    default:
        if (f_isset(dbp->flags, DB_AM_SWAP))
            goto bad_format;

        M_32_SWAP(magic);
        f_set(&dbp->flags, DB_AM_SWAP);
        goto swap_retry;
    }

    /*
     * We can only check the meta page if we are sure we have a meta page.
     * If it is random data, then this check can fail.  So only now can we
     * checksum and decrypt.  Don't distinguish between configuration and
     * checksum match errors here, because we haven't opened the database
     * and even a checksum error isn't a reason to panic the environment.
     * If DB_SKIP_CHK is set, it means the checksum was already checked
     * and the page was already decrypted.
     */
    if (!flags_isset(flags, DB_SKIP_CHK) && (ret = __db_chk_meta(env, dbp, meta, flags)) != 0) {
        if (ret == DB_CHKSUM_FAIL)
            __db_errx(env, DB_STR_A("0640", "%s: metadata page checksum error", "%s"), name);
        goto bad_format;
    }

    switch (magic) {
    case DB_BTREEMAGIC:
        if (dbp->type != DB_UNKNOWN && dbp->type != DB_RECNO && dbp->type != DB_BTREE)
            goto bad_format;

        flags = meta->flags;
        if (f_isset(dbp->flags, DB_AM_SWAP))
            M_32_SWAP(flags);
        if (flags_isset(flags, BTM_RECNO))
            dbp->type = DB_RECNO;
        else
            dbp->type = DB_BTREE;
        if ((oflags & DB_TRUNCATE) == 0 && (ret = __bam_metachk(dbp, name, (BTMETA *)meta)) != 0)
            return ret;
        break;
    case DB_HASHMAGIC:
        if (dbp->type != DB_UNKNOWN && dbp->type != DB_HASH)
            goto bad_format;

        dbp->type = DB_HASH;
        if ((oflags & DB_TRUNCATE) == 0 && (ret = __ham_metachk(dbp, name, (HMETA *)meta)) != 0)
            return ret;
        break;
    case DB_HEAPMAGIC:
        if (dbp->type != DB_UNKNOWN && dbp->type != DB_HEAP)
            goto bad_format;

        dbp->type = DB_HEAP;
        if ((oflags & DB_TRUNCATE) == 0 && (ret = __heap_metachk(dbp, name, (HEAPMETA *)meta)) != 0)
            return ret;
        break;
    case DB_QAMMAGIC:
        if (dbp->type != DB_UNKNOWN && dbp->type != DB_QUEUE)
            goto bad_format;
        dbp->type = DB_QUEUE;
        if ((oflags & DB_TRUNCATE) == 0 && (ret = __qam_metachk(dbp, name, (QMETA *)meta)) != 0)
            return ret;
        break;
    case DB_RENAMEMAGIC:
        f_set(&dbp->flags, DB_AM_IN_RENAME);

        /* Copy the file's ID. */
        memcpy(dbp->fileid, ((DBMETA *)meta)->uid, DB_FILE_ID_LEN);

        break;
    default:
        goto bad_format;
    }

    if (fld_isset(meta->metaflags, DBMETA_PART_RANGE | DBMETA_PART_CALLBACK))
        if ((ret = __partition_init(dbp, meta->metaflags)) != 0)
            return ret;
    return 0;

bad_format:
    if (f_isset(dbp->flags, DB_AM_RECOVER))
        ret = ENOENT;
    else
        __db_errx(env,
                  DB_STR_A("0641", "__db_meta_setup: %s: unexpected file type or format", "%s"),
                  name);
    return ret == 0 ? EINVAL : ret;
}

/*
 *	Reopen a subdatabase if its meta/root pages move.
 */
int __db_reopen(DBC *arg_dbc)
{
    BTREE *bt;
    DB_TXN *txn;
    HASH *ht;
    struct db_lock new_lock, old_lock;
    PAGE *new_page, *old_page;
    db_pgno_t newpgno, oldpgno;
    int ret, t_ret;

    DBC *dbc = arg_dbc;
    struct db *dbp = dbc->dbp;
    old_page = new_page = NULL;
    struct db *mdbp = NULL;

    lock_init(&new_lock);
    lock_init(&old_lock);

    /*
     * This must be done in the context of a transaction.  If the
     * requester does not have a transaction, create one.
     */

    if (env_txn_on(dbp->env) && (txn = dbc->txn) == NULL) {
        if ((ret = __txn_begin(dbp->env, dbc->thread_info, NULL, &txn, 0)) != 0)
            return ret;
        ret = __db_cursor(dbp, dbc->thread_info, txn, &dbc, 0);
        if (ret != 0) {
            (void)__txn_abort(txn);
            return ret;
        }
    }

    /*
     * Lock and latch the old metadata page before re-opening the
     * database so that the information is stable.  Then lock
     * and latch the new page before getting the revision so that
     * it cannot change.
     */

    const int is_hash = dbp->type == DB_HASH;
    if (is_hash) {
        ht = (HASH *)dbp->h_internal;
        oldpgno = ht->meta_pgno;
    } else {
        bt = (BTREE *)dbp->bt_internal;
        oldpgno = bt->bt_root;
    }
    if (STD_LOCKING(dbc) && (ret = __db_lget(dbc, 0, oldpgno, DB_LOCK_READ, 0, &old_lock)) != 0)
        goto err;

    if ((ret = __memp_fget(dbp->mpf, &oldpgno, dbc->thread_info, dbc->txn, 0, &old_page)) != 0 &&
        ret != DB_PAGE_NOTFOUND)
        goto err;

    /* If the page is free we must not hold its lock. */
    if (ret == DB_PAGE_NOTFOUND || page_get_type(old_page) == P_INVALID) {
        if ((ret = __LPUT(dbc, old_lock)) != 0)
            goto err;
        /* Drop the latch too. */
        if (old_page != NULL &&
            (ret = __memp_fput(dbp->mpf, dbc->thread_info, old_page, dbc->priority)) != 0)
            goto err;
        old_page = NULL;
    }

    ret = __db_master_open(dbp, dbc->thread_info, dbc->txn, dbp->fname, 0, 0, &mdbp);
    if (ret != 0)
        goto err;

    if ((ret = __db_master_update(mdbp, dbp, dbc->thread_info, dbc->txn, dbp->dname, dbp->type,
                                  MU_OPEN, NULL, 0)) != 0)
        goto err;

    if (is_hash)
        newpgno = ht->meta_pgno = dbp->meta_pgno;
    else {
        bt->bt_meta = dbp->meta_pgno;
        ret = __bam_read_root(dbp, dbc->thread_info, dbc->txn, bt->bt_meta, 0);
        if (ret != 0)
            goto err;
        newpgno = bt->bt_root;
    }

    if (oldpgno == newpgno)
        goto done;

    if (STD_LOCKING(dbc) && (ret = __db_lget(dbc, 0, newpgno, DB_LOCK_READ, 0, &new_lock)) != 0)
        goto err;

    ret = __memp_fget(dbp->mpf, &newpgno, dbc->thread_info, dbc->txn, 0, &new_page);
    if (ret != 0)
        goto err;

done:
    if (is_hash)
        ht->revision = dbp->mpf->mfp->revision;
    else
        bt->revision = dbp->mpf->mfp->revision;

err:
    if (old_page != NULL &&
        (t_ret = __memp_fput(dbp->mpf, dbc->thread_info, old_page, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if (new_page != NULL &&
        (t_ret = __memp_fput(dbp->mpf, dbc->thread_info, new_page, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;

    if (mdbp != NULL && (t_ret = __db_close(mdbp, dbc->txn, DB_NOSYNC)) != 0 && ret == 0)
        ret = t_ret;

    if (dbc != arg_dbc) {
        if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
            ret = t_ret;
        if ((t_ret = __txn_commit(txn, 0)) != 0 && ret == 0)
            ret = t_ret;
    }
    return ret;
}

static int __db_handle_lock(struct db *dbp)
{

    ENV *env = dbp->env;
    int ret = 0;
    uint32_t old_flags = dbp->flags;

    /*
     * Internal exclusive database handles need to get and hold
     * their own handle locks so that the client cannot open any
     * external handles on that database.
     */
    f_clear(&dbp->flags, DB_AM_RECOVER);
    f_set(&dbp->flags, DB_AM_NOT_DURABLE);

    /* Begin exclusive handle lockout. */
    dbp->mpf->mfp->excl_lockout = 1;

    if ((ret = __lock_id(env, NULL, &dbp->locker)) != 0)
        goto err;
    lock_init(&dbp->handle_lock);
    if ((ret = __fop_lock_handle(env, dbp, dbp->locker, DB_LOCK_WRITE, NULL, 0)) != 0)
        goto err;

err: /* End exclusive handle lockout. */
    dbp->mpf->mfp->excl_lockout = 0;
    dbp->flags = old_flags;

    return ret;
}
