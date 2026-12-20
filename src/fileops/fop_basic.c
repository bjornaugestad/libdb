#include "dbinc/db_lsn.h"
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
#include "dbinc/db_dbt.h"
#include "dbinc/db_page.h"
#include "dbinc/fop.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"
#include "dbinc/db_am.h"

/*
 * The transactional guarantees Berkeley struct db provides for file
 * system level operations (database physical file create, delete,
 * rename) are based on our understanding of current file system
 * semantics; a system that does not provide these semantics and
 * guarantees could be in danger.
 *
 * First, as in standard database changes, fsync and fdatasync must
 * work: when applied to the log file, the records written into the
 * log must be transferred to stable storage.
 *
 * Second, it must not be possible for the log file to be removed
 * without previous file system level operations being flushed to
 * stable storage.  Berkeley struct db applications write log records
 * describing file system operations into the log, then perform the
 * file system operation, then commit the enclosing transaction
 * (which flushes the log file to stable storage).  Subsequently,
 * a database environment checkpoint may make it possible for the
 * application to remove the log file containing the record of the
 * file system operation.  struct db's transactional guarantees for file
 * system operations require the log file removal not succeed until
 * all previous filesystem operations have been flushed to stable
 * storage.  In other words, the flush of the log file, or the
 * removal of the log file, must block until all previous
 * filesystem operations have been flushed to stable storage.  This
 * semantic is not, as far as we know, required by any existing
 * standards document, but we have never seen a filesystem where
 * it does not apply.
 */

/*
 * Create a (transactionally protected) file system object.  This is used
 * to create struct db files now, potentially blobs, queue extents and anything
 * else you wish to store in a file system object.
 */
int __fop_create(struct __env *env, DB_TXN *txn, DB_FH **fhpp, const char *name, const char **dirp,
    APPNAME appname, int mode, uint32_t flags)
{
    struct db_dbt data, dirdata;
    struct db_lsn lsn;
    int ret;

    char *real_name = NULL;
    DB_FH *fhp = NULL;

    ret = __db_appname(env, appname, name, dirp, &real_name);
    if (ret != 0)
        return ret;

    if (mode == 0)
        mode = DB_MODE_600;

    if (DBENV_LOGGING(env)
#if !defined(DEBUG_WOP)
        && txn != NULL
#endif
    ) {
        dbt_init(&data, name, strlen(name) + 1);
        if (dirp != NULL && *dirp != NULL)
            dbt_init(&dirdata, *dirp, strlen(*dirp) + 1);
        else
            memset(&dirdata, 0, sizeof(dirdata));
        if ((ret = __fop_create_log(env, txn, &lsn, flags | DB_FLUSH, &data, &dirdata,
                                    (uint32_t)appname, (uint32_t)mode)) != 0)
            goto err;
    }

    DB_ENV_TEST_RECOVERY(env, DB_TEST_POSTLOG, ret, name);

    if (fhpp == NULL)
        fhpp = &fhp;
    ret = __os_open(env, real_name, 0, DB_OSO_CREATE | DB_OSO_EXCL, mode, fhpp);

err:
    DB_TEST_RECOVERY_LABEL
    if (fhpp == &fhp && fhp != NULL)
        (void)__os_closehandle(env, fhp);
    if (real_name != NULL)
        free(real_name);
    return ret;
}

/*
 *	Remove a file system object.
 */
int __fop_remove(struct __env *env, DB_TXN *txn, uint8_t *fileid, const char *name, const char **dirp,
    APPNAME appname, uint32_t flags)
{
    struct db_dbt fdbt, ndbt;
    struct db_lsn lsn;
    int ret;

    char *real_name = NULL;

    ret = __db_appname(env, appname, name, dirp, &real_name);
    if (ret != 0)
        goto err;

    if (!txn_is_real(txn)) {
        if (fileid != NULL && (ret = __memp_nameop(env, fileid, NULL, real_name, NULL, 0)) != 0)
            goto err;
    } else {
        if (DBENV_LOGGING(env)
#if !defined(DEBUG_WOP)
            && txn != NULL
#endif
        ) {
            memset(&fdbt, 0, sizeof(ndbt));
            fdbt.data = fileid;
            fdbt.size = fileid == NULL ? 0 : DB_FILE_ID_LEN;
            dbt_init(&ndbt, name, strlen(name) + 1);
            ret = __fop_remove_log(env, txn, &lsn, flags, &ndbt, &fdbt, (uint32_t)appname);
            if (ret !=
                0)
                goto err;
        }
        ret = __txn_remevent(env, txn, real_name, fileid, 0);
    }

err:
    if (real_name != NULL)
        free(real_name);
    return ret;
}

