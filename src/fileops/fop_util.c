#include "dbinc/db_lsn.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2001, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_lock_ilock.h"
#include "dbinc/db_lockreq.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/hash.h"
#include "dbinc/fop.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

static int __fop_set_pgsize(struct db *, DB_FH *, const char *);
static int __fop_inmem_create(struct db *, const char *, DB_TXN *, uint32_t);
static int __fop_inmem_dummy(struct db *, DB_TXN *, const char *, uint8_t *);
static int __fop_inmem_read_meta __P((struct db *, DB_TXN *, const char *, uint32_t, uint32_t));
static int __fop_inmem_swap __P((struct db *, struct db *, DB_TXN *, const char *, const char *, const char *,
                                 DB_LOCKER *));
static int __fop_ondisk_dummy(struct db *, DB_TXN *, const char *, uint8_t *);
static int __fop_ondisk_swap __P((struct db *, struct db *, DB_TXN *, const char *, const char *, const char *,
                                  DB_LOCKER *));

/*
 * Acquire the environment meta-data lock.  The parameters are the
 * environment (struct __env), the locker id to use in acquiring the lock (ID)
 * and a pointer to a struct db_lock.
 *
 * !!!
 * Turn off locking for Critical Path.  The application must do its own
 * synchronization of open/create.  Two threads creating and opening a
 * file at the same time may have unpredictable results.
 */
#ifdef CRITICALPATH_10266
#define GET_ENVLOCK(env, ID, L) (0)
#else
#define GET_ENVLOCK(env, ID, L)                                                                    \
    do {                                                                                           \
        struct db_dbt __dbt;                                                                                 \
        uint32_t __lockval;                                                                        \
                                                                                                   \
        if (env_locking_on((env))) {                                                                   \
            __lockval = 1;                                                                         \
            __dbt.data = &__lockval;                                                               \
            __dbt.size = sizeof(__lockval);                                                        \
            if ((ret = __lock_get((env), (ID), 0, &__dbt, DB_LOCK_WRITE, (L))) != 0)               \
                goto err;                                                                          \
        }                                                                                          \
    } while (0)
#endif

#define RESET_MPF(D, F)                                                                            \
    do {                                                                                           \
        (void)__memp_fclose((D)->mpf, (F));                                                        \
        (D)->mpf = NULL;                                                                           \
        f_clear(&((D))->flags, DB_AM_OPEN_CALLED);                                                             \
        if ((ret = __memp_fcreate((D)->env, &(D)->mpf)) != 0)                                      \
            goto err;                                                                              \
    } while (0)

/*
 * If we open a file handle and our caller is doing fcntl(2) locking,
 * we can't close the handle because that would discard the caller's
 * lock. Save it until we close or refresh the struct db handle.
 */
#define CLOSE_HANDLE(D, F)                                                                         \
    {                                                                                              \
        if ((F) != NULL) {                                                                         \
            if (flags_isset(flags, DB_FCNTL_LOCKING))                                                        \
                (D)->saved_open_fhp = (F);                                                         \
            else if ((t_ret = __os_closehandle((D)->env, (F))) != 0) {                             \
                if (ret == 0)                                                                      \
                    ret = t_ret;                                                                   \
                goto err;                                                                          \
            }                                                                                      \
            (F) = NULL;                                                                            \
        }                                                                                          \
    }

/*
 * Get the handle lock for a database.  If the envlock is specified, do this
 * as a lock_vec call that releases the environment lock before acquiring the
 * handle lock.
 */
int __fop_lock_handle(struct __env *env, struct db *dbp, DB_LOCKER *locker, db_lockmode_t mode, struct db_lock *elockp,
    uint32_t flags)
{
    struct db_dbt fileobj;
    struct db_lockreq reqs[2], *ereq;
    struct db_lock_ilock lock_desc;
    int ret;

    if (!env_locking_on(env) || f_isset(dbp->flags, DB_AM_COMPENSATE | DB_AM_RECOVER))
        return 0;

    /*
     * If we are in recovery, the only locking we should be
     * doing is on the global environment.  The one exception
     * is if we are opening an exclusive database on a client
     * syncing with the master.
     */
    if (env_is_recovering(env) && !f2_isset(dbp, DB2_AM_INTEXCL))
        return (elockp == NULL ? 0 : __ENV_LPUT(env, *elockp));

    memcpy(lock_desc.fileid, dbp->fileid, DB_FILE_ID_LEN);
    lock_desc.pgno = dbp->meta_pgno;
    lock_desc.type = DB_HANDLE_LOCK;

    memset(&fileobj, 0, sizeof(fileobj));
    fileobj.data = &lock_desc;
    fileobj.size = sizeof(lock_desc);
    DB_TEST_SUBLOCKS(env, flags);
    if (f2_isset(dbp, DB2_AM_INTEXCL))
        flags |= DB_LOCK_IGNORE_REC;
    if (elockp == NULL)
        ret = __lock_get(env, locker, flags, &fileobj, mode, &dbp->handle_lock);
    else {
        reqs[0].op = DB_LOCK_PUT;
        reqs[0].lock = *elockp;
        reqs[1].op = DB_LOCK_GET;
        reqs[1].mode = mode;
        reqs[1].obj = &fileobj;
        reqs[1].timeout = 0;
        ret = __lock_vec(env, locker, flags, reqs, 2, &ereq);
        if (ret == 0) {
            dbp->handle_lock = reqs[1].lock;
            if (elockp != &dbp->handle_lock)
                lock_init(&(*elockp));
        } else if (ereq != reqs)
            lock_init(&(*elockp));
    }

    dbp->cur_locker = locker;
    return ret;
}

/*
 * Perform all the needed checking and locking to open up or create a
 * file.
 *
 * There's a reason we don't push this code down into the buffer cache.
 * The problem is that there's no information external to the file that
 * we can use as a unique ID.  UNIX has dev/inode pairs, but they are
 * not necessarily unique after reboot, if the file was mounted via NFS.
 * Windows has similar problems, as the FAT filesystem doesn't maintain
 * dev/inode numbers across reboot.  So, we must get something from the
 * file we can use to ensure that, even after a reboot, the file we're
 * joining in the cache is the right file for us to join.  The solution
 * we use is to maintain a file ID that's stored in the database, and
 * that's why we have to open and read the file before calling into the
 * buffer cache or obtaining a lock (we use this unique fileid to lock
 * as well as to identify like files in the cache).
 *
 * There are a couple of idiosyncrasies that this code must support, in
 * particular, DB_TRUNCATE and DB_FCNTL_LOCKING.  First, we disallow
 * DB_TRUNCATE in the presence of transactions, since opening a file with
 * O_TRUNC will result in data being lost in an unrecoverable fashion.
 * We also disallow DB_TRUNCATE if locking is enabled, because even in
 * the presence of locking, we cannot avoid race conditions, so allowing
 * DB_TRUNCATE with locking would be misleading.  See SR [#7345] for more
 * details.
 *
 * However, if you are running with neither locking nor transactions, then
 * you can specify DB_TRUNCATE, and if you do so, we will truncate the file
 * regardless of its contents.
 *
 * FCNTL locking introduces another set of complications.  First, the only
 * reason we support the DB_FCNTL_LOCKING flag is for historic compatibility
 * with programs like Sendmail and Postfix.  In these cases, the caller may
 * already have a lock on the file; we need to make sure that any file handles
 * we open remain open, because if we were to close them, the lock held by the
 * caller would go away.  Furthermore, Sendmail and/or Postfix need the ability
 * to create databases in empty files.  So, when you're doing FCNTL locking,
 * it's reasonable that you are trying to create a database into a 0-length
 * file and we allow it, while under normal conditions, we do not create
 * databases if the files already exist and are not Berkeley struct db files.
 */
int __fop_file_setup(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, int mode,
    uint32_t flags, uint32_t *retidp)
{
    DBTYPE save_type;
    DB_FH *fhp;
    struct db_lock elock;
    DB_LOCKER *locker;
    DB_TXN *stxn;
    struct __env *env;
    size_t len;
    APPNAME aflags;
    uint32_t dflags, oflags;
    uint8_t mbuf[DBMETASIZE];
    int created_locker, create_ok, ret, retries, t_ret, tmp_created;
    int truncating, was_inval;
    char *real_name, *real_tmpname, *tmpname;
    db_lockmode_t lockmode;

    *retidp = TXN_INVALID;

    env = dbp->env;
    fhp = NULL;
    lock_init(&elock);
    stxn = NULL;
    created_locker = tmp_created = truncating = was_inval = 0;
    real_name = real_tmpname = tmpname = NULL;
    dflags = f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0;
    aflags = flags_isset(flags, DB_INTERNAL_PERSISTENT_DB)
                 ? DB_APP_META
                 : (flags_isset(flags, DB_INTERNAL_TEMPORARY_DB) ? DB_APP_NONE : DB_APP_DATA);
    flags_clear(&flags, DB_INTERNAL_PERSISTENT_DB | DB_INTERNAL_TEMPORARY_DB);

    ret = 0;
    retries = 0;
    save_type = dbp->type;
    if (f2_isset(dbp, DB2_AM_EXCL))
        lockmode = DB_LOCK_WRITE;
    else
        lockmode = DB_LOCK_READ;

    /*
     * Get a lockerid for this handle.  There are paths through queue
     * rename and remove where this dbp already has a locker, so make
     * sure we don't clobber it and conflict.
     */
    if (env_locking_on(env) && !f_isset(dbp->flags, DB_AM_COMPENSATE) && !f_isset(dbp->flags, DB_AM_RECOVER) &&
        dbp->locker == DB_LOCK_INVALIDID) {
        if ((ret = __lock_id(env, NULL, &dbp->locker)) != 0)
            goto err;
        created_locker = 1;
    }
    lock_init(&dbp->handle_lock);

    if (txn != NULL && dbp->locker != NULL && f_isset(txn->flags, TXN_INFAMILY)) {
        ret = __lock_addfamilylocker(env, txn->txnid, dbp->locker->id, 1);
        if (ret != 0)
            goto err;
        txn = NULL;
    }

    locker = txn == NULL ? dbp->locker : txn->locker;

    oflags = 0;
    if (f_isset(dbp->flags, DB_AM_INMEM))
        real_name = (char *)name;
    else {
        /* Get the real backing file name. */
        ret = __db_appname(env, aflags, name, &dbp->dirname, &real_name);
        if (ret != 0)
            goto err;

        /* Fill in the default file mode. */
        if (mode == 0)
            mode = DB_MODE_660;

        if (flags_isset(flags, DB_RDONLY))
            oflags |= DB_OSO_RDONLY;
        if (flags_isset(flags, DB_TRUNCATE))
            oflags |= DB_OSO_TRUNC;
    }

    retries = 0;
    create_ok = flags_isset(flags, DB_CREATE);
    flags_clear(&flags, DB_CREATE);

retry:
    /*
     * If we cannot create the file, only retry a few times.  We
     * think we might be in a race with another create, but it could
     * be that the backup filename exists (that is, is left over from
     * a previous crash).  It is also possible to read the metadata
     * page while it is being written and fail the checksum.
     */
    if (++retries > DB_RETRY) {
        __db_errx(env, DB_STR_A("0002", "__fop_file_setup:  Retry limit (%d) exceeded", "%d"),
                  DB_RETRY);
        goto err;
    }
    if (!f_isset(dbp->flags, DB_AM_COMPENSATE) && !f_isset(dbp->flags, DB_AM_RECOVER))
        GET_ENVLOCK(env, locker, &elock);
    if (name == NULL)
        ret = ENOENT;
    else if (f_isset(dbp->flags, DB_AM_INMEM)) {
        ret = __env_mpool(dbp, name, flags);
        /*
         * We are using __env_open as a check for existence.
         * However, __env_mpool does an actual open and there
         * are scenarios where the object exists, but cannot be
         * opened, because our settings don't match those internally.
         * We need to check for that explicitly.  We'll need the
         * mpool open to read the meta-data page, so we're going to
         * have to temporarily turn this dbp into an UNKNOWN one.
         */
        if (ret == EINVAL) {
            was_inval = 1;
            save_type = dbp->type;
            dbp->type = DB_UNKNOWN;
            ret = __env_mpool(dbp, name, flags);
            dbp->type = save_type;
        }
    } else
        ret = __os_exists(env, real_name, NULL);

    if (ret == 0) {
        /*
         * If the file exists, there are 5 possible cases:
         * 1. DB_EXCL was specified so this is an error, unless
         *	this is a file left around after a rename and we
         *	are in the same transaction.  This gets decomposed
         *	into several subcases, because we check for various
         *	errors before we know we're in rename.
         * 2. We are truncating, and it doesn't matter what kind
         *	of file it is, we should open/create it.
         * 3. It is 0-length, we are not doing transactions (i.e.,
         *      we are sendmail), we should open/create into it.
         *	-- on-disk files only!
         * 4. Is it a Berkeley struct db file and we should simply open it.
         * 5. It is not a BDB file and we should return an error.
         */

        /* Open file (if there is one). */
reopen:
        if (!f_isset(dbp->flags, DB_AM_INMEM) &&
            (ret = __os_open(env, real_name, 0, oflags, 0, &fhp)) != 0)
            goto err;

        /* Case 2: DB_TRUNCATE: we must do the creation in place. */
        if (flags_isset(flags, DB_TRUNCATE)) {
            if (flags_isset(flags, DB_EXCL)) {
                /* Case 1a: DB_EXCL and DB_TRUNCATE. */
                ret = EEXIST;
                goto err;
            }
            tmpname = (char *)name;
            goto creat2;
        }

        /* Cases 1,3-5: we need to read the meta-data page. */
        if (f_isset(dbp->flags, DB_AM_INMEM)) {
            if (env_logging_on(env) &&
                (ret = __env_dbreg_setup(dbp, txn, NULL, name, TXN_INVALID)) != 0)
                return ret;
            ret = __fop_inmem_read_meta(dbp, txn, name, flags, DB_CHK_META | DB_CHK_ONLY);
        } else {
            ret = __fop_read_meta(
                env, real_name, mbuf, sizeof(mbuf), fhp,
                flags_isset(flags, DB_NOERROR) || (flags_isset(flags, DB_FCNTL_LOCKING) && txn == NULL) ? 1 : 0, &len);

            /* Case 3: 0-length, no txns. */
            if (ret != 0 && len == 0 && txn == NULL) {
                if (flags_isset(flags, DB_EXCL)) {
                    /*
                     * Case 1b: DB_EXCL and
                     * 0-length file exists.
                     */
                    ret = EEXIST;
                    goto err;
                }
                tmpname = (char *)name;
                if (create_ok)
                    goto creat2;
                goto done;
            }

            /*
             * Case 4: This is a valid file.  Now check the
             * checksum and decrypt the file so the file
             * id can be obtained for the handle lock.  Note that
             * the checksum can fail if the database is being
             * written (possible because the handle lock has
             * not been obtained yet).  So on checksum fail retry
             * until the checksum succeeds or the number of
             * retries is exhausted, then throw an error.
             */
            if (ret == 0 &&
                (ret = __db_chk_meta(env, dbp, (DBMETA *)mbuf, DB_CHK_META)) == DB_CHKSUM_FAIL) {
                if ((t_ret = __ENV_LPUT(env, elock)) != 0) {
                    ret = t_ret;
                    goto err;
                }
                /*
                 * Retry unless the number of retries is
                 * exhausted.
                 */
                if (!(retries < DB_RETRY)) {
                    __db_errx(env, DB_STR_A("0210", "%s: metadata page checksum error", "%s"),
                              real_name);
                    if (f_isset(dbp->flags, DB_AM_RECOVER))
                        ret = ENOENT;
                    else
                        ret = EINVAL;
                    goto err;
                }
                CLOSE_HANDLE(dbp, fhp);
                goto retry;
            }
            /* Get the file id for the handle lock. */
            if (ret == 0)
                memcpy(dbp->fileid, ((DBMETA *)mbuf)->uid, DB_FILE_ID_LEN);
        }

        /* Case 5: Invalid file. */
        if (ret != 0)
            goto err;

        /* Now, get our handle lock. */
        if ((ret = __fop_lock_handle(env, dbp, locker, lockmode, NULL, DB_LOCK_NOWAIT)) == 0) {
            if ((ret = __ENV_LPUT(env, elock)) != 0)
                goto err;
        } else if (ret != DB_LOCK_NOTGRANTED ||
                   ((txn != NULL && (f_isset(txn->flags, TXN_NOWAIT))) || f2_isset(dbp, DB2_AM_NOWAIT)))
            goto err;
        else {
            /*
             * We were unable to acquire the handle lock without
             * blocking.  The fact that we are blocking might mean
             * that someone else is trying to delete the file.
             * Since some platforms cannot delete files while they
             * are open (Windows), we are going to have to close
             * the file.  This would be a problem if we were doing
             * FCNTL locking, because our closing the handle would
             * release the FCNTL locks.  Fortunately, if we are
             * doing FCNTL locking, then we should never fail to
             * acquire our handle lock, so we should never get here.
             * We assert it here to make sure we aren't destroying
             * any application level FCNTL semantics.
             */
            DB_ASSERT(env, !flags_isset(flags, DB_FCNTL_LOCKING));
            if (!f_isset(dbp->flags, DB_AM_INMEM))
                CLOSE_HANDLE(dbp, fhp);
            ret = __fop_lock_handle(env, dbp, locker, lockmode, &elock, 0);
            if (ret != 0) {
                if (f_isset(dbp->flags, DB_AM_INMEM))
                    RESET_MPF(dbp, 0);
                goto err;
            }

            /*
             * If we had to wait, we might be waiting on a
             * dummy file used in create/destroy of a database.
             * To be sure we have the correct information we
             * try again.
             */
            if (f_isset(dbp->flags, DB_AM_INMEM)) {
                RESET_MPF(dbp, 0);
                MAKE_INMEM(dbp);
            }
            if ((ret = __ENV_LPUT(env, dbp->handle_lock)) != 0) {
                lock_init(&dbp->handle_lock);
                goto err;
            }
            goto retry;
        }

        /*
         * If we got here, then we have the handle lock, it is now
         * safe to check the rest of the meta data, since the file
         * will not be deleted out from under the handle.
         */
        if (f_isset(dbp->flags, DB_AM_INMEM)) {
            if ((ret = __fop_inmem_read_meta(dbp, txn, name, flags, DB_SKIP_CHK)) != 0)
                goto err;
        } else {
            if ((ret = __db_meta_setup(env, dbp, real_name, (DBMETA *)mbuf, flags, DB_SKIP_CHK)) !=
                0)
                goto err;
        }

        /*
         * Check for a file in the midst of a rename.  If we find that
         * the file is in the midst of a rename, it must be the case
         * that it is in our current transaction (else we would still
         * be blocking), so we can continue along and create a new file
         * with the same name.  In that case, we have to close the file
         * handle because we reuse it below.  This is a case where
         * a 'was_inval' above is OK.
         */
        if (f_isset(dbp->flags, DB_AM_IN_RENAME)) {
            was_inval = 0;
            if (create_ok) {
                if (f_isset(dbp->flags, DB_AM_INMEM)) {
                    RESET_MPF(dbp, DB_MPOOL_DISCARD);
                } else
                    CLOSE_HANDLE(dbp, fhp);
                flags_set(&flags, DB_CREATE);
                goto create;
            } else {
                ret = ENOENT;
                goto err;
            }
        }

        /* If we get here, a was_inval is bad. */
        if (was_inval) {
            ret = EINVAL;
            goto err;
        }

        /*
         * Now, case 1: check for DB_EXCL, because the file that exists
         * is not in the middle of a rename, so we have an error.  This
         * is a weird case, but we need to make sure that we don't
         * continue to hold the handle lock, since technically, we
         * should not have been allowed to open it.
         */
        if (flags_isset(flags, DB_EXCL)) {
            ret = __ENV_LPUT(env, dbp->handle_lock);
            lock_init(&dbp->handle_lock);
            if (ret == 0)
                ret = EEXIST;
            goto err;
        }
        goto done;
    }

    /* File does not exist. */
    if (!create_ok || ret != ENOENT)
        goto err;
    flags_set(&flags, DB_CREATE);
    /*
     * If we were trying to open a non-existent master database
     * readonly clear that here.
     */
    flags_clear(&flags, DB_RDONLY);
    f_clear(&dbp->flags, DB_AM_RDONLY);
    ret = 0;

    /*
     * We need to create file, which means that we need to set up the file,
     * the fileid and the locks.  Then we need to call the appropriate
     * routines to create meta-data pages.  For in-memory files, we retain
     * the environment lock, while for on-disk files, we drop the env lock
     * and create into a temporary.
     */
    if (!f_isset(dbp->flags, DB_AM_INMEM) && (ret = __ENV_LPUT(env, elock)) != 0)
        goto err;

create:
    if (txn != NULL && IS_REP_CLIENT(env) && !f_isset(dbp->flags, DB_AM_NOT_DURABLE)) {
        __db_errx(env, DB_STR("0003", "Transactional create on replication client disallowed"));
        ret = EINVAL;
        goto err;
    }

    if (f_isset(dbp->flags, DB_AM_INMEM)) {
        if (env_logging_on(env) && (ret = __env_dbreg_setup(dbp, txn, NULL, name, TXN_INVALID)) != 0)
            return ret;
        ret = __fop_inmem_create(dbp, name, txn, flags);
        if (ret != 0)
            return ret;
    } else {
        ret = __db_backup_name(env, name, txn, &tmpname);
        if (ret != 0)
            goto err;
        if (env_txn_on(env) && txn != NULL && (ret = __txn_begin(env, NULL, txn, &stxn, 0)) != 0)
            goto err;
        ret = __fop_create(env, stxn, &fhp, tmpname, &dbp->dirname, aflags, mode, dflags);
        if (ret !=
            0) {
            /*
             * If no transactions, there is a race on creating the
             * backup file, as the backup file name is the same for
             * all processes.  Wait for the other process to finish
             * with the name.
             */
            if (!env_txn_on(env) && ret == EEXIST) {
                free(tmpname);
                tmpname = NULL;
                __os_yield(env, 1, 0);
                goto retry;
            }
            goto err;
        }
        tmp_created = 1;
    }

creat2:
    if (!f_isset(dbp->flags, DB_AM_INMEM)) {
        ret = __db_appname(env, aflags, tmpname, &dbp->dirname, &real_tmpname);
        if (ret != 0)
            goto err;

        /* Set the pagesize if it isn't yet set. */
        if (dbp->pgsize == 0 && (ret = __fop_set_pgsize(dbp, fhp, real_tmpname)) != 0)
            goto errmsg;

        /* Construct a file_id. */
        ret = __os_fileid(env, real_tmpname, 1, dbp->fileid);
        if (ret != 0)
            goto errmsg;
    }

    if ((ret = __db_new_file(dbp, ip, f_isset(dbp->flags, DB_AM_INMEM) ? txn : stxn, fhp, tmpname)) != 0)
        goto err;

    /* Output the REOPEN record after we create. */
    if (f_isset(dbp->flags, DB_AM_INMEM) && dbp->log_filename != NULL &&
        (ret = __dbreg_log_id(dbp, txn, dbp->log_filename->id, 0)) != 0)
        return ret;

    /*
     * We need to close the handle here on platforms where remove and
     * rename fail if a handle is open (including Windows).
     */
    CLOSE_HANDLE(dbp, fhp);

    /*
     * Now move the file into place unless we are creating in place (because
     * we created a database in a file that started out 0-length).  If
     * this is an in-memory file, we may or may not hold the environment
     * lock depending on how we got here.
     */
    if (!f_isset(dbp->flags, DB_AM_COMPENSATE) && !f_isset(dbp->flags, DB_AM_RECOVER) && !lock_isset(&elock))
        GET_ENVLOCK(env, locker, &elock);

    if (f_isset(dbp->flags, DB_AM_IN_RENAME)) {
        f_clear(&dbp->flags, DB_AM_IN_RENAME);
        __txn_remrem(env, txn, real_name);
    } else if (name == tmpname) {
        /* We created it in place. */
    } else if (!f_isset(dbp->flags, DB_AM_INMEM) && __os_exists(env, real_name, NULL) == 0) {
        /*
         * Someone managed to create the file; remove our temp
         * and try to open the file that now exists.
         */
        (void)__fop_remove(env, NULL, dbp->fileid, tmpname, &dbp->dirname, aflags, dflags);
        (void)__ENV_LPUT(env, dbp->handle_lock);
        lock_init(&dbp->handle_lock);

        if (stxn != NULL) {
            ret = __txn_abort(stxn);
            stxn = NULL;
        }
        if (ret != 0)
            goto err;
        goto reopen;
    }

    if (name != NULL &&
        (ret = __fop_lock_handle(env, dbp, locker, DB_LOCK_WRITE, NULL,
                                 txn_nowait_flag(txn) |
                                     (f2_isset(dbp, DB2_AM_NOWAIT) ? DB_LOCK_NOWAIT : 0))) != 0)
        goto err;
    if (tmpname != NULL && tmpname != name &&
        (ret = __fop_rename(env, stxn, tmpname, name, &dbp->dirname, dbp->fileid, aflags, 1,
                            dflags)) != 0)
        goto err;
    if ((ret = __ENV_LPUT(env, elock)) != 0)
        goto err;

    if (stxn != NULL) {
        *retidp = stxn->txnid;
        ret = __txn_commit(stxn, 0);
        stxn = NULL;
    } else
        *retidp = TXN_INVALID;

    if (ret != 0)
        goto err;

    f_set(&dbp->flags, DB_AM_CREATED);

    if (0) {
errmsg:
        __db_err(env, ret, "%s", name);

err:
        CLOSE_HANDLE(dbp, fhp);
        if (stxn != NULL)
            (void)__txn_abort(stxn);
        if (tmp_created && txn == NULL)
            (void)__fop_remove(env, NULL, NULL, tmpname, NULL, aflags, dflags);
        if (txn == NULL)
            (void)__ENV_LPUT(env, dbp->handle_lock);
        (void)__ENV_LPUT(env, elock);
        if (created_locker) {
            (void)__lock_id_free(env, dbp->locker);
            dbp->locker = NULL;
        }
    }

done: /*
     * There are cases where real_name and tmpname take on the
     * exact same string, so we need to make sure that we do not
     * free twice.
     */
    if (!truncating && tmpname != NULL && tmpname != name)
        free(tmpname);
    if (real_name != name && real_name != NULL)
        free(real_name);
    if (real_tmpname != NULL)
        free(real_tmpname);
    CLOSE_HANDLE(dbp, fhp);

    return ret;
}