/*
 * Write "size" bytes from "buf" to file "name" beginning at offset "off."
 * If the file is open, supply a handle in fhp.  Istmp indicate if this is
 * an operation that needs to be undone in the face of failure (i.e., if
 * this is a write to a temporary file, we're simply going to remove the
 * file, so don't worry about undoing the write).
 *
 * Currently, we *only* use this with istmp true.  If we need more general
 * handling, then we'll have to zero out regions on abort (and possibly
 * log the before image of the data in the log record).
 */
int __fop_write(struct __env *env, DB_TXN *txn, const char *name, const char *dirname, APPNAME appname,
    DB_FH *fhp, uint32_t pgsize, db_pgno_t pageno, uint32_t off, void *buf, uint32_t size,
    uint32_t istmp, uint32_t flags)
{
    struct db_dbt data, namedbt, dirdbt;
    struct db_lsn lsn;
    size_t nbytes;
    int local_open, ret, t_ret;

    DB_ASSERT(env, istmp != 0);

    ret = local_open = 0;
    char *real_name = NULL;

    if (DBENV_LOGGING(env)
#if !defined(DEBUG_WOP)
        && txn != NULL
#endif
    ) {
        memset(&data, 0, sizeof(data));
        data.data = buf;
        data.size = size;
        dbt_init(&namedbt, name, strlen(name) + 1);
        if (dirname != NULL)
            dbt_init(&dirdbt, dirname, strlen(dirname) + 1);
        else
            memset(&dirdbt, 0, sizeof(dirdbt));
        ret = __fop_write_log(env, txn, &lsn, flags, &namedbt, &dirdbt, (uint32_t)appname,
                                   pgsize, pageno, off, &data, istmp);
        if (ret != 0)
            goto err;
    }

    if (fhp == NULL) {
        /* File isn't open; we need to reopen it. */
        ret = __db_appname(env, appname, name, &dirname, &real_name);
        if (ret != 0)
            return ret;

        ret = __os_open(env, real_name, 0, 0, 0, &fhp);
        if (ret != 0)
            goto err;
        local_open = 1;
    }

    /* Seek to offset. */
    ret = __os_seek(env, fhp, pageno, pgsize, off);
    if (ret != 0)
        goto err;

    /* Now do the write. */
    ret = __os_write(env, fhp, buf, size, &nbytes);
    if (ret != 0)
        goto err;

err:
    if (local_open && (t_ret = __os_closehandle(env, fhp)) != 0 && ret == 0)
        ret = t_ret;

    if (real_name != NULL)
        free(real_name);
    return ret;
}

/*
 *	Change a file's name.
 */
int __fop_rename(struct __env *env, DB_TXN *txn, const char *oldname, const char *newname, const char **dirp,
    uint8_t *fid, APPNAME appname, int with_undo, uint32_t flags)
{
    struct db_dbt fiddbt, dir, new, old;
    struct db_lsn lsn;
    int ret;
    char *n, *o;

    o = n = NULL;
    ret = __db_appname(env, appname, oldname, dirp, &o);
    if (ret != 0)
        goto err;
    ret = __db_appname(env, appname, newname, dirp, &n);
    if (ret != 0)
        goto err;

    if (DBENV_LOGGING(env)
#if !defined(DEBUG_WOP)
        && txn != NULL
#endif
    ) {
        dbt_init(&old, oldname, strlen(oldname) + 1);
        dbt_init(&new, newname, strlen(newname) + 1);
        if (dirp != NULL && *dirp != NULL)
            dbt_init(&dir, *dirp, strlen(*dirp) + 1);
        else
            memset(&dir, 0, sizeof(dir));
        memset(&fiddbt, 0, sizeof(fiddbt));
        fiddbt.data = fid;
        fiddbt.size = DB_FILE_ID_LEN;
        if (with_undo)
            ret = __fop_rename_log(env, txn, &lsn, flags | DB_FLUSH, &old, &new, &dir, &fiddbt,
                                   (uint32_t)appname);
        else
            ret = __fop_rename_noundo_log(env, txn, &lsn, flags | DB_FLUSH, &old, &new, &dir,
                                          &fiddbt, (uint32_t)appname);
        if (ret != 0)
            goto err;
    }

    ret = __memp_nameop(env, fid, newname, o, n, 0);

err:
    if (o != NULL)
        free(o);
    if (n != NULL)
        free(n);
    return ret;
}