/*
 *	Set the page size based on file information.
 */
static int __fop_set_pgsize(struct db *dbp, DB_FH *fhp, const char *name)
{
    uint32_t iopsize;
    int ret;

    struct __env *env = dbp->env;

    /*
     * Use the filesystem's optimum I/O size as the pagesize if a pagesize
     * not specified.  Some filesystems have 64K as their optimum I/O size,
     * but as that results in fairly large default caches, we limit the
     * default pagesize to 16K.
     */
    if ((ret = __os_ioinfo(env, name, fhp, NULL, NULL, &iopsize)) != 0) {
        __db_err(env, ret, "%s", name);
        return ret;
    }
    if (iopsize < 512)
        iopsize = 512;
    if (iopsize > 16 * 1024)
        iopsize = 16 * 1024;

    /*
     * Sheer paranoia, but we don't want anything that's not a power-of-2
     * (we rely on that for alignment of various types on the pages), and
     * we want a multiple of the sector size as well.  If the value
     * we got out of __os_ioinfo looks bad, use a default instead.
     */
    if (!is_valid_pagesize(iopsize))
        iopsize = DB_DEF_IOSIZE;

    dbp->pgsize = iopsize;
    f_set(&dbp->flags, DB_AM_PGDEF);

    return 0;
}

/*
 * Subdb setup is significantly simpler than file setup.  In terms of
 * locking, for the duration of the operation/transaction, the locks on
 * the meta-data page will suffice to protect us from simultaneous operations
 * on the sub-database.  Before we complete the operation though, we'll get a
 * handle lock on the subdatabase so that on one else can try to remove it
 * while we've got it open.  We use an object that looks like the meta-data
 * page lock with a different type (DB_HANDLE_LOCK) for the long-term handle.
 * locks.
 */
int __fop_subdb_setup(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *mname, const char *name,
    int mode, uint32_t flags)
{
    db_lockmode_t lkmode;
    int ret, t_ret;

    struct db *mdbp = NULL;
    struct __env *env = dbp->env;

    uint32_t mflags = flags | DB_RDONLY;
retry:
    if ((ret = __db_master_open(dbp, ip, txn, mname, mflags, mode, &mdbp)) != 0)
        return ret;
    /*
     * If we created this file, then we need to set the DISCARD flag so
     * that if we fail in the middle of this routine, we discard from the
     * mpool any pages that we just created.
     */
    if (f_isset(mdbp->flags, DB_AM_CREATED))
        f_set(&mdbp->flags, DB_AM_DISCARD);

    /*
     * We are going to close this instance of the master, so we can
     * steal its handle instead of reopening a handle on the database.
     */
    if (flags_isset(flags, DB_FCNTL_LOCKING)) {
        dbp->saved_open_fhp = mdbp->saved_open_fhp;
        mdbp->saved_open_fhp = NULL;
    }

    /* Copy the pagesize and set the sub-database flag. */
    dbp->pgsize = mdbp->pgsize;
    f_set(&dbp->flags, DB_AM_SUBDB);

    if (name != NULL && (ret = __db_master_update(mdbp, dbp, ip, txn, name, dbp->type, MU_OPEN,
                                                  NULL, flags)) != 0) {
        if (ret == EBADF && f_isset(mdbp->flags, DB_AM_RDONLY)) {
            /* We need to reopen the master R/W to do the create. */
            ret = __db_close(mdbp, txn, 0);
            if (ret != 0)
                goto err;
            fld_clear(&(mflags), DB_RDONLY);
            goto retry;
        }
        goto err;
    }

    /*
     * Hijack the master's locker ID as well, so that our locks don't
     * conflict with the master's.  Since we're closing the master,
     * that locker would just have been freed anyway.  Once we've gotten
     * the locker id, we need to acquire the handle lock for this
     * subdatabase.
     */
    dbp->locker = mdbp->locker;
    mdbp->locker = NULL;

    DB_TEST_RECOVERY(dbp, DB_TEST_POSTLOG, ret, mname);

    /*
     * We copy our fileid from our master so that we all open
     * the same file in mpool.  We'll use the meta-pgno to lock
     * so that we end up with different handle locks.
     */

    memcpy(dbp->fileid, mdbp->fileid, DB_FILE_ID_LEN);
    lkmode = f_isset(dbp->flags, DB_AM_CREATED) || flags_isset(flags, DB_WRITEOPEN) || f2_isset(dbp, DB2_AM_EXCL)
                 ? DB_LOCK_WRITE
                 : DB_LOCK_READ;
    if ((ret = __fop_lock_handle(env, dbp, txn == NULL ? dbp->locker : txn->locker, lkmode, NULL,
                                 txn_nowait_flag(txn) |
                                     (f2_isset(dbp, DB2_AM_NOWAIT) ? DB_LOCK_NOWAIT : 0))) != 0)
        goto err;

    ret = __db_init_subdb(mdbp, dbp, name, ip, txn);
    if (ret != 0) {
        /*
         * If there was no transaction and we created this database,
         * then we need to undo the update of the master database.
         */
        if (f_isset(dbp->flags, DB_AM_CREATED) && txn == NULL)
            (void)__db_master_update(mdbp, dbp, ip, txn, name, dbp->type, MU_REMOVE, NULL, 0);
        f_clear(&dbp->flags, DB_AM_CREATED);
        goto err;
    }

    /*
     * XXX
     * This should have been done at the top of this routine.  The problem
     * is that __db_init_subdb() uses "standard" routines to process the
     * meta-data page and set information in the struct db handle based on it.
     * Those routines have to deal with swapped pages and will normally set
     * the DB_AM_SWAP flag.  However, we use the master's metadata page and
     * that has already been swapped, so they get the is-swapped test wrong.
     */
    f_clear(&dbp->flags, DB_AM_SWAP);
    f_set(&dbp->flags, f_isset(mdbp->flags, DB_AM_SWAP));

    /*
     * In the file create case, these happen in separate places so we have
     * two different tests.  They end up in the same place for subdbs, but
     * for compatibility with file testing, we put them both here anyway.
     */
    DB_TEST_RECOVERY(dbp, DB_TEST_POSTLOGMETA, ret, mname);
    DB_TEST_RECOVERY(dbp, DB_TEST_POSTSYNC, ret, mname);

    /*
     * File exists and we have the appropriate locks; we should now
     * process a normal open.
     */
    if (f_isset(mdbp->flags, DB_AM_CREATED)) {
        f_set(&dbp->flags, DB_AM_CREATED_MSTR);
        f_clear(&mdbp->flags, DB_AM_DISCARD);
    }

    if (0) {
err:
        DB_TEST_RECOVERY_LABEL
        if (txn == NULL)
            (void)__ENV_LPUT(env, dbp->handle_lock);
    }

    /*
     * The master's handle lock is under the control of the
     * subdb (it acquired the master's locker).  We want to
     * keep the master's handle lock so that no one can remove
     * the file while the subdb is open.  If we register the
     * trade event and then invalidate the copy of the lock
     * in the master's handle, that will accomplish this.  However,
     * before we register this event, we'd better remove any
     * events that we've already registered for the master.
     */
    if (!f_isset(dbp->flags, DB_AM_RECOVER) && txn_is_real(txn)) {
        /* Unregister old master events. */
        __txn_remlock(env, txn, &mdbp->handle_lock, DB_LOCK_INVALIDID);

        /* Now register the new event. */
        if ((t_ret = __txn_lockevent(env, txn, dbp, &mdbp->handle_lock,
                                     dbp->locker == NULL ? mdbp->locker : dbp->locker)) != 0 &&
            ret == 0)
            ret = t_ret;
    }
    lock_init(&mdbp->handle_lock);

    /*
     * If the master was created, we need to sync so that the metadata
     * page is correct on disk for recovery, since it isn't read through
     * mpool.  If we're opening a subdb in an existing file, we can skip
     * the sync.
     */
    if ((t_ret = __db_close(mdbp, txn, f_isset(dbp->flags, DB_AM_CREATED_MSTR) ? 0 : DB_NOSYNC)) != 0 &&
        ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Open handle appropriately and lock for removal of a database file.
 */
int __fop_remove_setup( struct db *dbp, DB_TXN *txn, const char *name, uint32_t flags)
{
    DB_FH *fhp;
    struct db_lock elock;
    struct __env *env;
    uint8_t mbuf[DBMETASIZE];

    env = dbp->env;

    lock_init(&elock);
    fhp = NULL;
    int ret = 0;

    /* Create locker if necessary. */
retry:
    if (env_locking_on(env)) {
        if (txn_is_real(txn))
            dbp->locker = txn->locker;
        else if (dbp->locker == DB_LOCK_INVALIDID) {
            if ((ret = __lock_id(env, NULL, &dbp->locker)) != 0)
                goto err;
            if (txn != NULL && f_isset(txn->flags, TXN_INFAMILY) &&
                (ret = __lock_addfamilylocker(env, txn->txnid, dbp->locker->id, 1)) != 0)
                goto err;
        }
    }

    /*
     * We are about to open a file handle and then possibly close it.
     * We cannot close handles if we are doing FCNTL locking.  However,
     * there is no way to pass the FCNTL flag into this routine via the
     * user API.  The only way we can get in here and be doing FCNTL
     * locking is if we are trying to clean up an open that was called
     * with FCNTL locking.  In that case, the save_fhp should already be
     * set.  So, we use that field to tell us if we need to make sure
     * that we shouldn't close the handle.
     */
    fhp = dbp->saved_open_fhp;
    DB_ASSERT(env, flags_isset(flags, DB_FCNTL_LOCKING) || fhp == NULL);

    /*
     * Lock environment to protect file open.  That will enable us to
     * read the meta-data page and get the fileid so that we can lock
     * the handle.
     */
    GET_ENVLOCK(env, dbp->locker, &elock);

    /* Open database. */
    if (f_isset(dbp->flags, DB_AM_INMEM)) {
        ret = __env_mpool(dbp, name, flags);
        if (ret == 0)
            ret = __os_strdup(env, name, &dbp->dname);
    } else if (fhp == NULL)
        ret = __os_open(env, name, 0, DB_OSO_RDONLY, 0, &fhp);
    if (ret != 0)
        goto err;

    /* Get meta-data */
    if (f_isset(dbp->flags, DB_AM_INMEM))
        ret = __fop_inmem_read_meta(dbp, txn, name, flags, DB_CHK_META);
    else if ((ret = __fop_read_meta(env, name, mbuf, sizeof(mbuf), fhp, 0, NULL)) == 0)
        ret = __db_meta_setup(env, dbp, name, (DBMETA *)mbuf, flags, DB_CHK_META | DB_CHK_NOLSN);
    if (ret != 0)
        goto err;

    /*
     * Now, get the handle lock.  We first try with NOWAIT, because if
     * we have to wait, we're going to have to close the file and reopen
     * it, so that if there is someone else removing it, our open doesn't
     * prevent that.
     */
    if ((ret = __fop_lock_handle(env, dbp, dbp->locker, DB_LOCK_WRITE, NULL, DB_LOCK_NOWAIT)) !=
        0) {
        /*
         * Close the file, block on the lock, clean up the dbp, and
         * then start all over again.
         */
        if (!f_isset(dbp->flags, DB_AM_INMEM) && !flags_isset(flags, DB_FCNTL_LOCKING)) {
            (void)__os_closehandle(env, fhp);
            fhp = NULL;
        }
        if (ret != DB_LOCK_NOTGRANTED || (txn != NULL && f_isset(txn->flags, TXN_NOWAIT)))
            goto err;
        else if ((ret = __fop_lock_handle(env, dbp, dbp->locker, DB_LOCK_WRITE, &elock, 0)) != 0)
            goto err;

        if (f_isset(dbp->flags, DB_AM_INMEM)) {
            (void)__lock_put(env, &dbp->handle_lock);
            (void)__db_refresh(dbp, txn, DB_NOSYNC, NULL, 1);
        } else {
            if (txn != NULL)
                dbp->locker = NULL;
            (void)__db_refresh(dbp, txn, DB_NOSYNC, NULL, 0);
        }
        goto retry;
    } else if ((ret = __ENV_LPUT(env, elock)) != 0)
        goto err;
    else if (f_isset(dbp->flags, DB_AM_IN_RENAME))
        ret = ENOENT;

    if (0) {
err:
        (void)__ENV_LPUT(env, elock);
    }
    if (fhp != NULL && !flags_isset(flags, DB_FCNTL_LOCKING))
        (void)__os_closehandle(env, fhp);
    /*
     * If this is a real file and we are going to proceed with the removal,
     * then we need to make sure that we don't leave any pages around in the
     * mpool since the file is closed and will be reopened again before
     * access.  However, this might be an in-memory file, in which case
     * we will handle the discard from the mpool later as it's the "real"
     * removal of the database.
     */
    if (ret == 0 && !f_isset(dbp->flags, DB_AM_INMEM))
        f_set(&dbp->flags, DB_AM_DISCARD);
    return ret;
}

/*
 *	Read the meta-data page from a file and return it in buf.
 */
int __fop_read_meta( struct __env *env, const char *name, uint8_t *buf, size_t size, DB_FH *fhp, int errok, size_t *nbytesp)
{
    size_t nr;
    int ret;
    uint8_t *rbuf;
    /*
     * Bounce storage for the O_DIRECT case below.  DB_FOP_DIRECT_ALIGN is
     * the largest logical block size we align for; 4096 covers every device
     * in common use (512e and 4Kn both), and over-aligning is harmless.
     * The extra DB_FOP_DIRECT_ALIGN bytes are the slack ALIGNP_INC needs to
     * round the base address up.
     */
#define DB_FOP_DIRECT_ALIGN 4096
    uint8_t alignbuf[DBMETASIZE + DB_FOP_DIRECT_ALIGN];

    /*
     * Our caller wants to know the number of bytes read, even if we
     * return an error.
     */
    if (nbytesp != NULL)
        *nbytesp = 0;

    /*
     * O_DIRECT requires a block-aligned transfer buffer, but every caller
     * hands us a plain stack array (uint8_t mbuf[DBMETASIZE]) carrying only
     * the platform's scalar alignment.  Under DB_DIRECT_DB that made the very
     * first metadata read fail EINVAL, so no database could be opened at all
     * -- and because it depends on whether the kernel tolerates an unaligned
     * buffer for the particular call, it reproduced on some systems and not
     * others, which is the worst kind of latent bug: green on the developer's
     * machine, broken on the deployment's storage.
     *
     * This function is the single choke point for metadata reads, so aligning
     * here covers all eight call sites and any future one without touching
     * their signatures.  We use an over-sized stack buffer plus ALIGNP_INC
     * rather than an aligned allocation: nothing to free, so no error path can
     * leak, which matters on the database-open path.  The copy is one
     * DBMETASIZE block per open, on a path that already performs a read.
     *
     * Only taken when DB_DIRECT_DB is set, so the default path is byte for
     * byte what it was.
     */
    nr = 0;
    rbuf = buf;
    if (size <= DBMETASIZE && f_isset((env->env_dbenv)->flags, DB_ENV_DIRECT_DB))
        rbuf = ALIGNP_INC(alignbuf, DB_FOP_DIRECT_ALIGN);

    ret = __os_read(env, fhp, rbuf, size, &nr);
    if (rbuf != buf && nr != 0)
        memcpy(buf, rbuf, nr < size ? nr : size);
    if (nbytesp != NULL)
        *nbytesp = nr;

    if (ret != 0) {
        if (!errok)
            __db_err(env, ret, "%s", name);
        goto err;
    }

    if (nr != size) {
        if (!errok)
            __db_errx(env,
                      DB_STR_A("0004", "fop_read_meta: %s: unexpected file type or format", "%s"),
                      name);
        ret = EINVAL;
    }

err:
    return ret;
}

/*
 *	This implements the creation and name swapping of dummy files that
 * we use for remove and rename (remove is simply a rename with a delayed
 * remove).
 *
 */
int __fop_dummy( struct db *dbp, DB_TXN *txn, const char *old, const char *new)
{
    struct db *tmpdbp;
    DB_TXN *stxn;
    struct __env *env;
    char *back;
    int ret, t_ret;
    uint8_t mbuf[DBMETASIZE];

    env = dbp->env;
    back = NULL;
    stxn = NULL;
    tmpdbp = NULL;

    DB_ASSERT(env, txn != NULL);

    /*
     * Begin sub transaction to encapsulate the rename.  Note that we
     * expect the inmem_swap calls to complete the sub-transaction,
     * aborting on error and committing on success.
     */
    if (env_txn_on(env) && (ret = __txn_begin(env, NULL, txn, &stxn, 0)) != 0)
        goto err;

    /* We need to create a dummy file as a place holder. */
    ret = __db_backup_name(env, new, stxn, &back);
    if (ret != 0)
        goto err;
    /* Create a dummy dbp handle. */
    ret = __db_create_internal(&tmpdbp, env, 0);
    if (ret != 0)
        goto err;
    if (f_isset(dbp->flags, DB_AM_NOT_DURABLE) && (ret = __db_set_flags(tmpdbp, DB_TXN_NOT_DURABLE)) != 0)
        goto err;
    memset(mbuf, 0, sizeof(mbuf));
    ret = f_isset(dbp->flags, DB_AM_INMEM) ? __fop_inmem_dummy(tmpdbp, stxn, back, mbuf)
                                    : __fop_ondisk_dummy(tmpdbp, stxn, back, mbuf);

    if (ret != 0)
        goto err;

    ret = f_isset(dbp->flags, DB_AM_INMEM)
              ? __fop_inmem_swap(dbp, tmpdbp, stxn, old, new, back, txn->locker)
              : __fop_ondisk_swap(dbp, tmpdbp, stxn, old, new, back, txn->locker);
    stxn = NULL;
    if (ret != 0)
        goto err;

err:
    if (stxn != NULL)
        (void)__txn_abort(stxn);
    if (tmpdbp != NULL && (t_ret = __db_close(tmpdbp, NULL, 0)) != 0 && ret == 0)
        ret = t_ret;
    if (back != NULL)
        free(back);
    return ret;
}

/*
 *	Do the appropriate file locking and file system operations
 * to effect a dbrename in the absence of transactions (__fop_dummy
 * and the subsequent calls in __db_rename do the work for the
 * transactional case).
 */
int __fop_dbrename(struct db *dbp, const char *old, const char *new)
{
    struct db_lock elock;
    int ret, t_ret;

    struct __env *env = dbp->env;
    char *real_new = NULL;
    char *real_old = NULL;
    lock_init(&elock);

    if (f_isset(dbp->flags, DB_AM_INMEM)) {
        real_new = (char *)new;
        real_old = (char *)old;
    } else {
        /* Get full names. */
        ret = __db_appname(env, DB_APP_DATA, old, &dbp->dirname, &real_old);
        if (ret != 0)
            goto err;

        ret = __db_appname(env, DB_APP_DATA, new, &dbp->dirname, &real_new);
        if (ret != 0)
            goto err;
    }

    /*
     * It is an error to rename a file over one that already exists,
     * as that wouldn't be transaction-safe.  We check explicitly
     * for ondisk files, but it's done memp_nameop for in-memory ones.
     */
    GET_ENVLOCK(env, dbp->locker, &elock);
    ret = f_isset(dbp->flags, DB_AM_INMEM) ? ENOENT : __os_exists(env, real_new, NULL);

    if (ret == 0) {
        ret = EEXIST;
        __db_errx(env, DB_STR_A("0005", "rename: file %s exists", "%s"), real_new);
        goto err;
    }

    ret = __memp_nameop(env, dbp->fileid, new, real_old, real_new, f_isset(dbp->flags, DB_AM_INMEM));

err:
    if ((t_ret = __ENV_LPUT(env, elock)) != 0 && ret == 0)
        ret = t_ret;
    if (!f_isset(dbp->flags, DB_AM_INMEM) && real_old != NULL)
        free(real_old);
    if (!f_isset(dbp->flags, DB_AM_INMEM) && real_new != NULL)
        free(real_new);
    return ret;
}

static int __fop_inmem_create( struct db *dbp, const char *name, DB_TXN *txn, uint32_t flags)
{
    struct db_dbt fid_dbt, name_dbt;
    struct db_lsn lsn;
    int ret;
    int32_t lfid;
    uint32_t dflags, *p32;

    struct __env *env = dbp->env;
    dflags = f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0;

    MAKE_INMEM(dbp);

    /* Set the pagesize if it isn't yet set. */
    if (dbp->pgsize == 0)
        dbp->pgsize = DB_DEF_IOSIZE;

    /*
     * Construct a file_id.
     *
     * If this file has no name, then we only need a fileid for locking.
     * If this file has a name, we need the fileid both for locking and
     * matching in the memory pool.  So, with unnamed in-memory databases,
     * use a lock_id.  For named in-memory files, we need to find a value
     * that we can use to uniquely identify a name/fid pair.  We use a
     * combination of a unique id (__os_unique_id) and a hash of the
     * original name.
     */
    if (name == NULL) {
        if (env_locking_on(env) && (ret = __lock_id(env, (uint32_t *)dbp->fileid, NULL)) != 0)
            goto err;
    } else {
        p32 = (uint32_t *)(&dbp->fileid[0]);
        __os_unique_id(env, p32);
        p32++;
        (void)strncpy((char *)p32, name, DB_FILE_ID_LEN - sizeof(uint32_t));
        dbp->preserve_fid = 1;

        if (DBENV_LOGGING(env) &&
#if !defined(DEBUG_WOP) && defined(NDEBUG)
            txn != NULL &&
#endif
            dbp->log_filename != NULL)
            memcpy(dbp->log_filename->ufid, dbp->fileid, DB_FILE_ID_LEN);
    }

    /* Now, set the fileid. */
    ret = __memp_set_fileid(dbp->mpf, dbp->fileid);
    if (ret != 0)
        goto err;

    ret = __env_mpool(dbp, name, flags);
    if (ret != 0)
        goto err;

    if (DBENV_LOGGING(env) &&
#if !defined(DEBUG_WOP)
        txn != NULL &&
#endif
        name != NULL) {
        dbt_init(&name_dbt, name, strlen(name) + 1);
        memset(&fid_dbt, 0, sizeof(fid_dbt));
        fid_dbt.data = dbp->fileid;
        fid_dbt.size = DB_FILE_ID_LEN;
        lfid = dbp->log_filename == NULL ? DB_LOGFILEID_INVALID : dbp->log_filename->id;
        ret = __crdel_inmem_create_log(env, txn, &lsn, dflags, lfid, &name_dbt, &fid_dbt,
                                            dbp->pgsize);
        if (ret != 0)
            goto err;
    }

    f_set(&dbp->flags, DB_AM_CREATED);

err:
    return ret;
}

static int __fop_inmem_read_meta( struct db *dbp, DB_TXN *txn, const char *name, uint32_t flags, uint32_t chkflags)
{
    DBMETA *metap;
    DB_THREAD_INFO *ip;
    int ret, t_ret;

    if (txn == NULL) {
        int enter_ret = env_enter(dbp->env, &ip);
        if (enter_ret != 0)
            return enter_ret;
    }
    else
        ip = txn->thread_info;

    db_pgno_t pgno = PGNO_BASE_MD;
    ret = __memp_fget(dbp->mpf, &pgno, ip, txn, 0, &metap);
    if (ret != 0)
        return ret;
    if (fld_isset(chkflags, DB_CHK_ONLY)) {
        ret = __db_chk_meta(dbp->env, dbp, metap, chkflags);
        if (ret == 0)
            memcpy(dbp->fileid, ((DBMETA *)metap)->uid, DB_FILE_ID_LEN);
    } else
        ret = __db_meta_setup(dbp->env, dbp, name, metap, flags, chkflags);

    if ((t_ret = __memp_fput(dbp->mpf, ip, metap, dbp->priority)) && ret == 0)
        ret = t_ret;

    return ret;
}

static int __fop_ondisk_dummy( struct db *dbp, DB_TXN *txn, const char *name, uint8_t *mbuf)
{
    int ret;

    char *realname = NULL;
    struct __env *env = dbp->env;
    uint32_t dflags = f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0;

    ret = __db_appname(env, DB_APP_DATA, name, &dbp->dirname, &realname);
    if (ret != 0)
        goto err;

    if ((ret = __fop_create(env, txn, NULL, name, &dbp->dirname, DB_APP_DATA, 0, dflags)) != 0)
        goto err;

    ret = __os_fileid(env, realname, 1, ((DBMETA *)mbuf)->uid);
    if (ret != 0)
        goto err;

    ((DBMETA *)mbuf)->magic = DB_RENAMEMAGIC;
    if ((ret = __fop_write(env, txn, name, dbp->dirname, DB_APP_DATA, NULL, 0, 0, 0, mbuf,
                           DBMETASIZE, 1, dflags)) != 0)
        goto err;

    memcpy(dbp->fileid, ((DBMETA *)mbuf)->uid, DB_FILE_ID_LEN);

err:
    if (realname != NULL)
        free(realname);

    return ret;
}

static int __fop_inmem_dummy( struct db *dbp, DB_TXN *txn, const char *name, uint8_t *mbuf)
{
    DBMETA *metap;
    DB_THREAD_INFO *ip;
    int ret, t_ret;

    if ((ret = __fop_inmem_create(dbp, name, txn, DB_CREATE)) != 0)
        return ret;
    if (txn == NULL) {
        int enter_ret = env_enter(dbp->env, &ip);
        if (enter_ret != 0)
            return enter_ret;
    }
    else
        ip = txn->thread_info;

    db_pgno_t pgno = PGNO_BASE_MD;
    if ((ret = __memp_fget(dbp->mpf, &pgno, ip, txn, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &metap)) !=
        0)
        return ret;
    /* Check file existed. */
    if (metap->magic != 0)
        ret = EEXIST;
    else
        metap->magic = DB_RENAMEMAGIC;

    /* Copy the fileid onto the meta-data page. */
    memcpy(metap->uid, dbp->fileid, DB_FILE_ID_LEN);

    if ((t_ret = __memp_fput(dbp->mpf, ip, metap,
                             ret == 0 ? dbp->priority : DB_PRIORITY_VERY_LOW)) != 0 &&
        ret == 0)
        ret = t_ret;

    if (ret != 0)
        goto err;

    ((DBMETA *)mbuf)->magic = DB_RENAMEMAGIC;

err:
    return ret;
}

static int __fop_ondisk_swap( struct db *dbp, struct db *tmpdbp, DB_TXN *txn, const char *old, const char *new, const char *back, DB_LOCKER *locker)
{
    struct db_dbt fiddbt, namedbt, tmpdbt;
    DB_FH *fhp;
    struct db_lock elock;
    struct db_lsn lsn;
    DB_TXN *parent;
    struct __env *env;
    uint8_t mbuf[DBMETASIZE];
    uint32_t child_txnid, dflags;
    int ret, t_ret;
    char *realold, *realnew;

    env = dbp->env;
    DB_ASSERT(env, txn != NULL);
    DB_ASSERT(env, old != NULL);

    realold = realnew = NULL;
    lock_init(&elock);
    fhp = NULL;
    dflags = f_isset(dbp->flags, DB_AM_NOT_DURABLE) ? DB_LOG_NOT_DURABLE : 0;

    ret = __db_appname(env, DB_APP_DATA, new, &dbp->dirname, &realnew);
    if (ret != 0)
        goto err;

    /* Now, lock the name space while we initialize this file. */
retry:
    GET_ENVLOCK(env, locker, &elock);
    if (__os_exists(env, realnew, NULL) == 0) {
        /*
         * It is possible that the only reason this file exists is
         * because we've done a previous rename of it and we have
         * left a placeholder here.  We need to check for that case
         * and allow this rename to succeed if that's the case.
         */
        ret = __os_open(env, realnew, 0, 0, 0, &fhp);
        if (ret != 0)
            goto err;
        if ((ret = __fop_read_meta(env, realnew, mbuf, sizeof(mbuf), fhp, 0, NULL)) != 0 ||
            (ret = __db_meta_setup(env, tmpdbp, realnew, (DBMETA *)mbuf, 0, DB_CHK_META)) != 0) {
            ret = EEXIST;
            goto err;
        }
        ret = __os_closehandle(env, fhp);
        fhp = NULL;
        if (ret != 0)
            goto err;

        /*
         * Now, try to acquire the handle lock.  If the handle is locked
         * by our current, transaction, then we'll get it and life is
         * good.
         *
         * Alternately, it's not locked at all, we'll get the lock, but
         * we will realize it exists and consider this an error.
         *
         * However, if it's held by another transaction, then there
         * could be two different scenarios: 1) the file is in the
         * midst of being created or deleted and when that transaction
         * is over, we might be able to proceed. 2) the file is open
         * and exists and we should report an error. In order to
         * distinguish these two cases, we do the following. First, we
         * try to acquire a READLOCK.  If the handle is in the midst of
         * being created, then we'll block because a writelock is held.
         * In that case, we should request a blocking write, and when we
         * get the lock, we should then go back and check to see if the
         * object exists and start all over again.
         *
         * If we got the READLOCK, then either no one is holding the
         * lock or someone has an open handle and the fact that the file
         * exists is problematic.  So, in this case, we request the
         * WRITELOCK non-blocking -- if it succeeds, we're golden.  If
         * it fails, then the file exists and we return EEXIST.
         */
        if ((ret = __fop_lock_handle(env, tmpdbp, locker, DB_LOCK_READ, NULL, DB_LOCK_NOWAIT)) !=
            0) {
            /*
             * Someone holds a write-lock.  Wait for the write-lock
             * and after we get it, release it and start over.
             */
            ret = __fop_lock_handle(env, tmpdbp, locker, DB_LOCK_WRITE, &elock, 0);
            if (ret != 0)
                goto err;
            ret = __lock_put(env, &tmpdbp->handle_lock);
            if (ret != 0)
                goto err;
            if ((ret = __db_refresh(tmpdbp, NULL, 0, NULL, 0)) != 0)
                goto err;
            goto retry;
        }

        /* We got the read lock; try to upgrade it. */
        ret = __fop_lock_handle(env, tmpdbp, locker, DB_LOCK_WRITE, NULL,
                                DB_LOCK_UPGRADE | DB_LOCK_NOWAIT);
        if (ret != 0) {
            /*
             * We did not get the writelock, so someone
             * has the handle open.  This is an error.
             */
            (void)__lock_put(env, &tmpdbp->handle_lock);
            ret = EEXIST;
        } else if (f_isset(tmpdbp->flags, DB_AM_IN_RENAME))
            /* We got the lock and are renaming it. */
            ret = 0;
        else { /* We got the lock, but the file exists. */
            (void)__lock_put(env, &tmpdbp->handle_lock);
            ret = EEXIST;
        }
        if (ret != 0)
            goto err;
    }

    /*
     * While we have the namespace locked, do the renames and then
     * swap for the handle lock.
     */
    ret = __fop_rename(env, txn, old, new, &dbp->dirname, dbp->fileid, DB_APP_DATA, 1,
                            dflags);
    if (ret != 0)
        goto err;
    ret = __fop_rename(env, txn, back, old, &dbp->dirname, tmpdbp->fileid, DB_APP_DATA, 0,
                            dflags);
    if (ret != 0)
        goto err;
    if ((ret = __fop_lock_handle(env, tmpdbp, locker, DB_LOCK_WRITE, &elock, txn_nowait_flag(txn))) !=
        0)
        goto err;

    /*
     * We just acquired a transactional lock on the tmp handle.
     * We need to null out the tmp handle's lock so that it
     * doesn't create problems for us in the close path.
     */
    lock_init(&tmpdbp->handle_lock);

    /* Commit the child. */
    child_txnid = txn->txnid;
    parent = txn->parent;
    ret = __txn_commit(txn, 0);
    txn = NULL;

    /*
     * If the new name is available because it was previously renamed
     * remove it from the remove list.
     */
    if (f_isset(tmpdbp->flags, DB_AM_IN_RENAME))
        __txn_remrem(env, parent, realnew);

    /* Now log the child information in the parent. */
    memset(&fiddbt, 0, sizeof(fiddbt));
    fiddbt.data = dbp->fileid;
    fiddbt.size = DB_FILE_ID_LEN;
    memset(&tmpdbt, 0, sizeof(fiddbt));
    tmpdbt.data = tmpdbp->fileid;
    tmpdbt.size = DB_FILE_ID_LEN;
    dbt_init(&namedbt, old, strlen(old) + 1);
    if ((t_ret = __fop_file_remove_log(env, parent, &lsn, dflags, &fiddbt, &tmpdbt, &namedbt,
                                       (uint32_t)DB_APP_DATA, child_txnid)) != 0 &&
        ret == 0)
        ret = t_ret;

    /* This is a delayed delete of the dummy file. */
    ret = __db_appname(env, DB_APP_DATA, old, &dbp->dirname, &realold);
    if (ret != 0)
        goto err;

    if ((ret = __txn_remevent(env, parent, realold, NULL, 0)) != 0)
        goto err;

err:
    if (txn != NULL) /* Ret must already be set, so void abort. */
        (void)__txn_abort(txn);

    (void)__ENV_LPUT(env, elock);

    if (fhp != NULL && (t_ret = __os_closehandle(env, fhp)) != 0 && ret == 0)
        ret = t_ret;

    if (realnew != NULL)
        free(realnew);
    if (realold != NULL)
        free(realold);
    return ret;
}

static int __fop_inmem_swap(struct db *olddbp, struct db *backdbp, DB_TXN *txn, const char *old,
                            const char *new, const char *back, DB_LOCKER *locker)
{
    struct db *tmpdbp;
    struct db_dbt fid_dbt, n1_dbt, n2_dbt;
    struct db_lock elock;
    struct db_lsn lsn;
    int ret, t_ret;

    struct __env *env = olddbp->env;
    DB_TXN *parent = txn->parent;
retry:
    lock_init(&elock);
    ret = __db_create_internal(&tmpdbp, env, 0);
    if (ret != 0)
        return ret;
    MAKE_INMEM(tmpdbp);

    GET_ENVLOCK(env, locker, &elock);
    ret = __env_mpool(tmpdbp, new, 0);
    if (ret == 0) {
        /*
         * It is possible that the only reason this database exists is
         * because we've done a previous rename of it and we have
         * left a placeholder here.  We need to check for that case
         * and allow this rename to succeed if that's the case.
         */

        if ((ret = __fop_inmem_read_meta(tmpdbp, txn, new, 0, DB_CHK_META)) != 0) {
            ret = EEXIST;
            goto err;
        }

        /*
         * Now, try to acquire the handle lock.  If it's from our txn,
         * then we'll get the lock.  If it's not, then someone else has
         * it locked.  See the comments in __fop_ondisk_swap for
         * details.
         */
        if ((ret = __fop_lock_handle(env, tmpdbp, locker, DB_LOCK_READ, NULL, DB_LOCK_NOWAIT)) !=
            0) {
            /*
             * Someone holds a writelock.  Try for the WRITELOCK
             * and after we get it, retry.
             */
            ret = __fop_lock_handle(env, tmpdbp, locker, DB_LOCK_WRITE, &elock, 0);
            if (ret != 0)
                goto err;

            /* We have the write lock; release it and start over. */
            (void)__lock_put(env, &tmpdbp->handle_lock);
            (void)__db_close(tmpdbp, NULL, DB_NOSYNC);
            (void)__ENV_LPUT(env, elock);
            goto retry;
        } else {
            (void)__lock_put(env, &tmpdbp->handle_lock);
            if (!f_isset(tmpdbp->flags, DB_AM_IN_RENAME))
                ret = EEXIST;
        }
        if (ret != 0)
            goto err;
    }

    /* Log the renames. */
    if (env_logging_on(env)
#ifndef DEBUG_WOP
        && txn != NULL
#endif
    ) {
        /* Rename old to new. */
        dbt_init(&fid_dbt, olddbp->fileid, DB_FILE_ID_LEN);
        dbt_init(&n1_dbt, old, strlen(old) + 1);
        dbt_init(&n2_dbt, new, strlen(new) + 1);
        ret = __crdel_inmem_rename_log(env, txn, &lsn, 0, &n1_dbt, &n2_dbt, &fid_dbt);
        if (ret != 0)
            goto err;

        /* Rename back to old */
        fid_dbt.data = backdbp->fileid;
        dbt_set(&n2_dbt, back, strlen(back) + 1);
        ret = __crdel_inmem_rename_log(env, txn, &lsn, 0, &n2_dbt, &n1_dbt, &fid_dbt);
        if (ret != 0)
            goto err;
    }

    /*
     * While we have the namespace locked, do the renames and then
     * swap for the handle lock.   If we ran into a file in the midst
     * of rename, then we need to delete it first, else nameop is
     * going to consider it an error.
     */
    if (f_isset(tmpdbp->flags, DB_AM_IN_RENAME)) {
        if ((ret = __memp_nameop(env, tmpdbp->fileid, NULL, new, NULL, 1)) != 0)
            goto err;
        __txn_remrem(env, parent, new);
    }

    ret = __memp_nameop(env, olddbp->fileid, new, old, new, 1);
    if (ret != 0)
        goto err;
    ret = __memp_nameop(env, backdbp->fileid, old, back, old, 1);
    if (ret != 0)
        goto err;

    ret = __fop_lock_handle(env, tmpdbp, locker, DB_LOCK_WRITE, &elock, 0);
    if (ret != 0)
        goto err;

    /*
     * We just acquired a transactional lock on the tmp handle.
     * We need to null out the tmp handle's lock so that it
     * doesn't create problems for us in the close path.
     */
    lock_init(&tmpdbp->handle_lock);

    DB_ASSERT(env, txn != NULL);

    /* Commit the child. */
    ret = __txn_commit(txn, 0);
    txn = NULL;

    ret = __db_inmem_remove(backdbp, parent, old);
    if (ret != 0)
        goto err;

err:
    (void)__ENV_LPUT(env, elock);

    if (txn != NULL)
        (void)__txn_abort(txn);

    if ((t_ret = __db_close(tmpdbp, NULL, 0)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}
