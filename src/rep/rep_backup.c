#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_log_cursor.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/fop.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"

/*
 * Context information needed for buffer management during the building of a
 * list of database files present in the environment.  When fully built, the
 * buffer is in the form of an UPDATE message: a (marshaled) update_args,
 * followed by some number of (marshaled) fileinfo_args.
 *
 * Note that the fileinfo for the first file in the list always appears at
 * (constant) offset __REP_UPDATE_SIZE in the buffer.
 */
typedef struct {
    uint8_t *buf;     /* Buffer base address. */
    uint32_t size;     /* Total allocated buffer size. */
    uint8_t *fillptr; /* Pointer to first unused space. */
    uint32_t count;    /* Number of entries currently in list. */
    uint32_t version;  /* Rep version of marshaled format. */
} FILE_LIST_CTX;
#define FIRST_FILE_PTR(buf) ((buf) + __REP_UPDATE_SIZE)

/*
 * Function that performs any desired processing on a single file, as part of
 * the traversal of a list of database files, such as with internal init.
 */
typedef int(FILE_WALK_FN)(struct __env *, __rep_fileinfo_args *, void *);

static FILE_WALK_FN __rep_check_uid;
static int __rep_clean_interrupted(struct __env *);
static FILE_WALK_FN __rep_cleanup_nimdbs;
static int __rep_filedone __P((struct __env *, DB_THREAD_INFO *ip, int, REP *, __rep_fileinfo_args *,
                               uint32_t));
static int __rep_find_dbs(struct __env *, FILE_LIST_CTX *);
static FILE_WALK_FN __rep_find_inmem;
static int __rep_get_fileinfo __P((struct __env *, const char *, const char *, __rep_fileinfo_args *,
                                   uint8_t *));
static int __rep_get_file_list __P((struct __env *, DB_FH *, uint32_t, uint32_t *, struct db_dbt *));
static int __rep_is_replicated_db(const char *, const char *);
static int __rep_log_setup __P((struct __env *, REP *, uint32_t, uint32_t, struct db_lsn *));
static int __rep_mpf_open __P((struct __env *, DB_MPOOLFILE **, __rep_fileinfo_args *, uint32_t));
static int __rep_nextfile(struct __env *, int, REP *);
static int __rep_page_gap __P((struct __env *, REP *, __rep_fileinfo_args *, uint32_t));
static int __rep_page_sendpages __P((struct __env *, DB_THREAD_INFO *, int, __rep_control_args *,
                                     __rep_fileinfo_args *, DB_MPOOLFILE *, struct db *));
static int __rep_queue_filedone __P((struct __env *, DB_THREAD_INFO *, REP *, __rep_fileinfo_args *));
static int __rep_remove_all(struct __env *, uint32_t, struct db_dbt *);
static FILE_WALK_FN __rep_remove_by_list;
static int __rep_remove_by_prefix __P((struct __env *, const char *, const char *, size_t, APPNAME));
static FILE_WALK_FN __rep_remove_file;
static int __rep_remove_logs(struct __env *);
static int __rep_remove_nimdbs(struct __env *);
static int __rep_rollback(struct __env *, struct db_lsn *);
static int __rep_unlink_by_list __P((struct __env *, uint32_t, uint8_t *, uint32_t, uint32_t));
static FILE_WALK_FN __rep_unlink_file;
static int __rep_walk_filelist __P((struct __env *, uint32_t, uint8_t *, uint32_t, uint32_t, FILE_WALK_FN *,
                                    void *));
static int __rep_walk_dir __P((struct __env *, const char *, const char *, FILE_LIST_CTX *));
static int __rep_write_page __P((struct __env *, DB_THREAD_INFO *, REP *, __rep_fileinfo_args *));

/*
 * __rep_update_req -
 *	Process an update_req and send the file information to clients.
 */
int __rep_update_req(struct __env *env, __rep_control_args *rp)
{
    struct db_dbt updbt, vdbt;
    struct db_lsn lsn;
    __rep_update_args u_args;
    FILE_LIST_CTX context;
    size_t updlen;
    uint32_t flag, version;
    int ret, t_ret;

    /*
     * Start by allocating 1Meg, which ought to be plenty enough to describe
     * all databases in the environment.  (If it's not, __rep_walk_dir can
     * grow the size.)
     *
     * The data we send looks like this:
     *	__rep_update_args
     *	__rep_fileinfo_args
     *	__rep_fileinfo_args
     *	...
     */
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    REP_SYSTEM_LOCK(env);
    if (f_isset(rep->rep_flags, REP_F_INUPDREQ)) {
        REP_SYSTEM_UNLOCK(env);
        return 0;
    }
    f_atomic_set(&rep->rep_flags, REP_F_INUPDREQ);
    REP_SYSTEM_UNLOCK(env);

    DB_LOG *dblp = env->env_lg_handle;
    struct db_log_cursor *logc = NULL;
    context.buf = calloc(1, MEGABYTE);
    ret = 0;
    if (context.buf == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(MEGABYTE));
        goto err_noalloc;
    }
    context.size = MEGABYTE;
    context.count = 0;
    context.version = rp->rep_version;

    /* Reserve space for the update_args, and fill in file info. */
    context.fillptr = FIRST_FILE_PTR(context.buf);
    ret = __rep_find_dbs(env, &context);
    if (ret != 0)
        goto err;

    /*
     * Now get our first LSN.  We send the lsn of the first
     * non-archivable log file.
     */
    flag = DB_SET;
    ret = __log_get_stable_lsn(env, &lsn, 0);
    if (ret != 0) {
        if (ret != DB_NOTFOUND)
            goto err;
        /*
         * If ret is DB_NOTFOUND then there is no checkpoint
         * in this log, that is okay, just start at the beginning.
         */
        ret = 0;
        flag = DB_FIRST;
    }

    /*
     * Now get the version number of the log file of that LSN.
     */
    ret = __log_cursor(env, &logc);
    if (ret != 0)
        goto err;

    memset(&vdbt, 0, sizeof(vdbt));
    /*
     * Set our log cursor on the LSN we are sending.  Or
     * to the first LSN if we have no stable LSN.
     */
    ret = __logc_get(logc, &lsn, &vdbt, flag);
    if (ret != 0) {
        /*
         * We could be racing a fresh master starting up.  If we
         * have no log records, assume an initial LSN and current
         * log version.
         */
        if (ret != DB_NOTFOUND)
            goto err;
        lsn_set_init(&lsn);
        version = DB_LOGVERSION;
    } else {
        ret = __logc_version(logc, &version);
        if (ret != 0)
            goto err;
    }
    /*
     * Package up the update information.
     */
    u_args.first_lsn = lsn;
    u_args.first_vers = version;
    u_args.num_files = context.count;
    if ((ret = __rep_update_marshal(env, rp->rep_version, &u_args, context.buf, __REP_UPDATE_SIZE,
                                    &updlen)) != 0)
        goto err;
    DB_ASSERT(env, updlen == __REP_UPDATE_SIZE);

    /*
     * We have all the file information now.  Send it.
     */
    dbt_init(&updbt, context.buf, context.fillptr - context.buf);

    LOG_SYSTEM_LOCK(env);
    lsn = ((LOG *)dblp->reginfo.primary)->lsn;
    LOG_SYSTEM_UNLOCK(env);
    (void)__rep_send_message(env, DB_EID_BROADCAST, REP_UPDATE, &lsn, &updbt, 0, 0);

err:
    free(context.buf);
err_noalloc:
    if (logc != NULL && (t_ret = __logc_close(logc)) != 0 && ret == 0)
        ret = t_ret;
    REP_SYSTEM_LOCK(env);
    f_atomic_clear(&rep->rep_flags, REP_F_INUPDREQ);
    REP_SYSTEM_UNLOCK(env);
    return ret;
}

/*
 * __rep_find_dbs -
 *	Walk through all the named files/databases including those in the
 *	environment or data_dirs and those that in named and in-memory.  We
 *	need to	open them, gather the necessary information and then close
 *	them.
 *
 * May be called either while holding REP_SYSTEM_LOCK or without.
 */
static int __rep_find_dbs(struct __env *env, FILE_LIST_CTX *context)
{
    char **ddir, *real_dir;

    DB_ENV *dbenv = env->env_dbenv;
    int ret = 0;
    real_dir = NULL;

    /*
     * If we have a data directory, walk it get a list of the
     * replicated user databases.  If the application has a metadata_dir,
     * this will also find any persistent internal system databases.
     */
    if (dbenv->db_data_dir != NULL) {
        for (ddir = dbenv->db_data_dir; *ddir != NULL; ++ddir) {
            if ((ret = __db_appname(env, DB_APP_NONE, *ddir, NULL, &real_dir)) != 0)
                break;
            ret = __rep_walk_dir(env, real_dir, *ddir, context);
            if (ret != 0)
                break;
            free(real_dir);
            real_dir = NULL;
        }
    }
    /*
     * Walk the environment directory.  If the application doesn't
     * have a metadata_dir, this will return persistent internal system
     * databases.  If the application doesn't have a separate data
     * directory, this will also return all user databases.
     */
    if (ret == 0)
        ret = __rep_walk_dir(env, env->env_db_home, NULL, context);

    /* Now, collect any in-memory named databases. */
    if (ret == 0)
        ret = __rep_walk_dir(env, NULL, NULL, context);

    if (real_dir != NULL)
        free(real_dir);
    return ret;
}

/*
 * This is the routine that walks a directory and fills in the structures
 * that we use to generate messages to the client telling it what
 * files are available.  If the directory name is NULL, then we should
 * walk the list of in-memory named files.
 */
static int __rep_walk_dir(struct __env *env, const char *dir, const char *datadir, FILE_LIST_CTX *context)
{
    __rep_fileinfo_args tmpfp;
    size_t avail, len;
    int cnt, first_file, i, ret;
    uint8_t uid[DB_FILE_ID_LEN];
    char *file, **names, *subdb;

    if (dir == NULL) {
        VPRINT(env, (env, DB_VERB_REP_SYNC, "Walk_dir: Getting info for in-memory named files"));
        ret = __memp_inmemlist(env, &names, &cnt);
        if (ret != 0)
            return ret;
    } else {
        VPRINT(env, (env, DB_VERB_REP_SYNC, "Walk_dir: Getting info for datadir %s, dir: %s",
                     datadir == NULL ? "NULL" : datadir, dir));
        ret = __os_dirlist(env, dir, 0, &names, &cnt);
        if (ret != 0)
            return ret;
    }
    VPRINT(env, (env, DB_VERB_REP_SYNC, "Walk_dir: Dir %s has %d files",
                 (dir == NULL) ? "INMEM" : dir, cnt));
    first_file = 1;
    for (i = 0; i < cnt; i++) {
        VPRINT(env, (env, DB_VERB_REP_SYNC, "Walk_dir: File %d name: %s", i, names[i]));
        if (!__rep_is_replicated_db(names[i], dir))
            continue;

        /* We found a file to process. */
        if (dir == NULL) {
            file = NULL;
            subdb = names[i];
        } else {
            file = names[i];
            subdb = NULL;
        }
        ret = __rep_get_fileinfo(env, file, subdb, &tmpfp, uid);
        if (ret != 0) {
            /*
             * If we find a file that isn't a database, skip it.
             */
            RPRINT(env, (env, DB_VERB_REP_SYNC, "Walk_dir: File %d %s: returned error %s", i,
                         names[i], db_strerror(ret)));
            ret = 0;
            continue;
        }
        RPRINT(env, (env, DB_VERB_REP_SYNC, "Walk_dir: File %s at 0x%lx: pgsize %lu, max_pgno %lu",
                     names[i], P_TO_ULONG(context->fillptr), (unsigned long)tmpfp.pgsize,
                     (unsigned long)tmpfp.max_pgno));

        /*
         * On the first time through the loop, check to see if the file
         * we're about to add is already on the list.  If it is, it must
         * have been added in a previous call, and that means the
         * directory we're currently scanning has already been scanned
         * before.  (This can happen if the user called
         * env->set_data_dir() more than once for the same directory.)
         * If that's the case, we're done: not only is it a waste of
         * time to scan the same directory again, but doing so would
         * result in the same files appearing in the list more than
         * once.
         */
        if (first_file && dir != NULL &&
            (ret = __rep_walk_filelist(env, context->version, FIRST_FILE_PTR(context->buf),
                                       context->size, context->count, __rep_check_uid, uid)) != 0) {
            if (ret == DB_KEYEXIST)
                ret = 0;
            goto err;
        }
        first_file = 0;

        /*
         * Finally we know that this file is a suitable database file
         * that we haven't yet included on our list.
         */
        tmpfp.filenum = context->count++;

        if (datadir != NULL)
            dbt_set(&tmpfp.dir, datadir, strlen(datadir) + 1);
        else {
            dbt_set(&tmpfp.dir, NULL, 0);
        }
        dbt_set(&tmpfp.info, names[i], strlen(names[i]) + 1);
        dbt_set(&tmpfp.uid, uid, DB_FILE_ID_LEN);
retry:
        avail = (size_t)(&context->buf[context->size] - context->fillptr);
        if (context->version < DB_REPVERSION_53)
            /*
             * It is safe to cast to the old struct
             * because the first part of the current
             * struct matches the old struct.
             */
            ret = __rep_fileinfo_v6_marshal(env, context->version, (__rep_fileinfo_v6_args *)&tmpfp,
                                            context->fillptr, avail, &len);
        else
            ret = __rep_fileinfo_marshal(env, context->version, &tmpfp, context->fillptr, avail,
                                         &len);
        if (ret == ENOMEM) {
            /*
             * Here, 'len' is the total space in use in the buffer.
             */
            len = (size_t)(context->fillptr - context->buf);
            context->size *= 2;

            ret = __os_realloc(env, context->size, &context->buf);
            if (ret != 0)
                goto err;
            context->fillptr = context->buf + len;

            /*
             * Now that we've reallocated the space, try to
             * store it again.
             */
            goto retry;
        }
        /*
         * Here, 'len' (still) holds the length of the marshaled
         * information about the current file (as filled in by the last
         * call to  __rep_fileinfo_marshal()).
         */
        context->fillptr += len;
    }
err:
    __os_dirfree(names, cnt);
    return ret;
}

/*
 * Returns a boolean to indicate whether a file/database with the given name
 * should be included in internal init.
 */
static int __rep_is_replicated_db(const char *name, const char *dir)
{
    if (strcmp(name, "DB_CONFIG") == 0 || strcmp(name, "pragma") == 0)
        return 0;
    if (IS_LOG_FILE(name))
        return 0;

    /*
     * Remaining things that don't have a "__db" prefix are eligible.
     */
    if (!IS_DB_FILE(name))
        return 1;

    /* Here, we know we have a "__db" name. */
    if (name[sizeof(DB_REGION_PREFIX) - 1] == 'p')
        return 1; /* Partition files are eligible. */

    /*
     * Replicated system databases are eligible.  When on disk, both DBs are
     * sub-databases of a single database file.
     */
    if (dir == NULL) {
        if (strcmp(name, REPMEMBERSHIP) == 0 || strcmp(name, REPLSNHIST) == 0)
            return 1;
    } else {
        if (IS_REP_FILE(name))
            return 1;
    }

    /* Some other "__db" named file. */
    return 0;
}

/*
 * Check whether the given uid is already present in the list of files being
 * built in the context buffer.  A return of DB_KEYEXIST means it is.
 */
static int __rep_check_uid(struct __env *env, __rep_fileinfo_args *rfp, void *uid)
{

    int ret = 0;
    if (memcmp(rfp->uid.data, uid, DB_FILE_ID_LEN) == 0) {
        VPRINT(env, (env, DB_VERB_REP_SYNC, "Check_uid: Found matching file."));
        ret = DB_KEYEXIST;
    }
    return ret;
}

static int __rep_get_fileinfo(struct __env *env, const char *file, const char *subdb,
    __rep_fileinfo_args *rfp, uint8_t *uid)
{
    DB_THREAD_INFO *ip;
    int lorder, ret, t_ret;

    struct db *dbp = NULL;
    DBC *dbc = NULL;
    PAGE *pagep = NULL;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    ret = __db_create_internal(&dbp, env, 0);
    if (ret != 0)
        goto err;
    /*
     * Use DB_AM_RECOVER to prevent getting locks, otherwise exclusive
     * database handles would block the master from handling UPDATE_REQ.
     */
    f_set(&dbp->flags, DB_AM_RECOVER);
    if ((ret = __db_open(dbp, ip, NULL, file, subdb, DB_UNKNOWN,
                         DB_RDONLY | (env_isset_flags(env, ENV_THREAD) ? DB_THREAD : 0), 0,
                         PGNO_BASE_MD)) != 0)
        goto err;

    if ((ret = __db_cursor(dbp, ip, NULL, &dbc, 0)) != 0)
        goto err;
    ret = __memp_fget(dbp->mpf, &dbp->meta_pgno, ip, dbc->txn, 0, &pagep);
    if (ret != 0)
        goto err;
    /*
     * We have the meta page.  Set up our information.
     */
    DBMETA *dbmeta = (DBMETA *)pagep;
    rfp->pgno = 0;
    /*
     * Queue is a special-case.  We need to set max_pgno to 0 so that
     * the client can compute the pages from the meta-data.
     */
    if (dbp->type == DB_QUEUE)
        rfp->max_pgno = 0;
    else
        rfp->max_pgno = dbmeta->last_pgno;
    rfp->pgsize = dbp->pgsize;
    memcpy(uid, dbp->fileid, DB_FILE_ID_LEN);
    rfp->type = (uint32_t)dbp->type;
    rfp->db_flags = dbp->flags;
    rfp->finfo_flags = 0;
    /*
     * Send the lorder of this database.
     */
    (void)__db_get_lorder(dbp, &lorder);
    if (lorder == 1234)
        fld_set(&(rfp->finfo_flags), REPINFO_DB_LITTLEENDIAN);
    else
        fld_clear(&(rfp->finfo_flags), REPINFO_DB_LITTLEENDIAN);

    ret = __memp_fput(dbp->mpf, ip, pagep, dbc->priority);
    pagep = NULL;
    if (ret != 0)
        goto err;
err:
    /*
     * Check status of pagep in case any new error paths out leave
     * a valid page.  All current paths out have pagep NULL.
     */
    DB_ASSERT(env, pagep == NULL);
    if (dbc != NULL && (t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;
    if (dbp != NULL && (t_ret = __db_close(dbp, NULL, 0)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

/*
 *	Process a page_req and send the page information to the client.
 */
int __rep_page_req(struct __env *env, DB_THREAD_INFO *ip, int eid, __rep_control_args *rp, struct db_dbt *rec)
{
    __rep_fileinfo_args *msgfp, msgf;
    __rep_fileinfo_v6_args *msgfpv6;
    DB_MPOOLFILE *mpf;
    int ret, t_ret;
    uint8_t *next;
    void *msgfree;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    if (rp->rep_version < DB_REPVERSION_53) {
        /*
         * Build a current struct by copying in the older
         * version struct and then setting up the data_dir.
         * This is safe because all old fields are in the
         * same location in the current struct.
         */
        ret = __rep_fileinfo_v6_unmarshal(env, rp->rep_version, &msgfpv6, rec->data, rec->size,
                                               &next);
        if (ret != 0)
            return ret;
        memcpy(&msgf, msgfpv6, sizeof(__rep_fileinfo_v6_args));
        msgf.dir.data = NULL;
        msgf.dir.size = 0;
        msgfp = &msgf;
        msgfree = msgfpv6;
    } else {
        ret = __rep_fileinfo_unmarshal(env, rp->rep_version, &msgfp, rec->data, rec->size,
                                            &next);
        if (ret != 0)
            return ret;
        msgfree = msgfp;
    }

    DB_TEST_SET(env->test_abort, DB_TEST_NO_PAGES);
    RPRINT(env, (env, DB_VERB_REP_SYNC, "page_req: file %d page %lu to %lu", msgfp->filenum,
                 (unsigned long)msgfp->pgno, (unsigned long)msgfp->max_pgno));

    /*
     * We need to open the file and then send its pages.
     * If we cannot open the file, we send REP_FILE_FAIL.
     */
    VPRINT(env, (env, DB_VERB_REP_SYNC, "page_req: Open %d via mpf_open", msgfp->filenum));
    ret = __rep_mpf_open(env, &mpf, msgfp, 0);
    if (ret != 0) {
        RPRINT(env, (env, DB_VERB_REP_SYNC, "page_req: Open %d failed", msgfp->filenum));
        if (f_isset(rep->rep_flags, REP_F_MASTER))
            (void)__rep_send_message(env, eid, REP_FILE_FAIL, NULL, rec, 0, 0);
        else
            ret = DB_NOTFOUND;
        goto err;
    }

    ret = __rep_page_sendpages(env, ip, eid, rp, msgfp, mpf, NULL);
    t_ret = __memp_fclose(mpf, 0);
    if (ret == 0 && t_ret != 0)
        ret = t_ret;
err:
    DB_TEST_RECOVERY_LABEL
    free(msgfree);
    return ret;
}

static int __rep_page_sendpages(struct __env *env, DB_THREAD_INFO *ip, int eid, __rep_control_args *rp,
    __rep_fileinfo_args *msgfp, DB_MPOOLFILE *mpf, struct db *dbp)
{
    struct db_dbt msgdbt;
    struct db_lsn lsn;
    PAGE *pagep;
    REP_BULK bulk;
    REP_THROTTLE repth;
    db_pgno_t p;
    uintptr_t bulkoff;
    size_t len, msgsz;
    uint32_t bulkflags, use_bulk;
    int opened, ret, t_ret;

    DB_LOG *dblp = env->env_lg_handle;
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    opened = 0;
    t_ret = 0;
    struct db *qdbp = NULL;
    DBC *qdbc = NULL;
    uint8_t *buf = NULL;
    bulk.addr = NULL;
    use_bulk = fld_isset(rep->rep_config, REP_C_BULK);
    if (msgfp->type == (uint32_t)DB_QUEUE) {
        if (dbp == NULL) {
            ret = __db_create_internal(&qdbp, env, 0);
            if (ret != 0)
                goto err;
            /*
             * We need to check whether this is in-memory so that
             * we pass the name correctly as either the file or
             * the database name.
             */
            if ((ret = __db_open(qdbp, ip, NULL,
                                 fld_isset(msgfp->db_flags, DB_AM_INMEM) ? NULL : msgfp->info.data,
                                 fld_isset(msgfp->db_flags, DB_AM_INMEM) ? msgfp->info.data : NULL,
                                 DB_UNKNOWN, DB_RDONLY | (env_isset_flags(env, ENV_THREAD) ? DB_THREAD : 0),
                                 0, PGNO_BASE_MD)) != 0)
                goto err;
            opened = 1;
        } else
            qdbp = dbp;
        if ((ret = __db_cursor(qdbp, ip, NULL, &qdbc, 0)) != 0)
            goto err;
    }
    msgsz = __REP_FILEINFO_SIZE + DB_FILE_ID_LEN + msgfp->pgsize + msgfp->dir.size;
    {
        size_t alloc_num = 1;
        size_t alloc_size = msgsz;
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
        goto err;
    memset(&msgdbt, 0, sizeof(msgdbt));
    VPRINT(env, (env, DB_VERB_REP_SYNC, "sendpages: file %d page %lu to %lu", msgfp->filenum,
                 (unsigned long)msgfp->pgno, (unsigned long)msgfp->max_pgno));
    memset(&repth, 0, sizeof(repth));
    /*
     * If we're doing bulk transfer, allocate a bulk buffer to put our
     * pages in.  We still need to initialize the throttle info
     * because if we encounter a page larger than our entire bulk
     * buffer, we need to send it as a singleton.
     *
     * Use a local var so that we don't need to worry if someone else
     * turns on/off bulk in the middle of our call here.
     */
    if (use_bulk &&
        (ret = __rep_bulk_alloc(env, &bulk, eid, &bulkoff, &bulkflags, REP_BULK_PAGE)) != 0)
        goto err;
    REP_SYSTEM_LOCK(env);
    repth.gbytes = rep->rep_gbytes;
    repth.bytes = rep->rep_bytes;
    repth.type = REP_PAGE;
    repth.data_dbt = &msgdbt;
    REP_SYSTEM_UNLOCK(env);

    for (p = msgfp->pgno; p <= msgfp->max_pgno; p++) {
        if (msgfp->type == (uint32_t)DB_QUEUE && p != 0) {
            /*
             * If queue returns ENOENT or if queue is not configured
             * convert it into PAGE_NOTFOUND.  Queue might return
             * ENOENT if an entire extent file does not exist in the
             * "middle" of the database.
             */
#ifdef HAVE_QUEUE
            if ((ret = __qam_fget(qdbc, &p, 0, &pagep)) == ENOENT)
#endif
                ret = DB_PAGE_NOTFOUND;
        } else
            ret = __memp_fget(mpf, &p, ip, NULL, 0, &pagep);
        msgfp->pgno = p;
        if (ret == DB_PAGE_NOTFOUND) {
            if (f_isset(rep->rep_flags, REP_F_MASTER)) {
                ret = 0;
                RPRINT(env, (env, DB_VERB_REP_SYNC, "sendpages: PAGE_FAIL on page %lu", (unsigned long)p));
                if (rp->rep_version < DB_REPVERSION_53)
                    /*
                     * It is safe to cast to the old struct
                     * because the first part of the current
                     * struct matches the old struct.
                     */
                    ret = __rep_fileinfo_v6_marshal(
                        env, rp->rep_version, (__rep_fileinfo_v6_args *)msgfp, buf, msgsz, &len);
                else
                    ret = __rep_fileinfo_marshal(env, rp->rep_version, msgfp, buf, msgsz, &len);
                if (ret != 0)
                    goto err;
                LOG_SYSTEM_LOCK(env);
                lsn = ((LOG *)dblp->reginfo.primary)->lsn;
                LOG_SYSTEM_UNLOCK(env);
                dbt_set(&msgdbt, buf, len);
                (void)__rep_send_message(env, eid, REP_PAGE_FAIL, &lsn, &msgdbt, 0, 0);
                continue;
            } else
                ret = DB_NOTFOUND;
            goto err;
        } else if (ret != 0)
            goto err;
        else
            dbt_set(&msgfp->info, pagep, msgfp->pgsize);
        len = 0;
        /*
         * Send along an indication of the byte order of this mpool
         * page.  Since mpool always keeps pages in the native byte
         * order of the local environment, this is simply my
         * environment's byte order.
         *
         * Since pages can be served from a variety of sites when using
         * client-to-client synchronization, the receiving client needs
         * to know the byte order of each page independently.
         */
        if (env_isset_flags(env, ENV_LITTLEENDIAN))
            fld_set(&(msgfp->finfo_flags), REPINFO_PG_LITTLEENDIAN);
        else
            fld_clear(&(msgfp->finfo_flags), REPINFO_PG_LITTLEENDIAN);
        RPRINT(env, (env, DB_VERB_REP_SYNC, "sendpages: %lu, page lsn [%lu][%lu]", (unsigned long)p,
                     (unsigned long)pagep->lsn.file, (unsigned long)pagep->lsn.offset));
        if (rp->rep_version < DB_REPVERSION_53)
            /*
             * It is safe to cast to the old struct
             * because the first part of the current
             * struct matches the old struct.
             */
            ret = __rep_fileinfo_v6_marshal(env, rp->rep_version, (__rep_fileinfo_v6_args *)msgfp,
                                            buf, msgsz, &len);
        else
            ret = __rep_fileinfo_marshal(env, rp->rep_version, msgfp, buf, msgsz, &len);
        if (msgfp->type != (uint32_t)DB_QUEUE || p == 0)
            t_ret = __memp_fput(mpf, ip, pagep, DB_PRIORITY_UNCHANGED);
#ifdef HAVE_QUEUE
        else
            /*
             * We don't need an #else for HAVE_QUEUE here because if
             * we're not compiled with queue, then we're guaranteed
             * to have set REP_PAGE_FAIL above.
             */
            t_ret = __qam_fput(qdbc, p, pagep, qdbp->priority);
#endif
        if (t_ret != 0 && ret == 0)
            ret = t_ret;
        if (ret != 0)
            goto err;

        DB_ASSERT(env, len <= msgsz);
        dbt_set(&msgdbt, buf, len);

        LOG_SYSTEM_LOCK(env);
        repth.lsn = ((LOG *)dblp->reginfo.primary)->lsn;
        LOG_SYSTEM_UNLOCK(env);
        /*
         * If we are configured for bulk, try to send this as a bulk
         * request.  If not configured, or it is too big for bulk
         * then just send normally.
         */
        if (use_bulk)
            ret = __rep_bulk_message(env, &bulk, &repth, &repth.lsn, &msgdbt, 0);
        if (!use_bulk || ret == DB_REP_BULKOVF)
            ret = __rep_send_throttle(env, eid, &repth, 0, 0);
        VPRINT(env, (env, DB_VERB_REP_SYNC, "sendpages: %lu, lsn [%lu][%lu]", (unsigned long)p,
                     (unsigned long)repth.lsn.file, (unsigned long)repth.lsn.offset));
        /*
         * If we have REP_PAGE_MORE we need to break this loop.
         * Otherwise, with REP_PAGE, we keep going.
         */
        if (repth.type == REP_PAGE_MORE || ret != 0) {
            /* Ignore send failure, except to break the loop. */
            if (ret == DB_REP_UNAVAIL)
                ret = 0;
            break;
        }
    }

err:
    /*
     * We're done, force out whatever remains in the bulk buffer and
     * free it.
     */
    if (use_bulk && bulk.addr != NULL && (t_ret = __rep_bulk_free(env, &bulk, 0)) != 0 &&
        ret == 0 && t_ret != DB_REP_UNAVAIL)
        ret = t_ret;
    if (qdbc != NULL && (t_ret = __dbc_close(qdbc)) != 0 && ret == 0)
        ret = t_ret;
    if (opened && (t_ret = __db_close(qdbp, NULL, DB_NOSYNC)) != 0 && ret == 0)
        ret = t_ret;
    if (buf != NULL)
        free(buf);
    return ret;
}

/*
 *	Process and setup with this file information.
 */
int __rep_update_setup(struct __env *env, int eid, __rep_control_args *rp, struct db_dbt *rec, time_t savetime,
    struct db_lsn *lsn)
{
    DB_THREAD_INFO *ip;
    __rep_update_args *rup;
    int clientdb_locked, *origbuf, ret;
    uint32_t count, size;
    uint8_t *end, *next;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    clientdb_locked = 0;
    ret = 0;

    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    struct db_lsn verify_lsn = lp->verify_lsn;
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;
    REP_SYSTEM_LOCK(env);
    if (rep->rep_sync_state != SYNC_UPDATE || IN_ELECTION(rep)) {
        REP_SYSTEM_UNLOCK(env);
        return 0;
    }
    rep->rep_sync_state = SYNC_OFF;

    ret = __rep_update_unmarshal(env, rp->rep_version, &rup, rec->data, rec->size, &next);
    if (ret !=
        0)
        return ret;
    DB_ASSERT(env, next == FIRST_FILE_PTR((uint8_t *)rec->data));

    /*
     * If we're doing an abbreviated internal init, it's because we found a
     * sync point but we needed to materialize any NIMDBs.  However, if we
     * now see that there are no NIMDBs we can just skip to verify_match,
     * just as we would have done if we had already loaded the NIMDBs.  In
     * other words, if there are no NIMDBs, then I can trivially say that
     * I've already loaded all of them!  The whole abbreviated internal init
     * turns out not to have been necessary after all.
     */
    if (f_isset(rep->rep_flags, REP_F_ABBREVIATED)) {
        count = rup->num_files;
        end = &((uint8_t *)rec->data)[rec->size];
        size = (uint32_t)(end - next);
        if ((ret = __rep_walk_filelist(env, rp->rep_version, next, size, count, __rep_find_inmem,
                                       NULL)) == 0) {
            /*
             * Not found: there are no NIMDBs on the list.  Revert
             * to VERIFY state, so that we can pick up where we left
             * off, except that from now on (i.e., future master
             * changes) we can skip checking for NIMDBs if we find a
             * sync point.
             */
            RPRINT(env, (env, DB_VERB_REP_SYNC, "UPDATE msg reveals no NIMDBs"));
            f_atomic_set(&rep->rep_flags, REP_F_NIMDBS_LOADED);
            rep->rep_sync_state = SYNC_VERIFY;
            f_atomic_clear(&rep->rep_flags, REP_F_ABBREVIATED);
            ret = __rep_notify_threads(env, AWAIT_NIMDB);

            REP_SYSTEM_UNLOCK(env);
            if (ret == 0 &&
                (ret = __rep_verify_match(env, &verify_lsn, savetime)) == DB_REP_WOULDROLLBACK)
                *lsn = verify_lsn;
            free(rup);
            return ret;
        } else if (ret != DB_KEYEXIST)
            goto err;
    }

    /*
     * We know we're the first to come in here due to the
     * SYNC_UPDATE state.
     */
    rep->rep_sync_state = SYNC_PAGE;
    /*
     * We should not ever be in internal init with a lease granted.
     */
    DB_ASSERT(env, !IS_USING_LEASES(env) || __rep_islease_granted(env) == 0);

    /*
     * We do not clear REP_LOCKOUT_* in this code.
     * We'll eventually call the normal __rep_verify_match recovery
     * code and that will clear all the flags and allow others to
     * proceed.  We lockout both the messages and API here.
     * We lockout messages briefly because we are about to reset
     * all our LSNs and we do not want another thread possibly
     * using/needing those.  We have to lockout the API for
     * the duration of internal init.
     */
    ret = __rep_lockout_msg(env, rep, 1);
    if (ret != 0)
        goto err;

    ret = __rep_lockout_api(env, rep);
    if (ret != 0)
        goto err;
    /*
     * We need to update the timestamp and kill any open handles
     * on this client.  The files are changing completely.
     */
    (void)time(&renv->rep_timestamp);

    REP_SYSTEM_UNLOCK(env);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    __os_gettime(env, &lp->rcvd_ts, CLOCK_MONOTONIC);
    lp->wait_ts = rep->rep_request_gap;
    lsn_set_zero(&lp->ready_lsn);
    lsn_set_zero(&lp->verify_lsn);
    lsn_set_zero(&lp->prev_ckp);
    lsn_set_zero(&lp->waiting_lsn);
    lsn_set_zero(&lp->max_wait_lsn);
    lsn_set_zero(&lp->max_perm_lsn);
    if (db_rep->rep_db == NULL)
        ret = __rep_client_dbinit(env, 0, REP_DB);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;
    if (ret != 0)
        goto err_nolock;

    /*
     * We need to empty out any old log records that might be in the
     * temp database.
     */
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    if ((ret = __db_truncate(db_rep->rep_db, ip, NULL, &count)) != 0)
        goto err_nolock;
    STAT_SET(env, rep, log_queued, rep->stat.st_log_queued, 0, &lp->ready_lsn);

    REP_SYSTEM_LOCK(env);
    if (f_isset(rep->rep_flags, REP_F_ABBREVIATED)) {
        /*
         * For an abbreviated internal init, the place from which we'll
         * want to request master's logs after (NIMDB) pages are loaded
         * is precisely the sync point we found during VERIFY.  We'll
         * roll back to there in a moment.
         *
         * We don't need first_vers, because it's only used with
         * __log_newfile, which only happens with non-ABBREVIATED
         * internal init.
         */
        rep->rep_first_lsn = verify_lsn;
    } else {
        /*
         * We will remove all logs we have so we need to request
         * from the master's beginning.
         */
        rep->rep_first_lsn = rup->first_lsn;
        rep->rep_first_vers = rup->first_vers;
    }
    rep->rep_last_lsn = rp->lsn;
    rep->rep_nfiles = rup->num_files;

    RPRINT(env, (env, DB_VERB_REP_SYNC, "Update setup for %d files.", rep->rep_nfiles));
    RPRINT(env, (env, DB_VERB_REP_SYNC, "Update setup:  First LSN [%lu][%lu].",
                 (unsigned long)rep->rep_first_lsn.file, (unsigned long)rep->rep_first_lsn.offset));
    RPRINT(env, (env, DB_VERB_REP_SYNC, "Update setup:  Last LSN [%lu][%lu]",
                 (unsigned long)rep->rep_last_lsn.file, (unsigned long)rep->rep_last_lsn.offset));

    if (rep->rep_nfiles > 0) {
        rep->rep_infoversion = rp->rep_version;
        rep->rep_originfolen = rep->rep_infolen = rec->size - __REP_UPDATE_SIZE;
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        ret = __env_alloc(infop, (size_t)rep->rep_infolen, &origbuf);
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
            return DB_RUNRECOVERY;
        if (ret != 0)
            goto err;
        else
            rep->rep_originfo_off = R_OFFSET(infop, origbuf);
        memcpy(R_ADDR(infop, rep->rep_originfo_off), FIRST_FILE_PTR((uint8_t *)rec->data),
               rep->rep_infolen);
    }

    /*
     * Clear the decks to make room for the logs and databases that we will
     * request as part of this internal init.  For a normal, full internal
     * init, that means all logs and databases.  For an abbreviated internal
     * init, it means only the NIMDBs, and only that portion of the log
     * after the sync point.
     */
    if (f_isset(rep->rep_flags, REP_F_ABBREVIATED)) {
        /*
         * Note that in order to pare the log back to the sync point, we
         * can't just crudely hack it off there.  We need to make sure
         * that pages in regular databases get rolled back to a state
         * consistent with that sync point.  So we have to do a real
         * recovery step.
         */
        RPRINT(env, (env, DB_VERB_REP_SYNC, "Will roll back for abbreviated internal init"));
        ret = __rep_rollback(env, &rep->rep_first_lsn);
        if (ret != 0) {
            if (ret == DB_REP_WOULDROLLBACK) {
                DB_ASSERT(env, log_compare(&rep->rep_first_lsn, &verify_lsn) == 0);
                *lsn = verify_lsn;
            }
            goto err;
        }
        ret = __rep_remove_nimdbs(env);
    } else
        ret = __rep_remove_all(env, rp->rep_version, rec);
    if (ret != 0)
        goto err;
    fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_MSG);

    REP_SYSTEM_UNLOCK(env);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    clientdb_locked = 1;
    REP_SYSTEM_LOCK(env);
    rep->rep_curfile = 0;
    ret = __rep_nextfile(env, eid, rep);
    if (ret != 0)
        goto err;

    if (0) {
err_nolock:
        REP_SYSTEM_LOCK(env);
    }

err: /*
     * If we get an error, we cannot leave ourselves in the RECOVER_PAGE
     * state because we have no file information.  That also means undo'ing
     * the rep_lockout.  We need to move back to the RECOVER_UPDATE stage.
     * In the non-error path, we will have already cleared LOCKOUT_MSG,
     * but it doesn't hurt to clear it again.
     */
    fld_clear(&(rep->rep_lockout_flags), REP_LOCKOUT_MSG);
    if (ret != 0) {
        if (rep->rep_originfo_off != INVALID_ROFF) {
            if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            __env_alloc_free(infop, R_ADDR(infop, rep->rep_originfo_off));
            if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
                return DB_RUNRECOVERY;
            rep->rep_originfo_off = INVALID_ROFF;
        }
        RPRINT(env, (env, DB_VERB_REP_SYNC, "Update_setup: Error: Clear PAGE, set UPDATE again. %s",
                     db_strerror(ret)));
        rep->rep_sync_state = SYNC_UPDATE;
        CLR_LOCKOUT_BDB(rep);
    }
    REP_SYSTEM_UNLOCK(env);
    if (clientdb_locked)
        do { if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0) return DB_RUNRECOVERY; } while (0);
    free(rup);
    return ret;
}

static int __rep_find_inmem(struct __env *env __attribute__((unused)), __rep_fileinfo_args *rfp,
    void *unused __attribute__((unused)))
{

    return (fld_isset(rfp->db_flags, DB_AM_INMEM) ? DB_KEYEXIST : 0);
}

/*
 * Removes any currently existing NIMDBs.  We do this at the beginning of
 * abbreviated internal init, when any existing NIMDBs should be intact, so
 * walk_dir should produce reliable results.
 */
static int __rep_remove_nimdbs(struct __env *env)
{
    FILE_LIST_CTX context;
    int ret;

    context.buf = calloc(1, MEGABYTE);
    ret = 0;
    if (context.buf == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(MEGABYTE));
        return ret;
    }
    context.size = MEGABYTE;
    context.count = 0;
    context.fillptr = context.buf;
    context.version = DB_REPVERSION;

    /* NB: "NULL" asks walk_dir to consider only in-memory DBs */
    if ((ret = __rep_walk_dir(env, NULL, NULL, &context)) != 0)
        goto out;

    ret = __rep_closefiles(env);
    if (ret != 0)
        goto out;

    ret = __rep_walk_filelist(env, context.version, context.buf, context.size, context.count,
                              __rep_remove_file, NULL);

out:
    free(context.buf);
    return ret;
}

/*
 * Removes all existing logs and databases, at the start of internal init.  But
 * before we do, write a list of the databases onto the init file, so that in
 * case we crash in the middle, we'll know how to resume when we restart.
 * Finally, also write into the init file the UPDATE message from the master (in
 * the "rec" struct db_dbt), which includes the (new) list of databases we intend to
 * request copies of (again, so that we know what to do if we crash in the
 * middle).
 *
 * For the sake of simplicity, these database lists are in the form of an UPDATE
 * message (since we already have the mechanisms in place), even though strictly
 * speaking that contains more information than we really need to store.
 *
 * !!! Must be called with the REP_SYSTEM_LOCK held.
 */
static int __rep_remove_all(struct __env *env, uint32_t msg_version, struct db_dbt *rec)
{
    FILE_LIST_CTX context;
    __rep_update_args u_args;
    DB_FH *fhp;
    DB_REP *db_rep;
#ifdef HAVE_REPLICATION_THREADS
    struct db_dbt dbt;
#endif
    REP *rep;
    size_t cnt, updlen;
    uint32_t bufsz, fvers, mvers, zero;
    int ret, t_ret;

    char *fname = NULL;
    fhp = NULL;
#ifdef HAVE_REPLICATION_THREADS
    dbt.data = NULL;
#endif
    db_rep = env->env_rep_handle;
    rep = db_rep->region;

    /*
     * 1. Get list of databases currently present at this client, which we
     *    intend to remove.
     */
    context.buf = calloc(1, MEGABYTE);
    ret = 0;
    if (context.buf == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(MEGABYTE));
        return ret;
    }
    context.size = MEGABYTE;
    context.count = 0;
    context.version = DB_REPVERSION;

    /* Reserve space for the marshaled update_args. */
    context.fillptr = FIRST_FILE_PTR(context.buf);

    ret = __rep_find_dbs(env, &context);
    if (ret != 0)
        goto out;
    lsn_set_zero(&u_args.first_lsn);
    u_args.first_vers = 0;
    u_args.num_files = context.count;
    if ((ret = __rep_update_marshal(env, DB_REPVERSION, &u_args, context.buf, __REP_UPDATE_SIZE,
                                    &updlen)) != 0)
        goto out;
    DB_ASSERT(env, updlen == __REP_UPDATE_SIZE);

    /*
     * 2. Before removing anything, safe-store the database list, so that in
     *    case we crash before we've removed them all, when we restart we
     *    can clean up what we were doing. Only write database list to
     *    file if not running in-memory replication.
     *
     * The original version of the file contains:
     * data1 size (4 bytes)
     * data1
     * data2 size (possibly) (4 bytes)
     * data2 (possibly)
     *
     * As of 4.7 the file has the following form:
     * 0 (4 bytes - to indicate a new style file)
     * file version (4 bytes)
     * data1 version (4 bytes)
     * data1 size (4 bytes)
     * data1
     * data2 version (possibly) (4 bytes)
     * data2 size (possibly) (4 bytes)
     * data2 (possibly)
     */
    if (!fld_isset(rep->rep_config, REP_C_INMEM)) {
        if ((ret = __db_appname(env, DB_APP_META, REP_INITNAME, NULL, &fname)) != 0)
            goto out;
        /* Sanity check that the write size fits into 32 bits. */
        DB_ASSERT(env, (size_t)(context.fillptr - context.buf) ==
                           (uint32_t)(context.fillptr - context.buf));
        bufsz = (uint32_t)(context.fillptr - context.buf);

        /*
         * (Short writes aren't possible, so we don't have to verify
         * 'cnt'.) This first list is generated internally, so it is
         * always in the form of the current message version.
         */
        zero = 0;
        fvers = REP_INITVERSION;
        mvers = DB_REPVERSION;
        if ((ret = __os_open(env, fname, 0, DB_OSO_CREATE | DB_OSO_TRUNC, DB_MODE_600, &fhp)) !=
                0 ||
            (ret = __os_write(env, fhp, &zero, sizeof(zero), &cnt)) != 0 ||
            (ret = __os_write(env, fhp, &fvers, sizeof(fvers), &cnt)) != 0 ||
            (ret = __os_write(env, fhp, &mvers, sizeof(mvers), &cnt)) != 0 ||
            (ret = __os_write(env, fhp, &bufsz, sizeof(bufsz), &cnt)) != 0 ||
            (ret = __os_write(env, fhp, context.buf, bufsz, &cnt)) != 0 ||
            (ret = __os_fsync(env, fhp)) != 0) {
            __db_err(env, ret, "%s", fname);
            goto out;
        }
    }

    /*
     * 3. Go ahead and remove logs and databases.  The databases get removed
     *    according to the list we just finished safe-storing.
     *
     * Clearing NIMDBS_LOADED might not really be necessary, since once
     * we've committed to removing all there's no chance of doing an
     * abbreviated internal init.  This just keeps us honest.
     */
    ret = __rep_remove_logs(env);
    if (ret != 0)
        goto out;
    ret = __rep_closefiles(env);
    if (ret != 0)
        goto out;
    f_atomic_clear(&rep->rep_flags, REP_F_NIMDBS_LOADED);
    if ((ret = __rep_walk_filelist(env, context.version, FIRST_FILE_PTR(context.buf), context.size,
                                   context.count, __rep_remove_file, NULL)) != 0)
        goto out;

    /*
     * 4. Safe-store the (new) list of database files we intend to copy from
     *    the master (again, so that in case we crash before we're finished
     *    doing so, we'll have enough information to clean up and start over
     *    again).  This list is the list from the master, so it uses
     *    the message version. Only write to file if not running
     *    in-memory replication.
     */
    if (!fld_isset(rep->rep_config, REP_C_INMEM)) {
        mvers = msg_version;
        if ((ret = __os_write(env, fhp, &mvers, sizeof(mvers), &cnt)) != 0 ||
            (ret = __os_write(env, fhp, &rec->size, sizeof(rec->size), &cnt)) != 0 ||
            (ret = __os_write(env, fhp, rec->data, rec->size, &cnt)) != 0 ||
            (ret = __os_fsync(env, fhp)) != 0) {
            __db_err(env, ret, "%s", fname);
            goto out;
        }
#ifdef HAVE_REPLICATION_THREADS
        /* Invite repmgr to save any info it needs. */
        ret = __repmgr_init_save(env, &dbt);
        if (ret != 0)
            goto out;
        if (dbt.size > 0 && ((ret = __os_write(env, fhp, &dbt.size, sizeof(dbt.size), &cnt)) != 0 ||
                             (ret = __os_write(env, fhp, dbt.data, dbt.size, &cnt)) != 0))
            goto out;
#endif
    }

out:
#ifdef HAVE_REPLICATION_THREADS
    if (dbt.data != NULL)
        free(dbt.data);
#endif
    if (fhp != NULL && (t_ret = __os_closehandle(env, fhp)) && ret == 0)
        ret = t_ret;
    if (fname != NULL)
        free(fname);
    free(context.buf);
    return ret;
}

/*
 * __rep_remove_logs -
 *	Remove our logs to prepare for internal init.
 */
static int __rep_remove_logs(struct __env *env)
{
    struct db_lsn lsn;
    uint32_t fnum, lastfile;
    char *name;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    int ret = 0;

    /*
     * Call memp_sync to flush any pages that might be in the log buffers
     * and not on disk before we remove files on disk.  If there were no
     * dirty pages, the log isn't flushed.  Yet the log buffers could still
     * be dirty: __log_flush should take care of this rare situation.
     */
    if ((ret = __memp_sync_int(env, NULL, 0, DB_SYNC_CACHE | DB_SYNC_INTERRUPT_OK, NULL, NULL)) !=
        0)
        return ret;
    if ((ret = __log_flush(env, NULL)) != 0)
        return ret;
    /*
     * Forcibly remove existing log files or reset
     * the in-memory log space.
     */
    if (lp->db_log_inmemory) {
        lsn_set_zero(&lsn);
        ret = __log_zero(env, &lsn);
        if (ret != 0)
            return ret;
    } else {
        lastfile = lp->lsn.file;
        for (fnum = 1; fnum <= lastfile; fnum++) {
            if ((ret = __log_name(dblp, fnum, &name, NULL, 0)) != 0)
                return ret;
            (void)time(&lp->timestamp);
            (void)__os_unlink(env, name, 0);
            free(name);
        }
    }
    return 0;
}

/*
 * Removes a file during internal init.  Assumes underlying subsystems are
 * active; therefore, this can't be used for internal init crash recovery.
 */
static int __rep_remove_file(struct __env *env, __rep_fileinfo_args *rfp,
    void *unused __attribute__((unused)))
{
    struct db *dbp;
#ifdef HAVE_QUEUE
    DB_THREAD_INFO *ip;
#endif
    int ret, t_ret;

    dbp = NULL;
    char *name = rfp->info.data;

    /*
     * Calling __fop_remove will both purge any matching
     * fileid from mpool and unlink it on disk.
     */
#ifdef HAVE_QUEUE
    /*
     * Handle queue separately.  __fop_remove will not
     * remove extent files.  Use __qam_remove to remove
     * extent files that might exist under this name.  Note that
     * in-memory queue databases can't have extent files.
     */
    if (rfp->type == (uint32_t)DB_QUEUE && !fld_isset(rfp->db_flags, DB_AM_INMEM)) {
        ret = __db_create_internal(&dbp, env, 0);
        if (ret != 0)
            return ret;

        /*
         * At present, qam_remove expects the passed-in dbp to have a
         * locker allocated, and if not, db_open allocates a locker
         * which qam_remove then leaks.
         *
         * TODO: it would be better to avoid cobbling together this
         * sequence of low-level operations, if fileops provided some
         * API to allow us to remove a database without write-locking
         * its handle.
         */
        if ((ret = __lock_id(env, NULL, &dbp->locker)) != 0)
            goto out;

        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        VPRINT(env, (env, DB_VERB_REP_SYNC, "QAM: Unlink %s via __qam_remove", name));
        if ((ret = __qam_remove(dbp, ip, NULL, name, NULL, 0)) != 0) {
            RPRINT(env, (env, DB_VERB_REP_SYNC, "qam_remove returned %d", ret));
            goto out;
        }
    }
#endif
    /*
     * We call fop_remove even if we've called qam_remove.
     * That will only have removed extent files.  Now
     * we need to deal with the actual file itself.
     */
    if (fld_isset(rfp->db_flags, DB_AM_INMEM)) {
        ret = __db_create_internal(&dbp, env, 0);
        if (ret != 0)
            return ret;
        MAKE_INMEM(dbp);
        f_set(&dbp->flags, DB_AM_RECOVER); /* Skirt locking. */
        ret = __db_inmem_remove(dbp, NULL, name);
    } else if ((ret = __fop_remove(
                    env, NULL, rfp->uid.data, name, (const char **)&rfp->dir.data,
                    __rep_is_internal_rep_file(rfp->info.data) ? DB_APP_META : DB_APP_DATA, 0)) !=
               0)
        /*
             * If fop_remove fails, it could be because
             * the client has a different data_dir
             * structure than the master.  Retry with the
             * local, default settings.
             */
        ret =
            __fop_remove(env, NULL, rfp->uid.data, name, NULL,
                         __rep_is_internal_rep_file(rfp->info.data) ? DB_APP_META : DB_APP_DATA, 0);
#ifdef HAVE_QUEUE
out:
#endif
    if (dbp != NULL && (t_ret = __db_close(dbp, NULL, DB_NOSYNC)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

/*
 *	Process a bulk page message.
 */
int __rep_bulk_page(struct __env *env, DB_THREAD_INFO *ip, int eid, __rep_control_args *rp, struct db_dbt *rec)
{
    __rep_control_args tmprp;
    __rep_bulk_args b_args;
    uint8_t *p, *ep;

    /*
     * We're going to be modifying the rp LSN contents so make
     * our own private copy to play with.  We need to set the
     * rectype to REP_PAGE because we're calling through __rep_page
     * to process each page, and lower functions make decisions
     * based on the rectypes (for throttling/gap processing)
     */
    memcpy(&tmprp, rp, sizeof(tmprp));
    tmprp.rectype = REP_PAGE;
    int ret = 0;
    for (ep = (uint8_t *)rec->data + rec->size, p = (uint8_t *)rec->data; p < ep;) {
        /*
         * First thing in the buffer is the length.  Then the LSN
         * of this page, then the page info itself.
         */
        ret = __rep_bulk_unmarshal(env, &b_args, p, rec->size, &p);
        if (ret != 0)
            return ret;
        VPRINT(env, (env, DB_VERB_REP_SYNC, "rep_bulk_page: Processing LSN [%lu][%lu]",
                     (unsigned long)tmprp.lsn.file, (unsigned long)tmprp.lsn.offset));
        VPRINT(env, (env, DB_VERB_REP_SYNC,
                     "rep_bulk_page: p %#lx ep %#lx pgrec data %#lx, size %lu (%#lx)",
                     P_TO_ULONG(p), P_TO_ULONG(ep), P_TO_ULONG(b_args.bulkdata.data),
                     (unsigned long)b_args.bulkdata.size, (unsigned long)b_args.bulkdata.size));
        /*
         * Now send the page info struct db_dbt to the page processing function.
         */
        ret = __rep_page(env, ip, eid, &tmprp, &b_args.bulkdata);
        VPRINT(env, (env, DB_VERB_REP_SYNC, "rep_bulk_page: rep_page ret %d", ret));

        /*
         * If this set of pages is already done just return.
         */
        if (ret != 0) {
            if (ret == DB_REP_PAGEDONE)
                ret = 0;
            break;
        }
    }
    return ret;
}

/*
 *	Process a page message.  This processes any page related
 * message: REP_PAGE, REP_PAGE_FAIL and REP_PAGE_MORE.
 */
int __rep_page(struct __env *env, DB_THREAD_INFO *ip, int eid, __rep_control_args *rp, struct db_dbt *rec)
{

    struct db_dbt key, data;
    __rep_fileinfo_args *msgfp, msgf;
    __rep_fileinfo_v6_args *msgfpv6;
    char *msg;
    void *msgfree;

    int ret = 0;
    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    if (rep->rep_sync_state != SYNC_PAGE)
        return DB_REP_PAGEDONE;

    if (rp->rectype == REP_PAGE_FAIL)
        msg = "PAGE_FAIL";
    else if (rp->rectype == REP_PAGE_MORE)
        msg = "PAGE_MORE";
    else
        msg = "PAGE";
    /*
     * If we restarted internal init, it is possible to receive
     * an old REP_PAGE message, while we're in the current
     * stage of recovering pages.  Until we have some sort of
     * an init generation number, ignore any message that has
     * a message LSN that is before this internal init's first_lsn.
     */
    if (log_compare(&rp->lsn, &rep->rep_first_lsn) < 0) {
        RPRINT(env, (env, DB_VERB_REP_SYNC, "%s: Old page: msg LSN [%lu][%lu] first_lsn [%lu][%lu]",
                     msg, (unsigned long)rp->lsn.file, (unsigned long)rp->lsn.offset, (unsigned long)rep->rep_first_lsn.file,
                     (unsigned long)rep->rep_first_lsn.offset));
        return DB_REP_PAGEDONE;
    }
    if (rp->rep_version < DB_REPVERSION_53) {
        /*
         * Build a current struct by copying in the older
         * version struct and then setting up the data_dir.
         * This is safe because all old fields are in the
         * same location in the current struct.
         */
        if ((ret = __rep_fileinfo_v6_unmarshal(env, rp->rep_version, &msgfpv6, rec->data, rec->size,
                                               NULL)) != 0)
            return ret;
        memcpy(&msgf, msgfpv6, sizeof(__rep_fileinfo_v6_args));
        msgf.dir.data = NULL;
        msgf.dir.size = 0;
        msgfp = &msgf;
        msgfree = msgfpv6;
    } else {
        if ((ret = __rep_fileinfo_unmarshal(env, rp->rep_version, &msgfp, rec->data, rec->size,
                                            NULL)) != 0)
            return ret;
        msgfree = msgfp;
    }
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    REP_SYSTEM_LOCK(env);
    /*
     * Check if the world changed.
     */
    if (rep->rep_sync_state != SYNC_PAGE) {
        ret = DB_REP_PAGEDONE;
        goto err;
    }
    /*
     * We should not ever be in internal init with a lease granted.
     */
    DB_ASSERT(env, !IS_USING_LEASES(env) || __rep_islease_granted(env) == 0);

    VPRINT(env, (env, DB_VERB_REP_SYNC, "%s: Received page %lu from file %d", msg,
                 (unsigned long)msgfp->pgno, msgfp->filenum));
    /*
     * Check if this page is from the file we're expecting.
     * This may be an old or delayed page message.
     */
    /*
     * !!!
     * If we allow dbrename/dbremove on the master while a client
     * is updating, then we'd have to verify the file's uid here too.
     */
    if (msgfp->filenum != rep->rep_curfile) {
        VPRINT(env,
               (env, DB_VERB_REP_SYNC, "Msg file %d != curfile %d", msgfp->filenum, rep->rep_curfile));
        ret = DB_REP_PAGEDONE;
        goto err;
    }
    /*
     * We want to create/open our dbp to the database
     * where we'll keep our page information.
     */
    ret = __rep_client_dbinit(env, 1, REP_PG);
    if (ret != 0) {
        RPRINT(env, (env, DB_VERB_REP_SYNC, "%s: Client_dbinit %s", msg, db_strerror(ret)));
        goto err;
    }

    memset(&key, 0, sizeof(key));
    memset(&data, 0, sizeof(data));
    db_recno_t recno = (db_recno_t)(msgfp->pgno + 1);
    key.data = &recno;
    key.ulen = key.size = sizeof(db_recno_t);
    key.flags = DB_DBT_USERMEM;

    /*
     * If we already have this page, then we don't want to bother
     * rewriting it into the file.  Otherwise, any other error
     * we want to return.
     */
    ret = __db_put(db_rep->file_dbp, ip, NULL, &key, &data, DB_NOOVERWRITE);
    if (ret == DB_KEYEXIST) {
        VPRINT(env, (env, DB_VERB_REP_SYNC, "%s: Received duplicate page %lu from file %d", msg,
                     (unsigned long)msgfp->pgno, msgfp->filenum));
        STAT(rep->stat.st_pg_duplicated++);
        ret = 0;
        goto err;
    }
    if (ret != 0)
        goto err;

    /*
     * We put the page in the database file itself.
     */
    if (rp->rectype != REP_PAGE_FAIL) {
        VPRINT(env,
               (env, DB_VERB_REP_SYNC, "%s: Write page %lu into mpool", msg, (unsigned long)msgfp->pgno));
        ret = __rep_write_page(env, ip, rep, msgfp);
        if (ret != 0) {
            /*
             * We got an error storing the page, therefore, we need
             * remove this page marker from the page database too.
             * !!!
             * I'm ignoring errors from the delete because we want
             * to return the original error.  If we cannot write the
             * page and we cannot delete the item we just put,
             * what should we do?  Panic the env and return
             * DB_RUNRECOVERY?
             */
            (void)__db_del(db_rep->file_dbp, NULL, NULL, &key, 0);
            goto err;
        }
    }
    STAT_INC(env, rep, pg_record, rep->stat.st_pg_records, eid);
    rep->rep_npages++;

    /*
     * Now check the LSN on the page and save it if it is later
     * than the one we have.
     */
    if (log_compare(&rp->lsn, &rep->rep_last_lsn) > 0)
        rep->rep_last_lsn = rp->lsn;

    /*
     * We've successfully written the page.  Now we need to see if
     * we're done with this file.  __rep_filedone will check if we
     * have all the pages expected and if so, set up for the next
     * file and send out a page request for the next file's pages.
     */
    ret = __rep_filedone(env, ip, eid, rep, msgfp, rp->rectype);

err:
    REP_SYSTEM_UNLOCK(env);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;

    free(msgfree);
    return ret;
}

/*
 * __rep_write_page -
 *	Write this page into a database.
 */
static int __rep_write_page(struct __env *env, DB_THREAD_INFO *ip, REP *rep, __rep_fileinfo_args *msgfp)
{
    struct db db;
    struct db_dbt pgcookie;
    DB_MPOOLFILE *mpf;
    DB_PGINFO *pginfo;
    int ret;
    void *dst;

    DB_REP *db_rep = env->env_rep_handle;
    REGINFO *infop = env->env_reginfo;
    __rep_fileinfo_args *rfp = NULL;

    /*
     * If this is the first page we're putting in this database, we need
     * to create the mpool file.  Otherwise call memp_fget to create the
     * page in mpool.  Then copy the data to the page, and memp_fput the
     * page to give it back to mpool.
     *
     * We need to create the file, removing any existing file and associate
     * the correct file ID with the new one.
     */
    GET_CURINFO(rep, infop, rfp);
    if (db_rep->file_mpf == NULL) {
        if (!fld_isset(rfp->db_flags, DB_AM_INMEM)) {
            /*
             * Recreate the file on disk.  We'll be putting
             * the data into the file via mpool.  System
             * databases should go into the environment
             * directory, not the data directory.
             */
            RPRINT(env, (env, DB_VERB_REP_SYNC, "rep_write_page: Calling fop_create for %s",
                         (char *)rfp->info.data));
            if ((ret = __fop_create(env, NULL, NULL, rfp->info.data, (const char **)&rfp->dir.data,
                                    __rep_is_internal_rep_file(rfp->info.data) ? DB_APP_META
                                                                               : DB_APP_DATA,
                                    env->env_db_mode, 0)) != 0) {
                /*
                 * If fop_create fails, it could be because
                 * the client has a different data_dir
                 * structure than the master.  Retry with the
                 * local, default settings.
                 */
                RPRINT(env, (env, DB_VERB_REP_SYNC,
                             "rep_write_page: fop_create ret %d.  Retry for %s, master datadir %s",
                             ret, (char *)rfp->info.data,
                             rfp->dir.data == NULL ? "NULL" : (char *)rfp->dir.data));
                if ((ret = __fop_create(env, NULL, NULL, rfp->info.data, NULL,
                                        __rep_is_internal_rep_file(rfp->info.data) ? DB_APP_META
                                                                                   : DB_APP_DATA,
                                        env->env_db_mode, 0)) != 0)
                    goto err;
            }
        }

        if ((ret = __rep_mpf_open(env, &db_rep->file_mpf, rfp,
                                  fld_isset(rfp->db_flags, DB_AM_INMEM) ? DB_CREATE : 0)) != 0)
            goto err;
    }
    /*
     * Handle queue specially.  If we're a QUEUE database, we need to
     * use the __qam_fget/put calls.  We need to use db_rep->queue_dbc for
     * that.  That dbp is opened after getting the metapage for the
     * queue database.  Since the meta-page is always in the queue file,
     * we'll use the normal path for that first page.  After that we
     * can assume the dbp is opened.
     */
    if (msgfp->type == (uint32_t)DB_QUEUE && msgfp->pgno != 0) {
#ifdef HAVE_QUEUE
        ret = __qam_fget(db_rep->queue_dbc, &msgfp->pgno, DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &dst);
#else
        /*
         * This always returns an error.
         */
        ret = __db_no_queue_am(env);
#endif
    } else
        ret = __memp_fget(db_rep->file_mpf, &msgfp->pgno, ip, NULL,
                          DB_MPOOL_CREATE | DB_MPOOL_DIRTY, &dst);

    if (ret != 0)
        goto err;

    /*
     * Before writing this page into our local mpool, see if its byte order
     * needs to be swapped.  When in mpool the page should be in the native
     * byte order of our local environment.  But the page image we've
     * received may be in the opposite order (as indicated in finfo_flags).
     */
    if ((env_isset_flags(env, ENV_LITTLEENDIAN) &&
         !fld_isset(msgfp->finfo_flags, REPINFO_PG_LITTLEENDIAN)) ||
        (!env_isset_flags(env, ENV_LITTLEENDIAN) &&
         fld_isset(msgfp->finfo_flags, REPINFO_PG_LITTLEENDIAN))) {
        VPRINT(env,
               (env, DB_VERB_REP_SYNC, "write_page: Page %d needs to be swapped", msgfp->pgno));
        /*
         * Set up a dbp to pass into the swap functions.  We need
         * only a few things:  The environment and any special
         * dbp flags and some obvious basics like db type and
         * pagesize.  Those flags were set back in rep_mpf_open
         * and are available in the pgcookie set up with the
         * mpoolfile associated with this database.
         */
        memset(&db, 0, sizeof(db));
        db.env = env;
        db.type = (DBTYPE)msgfp->type;
        db.pgsize = msgfp->pgsize;
        mpf = db_rep->file_mpf;
        ret = __memp_get_pgcookie(mpf, &pgcookie);
        if (ret != 0)
            goto err;
        pginfo = (DB_PGINFO *)pgcookie.data;
        db.flags = pginfo->flags;
        if ((ret = __db_pageswap(env, &db, msgfp->info.data, msgfp->pgsize, NULL, 1)) != 0)
            goto err;
    }

    memcpy(dst, msgfp->info.data, msgfp->pgsize);
#ifdef HAVE_QUEUE
    if (msgfp->type == (uint32_t)DB_QUEUE && msgfp->pgno != 0)
        ret = __qam_fput(db_rep->queue_dbc, msgfp->pgno, dst, db_rep->queue_dbc->priority);
    else
#endif
        ret = __memp_fput(db_rep->file_mpf, ip, dst, db_rep->file_dbp->priority);

err:
    return ret;
}

/*
 * __rep_page_gap -
 *	After we've put the page into the database, we need to check if
 *	we have a page gap and whether we need to request pages.
 */
static int __rep_page_gap(struct __env *env, REP *rep, __rep_fileinfo_args *msgfp, uint32_t type)
{
    struct db_dbt data, key;
    DB_THREAD_INFO *ip;
    __rep_fileinfo_args *rfp;
    db_recno_t recno;
    int ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    REGINFO *infop = env->env_reginfo;
    ret = 0;
    DBC *dbc = NULL;

    /*
     * We've successfully put this page into our file.
     * Now we need to account for it and re-request new pages
     * if necessary.
     */
    /*
     * We already hold both the db mutex and rep mutex.
     */
    GET_CURINFO(rep, infop, rfp);

    /*
     * Make sure we're still talking about the same file.
     * If not, we're done here.
     */
    if (rfp->filenum != msgfp->filenum) {
        ret = DB_REP_PAGEDONE;
        goto err;
    }

    /*
     * We have 3 possible states:
     * 1.  We receive a page we already have accounted for.
     *	msg pgno < ready pgno
     * 2.  We receive a page that is beyond a gap.
     *	msg pgno > ready pgno
     * 3.  We receive the page we're expecting next.
     *	msg pgno == ready pgno
     */
    /*
     * State 1.  This can happen once we put our page record into the
     * database, but by the time we acquire the mutex other
     * threads have already accounted for this page and moved on.
     * We just want to return.
     */
    if (msgfp->pgno < rep->rep_ready_pg) {
        VPRINT(env, (env, DB_VERB_REP_SYNC, "PAGE_GAP: pgno %lu < ready %lu, waiting %lu",
                     (unsigned long)msgfp->pgno, (unsigned long)rep->rep_ready_pg, (unsigned long)rep->rep_waiting_pg));
        goto err;
    }

    /*
     * State 2.  This page is beyond the page we're expecting.
     * We need to update waiting_pg if this page is less than
     * (earlier) the current waiting_pg.  There is nothing
     * to do but see if we need to request.
     */
    VPRINT(env, (env, DB_VERB_REP_SYNC,
                 "PAGE_GAP: pgno %lu, max_pg %lu ready %lu, waiting %lu max_wait %lu",
                 (unsigned long)msgfp->pgno, (unsigned long)rfp->max_pgno, (unsigned long)rep->rep_ready_pg,
                 (unsigned long)rep->rep_waiting_pg, (unsigned long)rep->rep_max_wait_pg));
    if (msgfp->pgno > rep->rep_ready_pg) {
        /*
         * We receive a page larger than the one we're expecting.
         */
        __os_gettime(env, &rep->rep_last_pg_ts, CLOCK_MONOTONIC);
        if (rep->rep_waiting_pg == PGNO_INVALID || msgfp->pgno < rep->rep_waiting_pg)
            rep->rep_waiting_pg = msgfp->pgno;
    } else {
        /*
         * We received the page we're expecting.
         */
        rep->rep_ready_pg++;
        __os_gettime(env, &lp->rcvd_ts, CLOCK_MONOTONIC);
        if (rep->rep_ready_pg == rep->rep_waiting_pg) {
            /*
             * If we get here we know we just filled a gap.
             * Move the cursor to that place and then walk
             * forward looking for the next gap, if it exists.
             * Similar to log gaps, if we fill a gap we want to
             * request the next gap right away if it has been
             * a while since we last received a later page.
             */
            lp->rcvd_ts = rep->rep_last_pg_ts;
            lp->wait_ts = rep->rep_request_gap;
            rep->rep_max_wait_pg = PGNO_INVALID;
            /*
             * We need to walk the recno database looking for the
             * next page we need or expect.
             */
            memset(&key, 0, sizeof(key));
            memset(&data, 0, sizeof(data));
            int enter_ret = env_enter(env, &ip);
            if (enter_ret != 0)
                return enter_ret;
            if ((ret = __db_cursor(db_rep->file_dbp, ip, NULL, &dbc, 0)) != 0)
                goto err;
            /*
             * Set cursor to the first waiting page.
             * Page numbers/record numbers are offset by 1.
             */
            recno = (db_recno_t)rep->rep_waiting_pg + 1;
            key.data = &recno;
            key.ulen = key.size = sizeof(db_recno_t);
            key.flags = DB_DBT_USERMEM;
            /*
             * We know that page is there, this should
             * find the record.
             */
            ret = __dbc_get(dbc, &key, &data, DB_SET);
            if (ret != 0)
                goto err;
            VPRINT(env, (env, DB_VERB_REP_SYNC, "PAGE_GAP: Set cursor for ready %lu, waiting %lu",
                         (unsigned long)rep->rep_ready_pg, (unsigned long)rep->rep_waiting_pg));
        }
        while (ret == 0 && rep->rep_ready_pg == rep->rep_waiting_pg) {
            rep->rep_ready_pg++;
            ret = __dbc_get(dbc, &key, &data, DB_NEXT);
            /*
             * If we get to the end of the list, there are no
             * more gaps.  Reset waiting_pg.
             */
            if (ret == DB_NOTFOUND || ret == DB_KEYEMPTY) {
                rep->rep_waiting_pg = PGNO_INVALID;
                VPRINT(env, (env, DB_VERB_REP_SYNC,
                             "PAGE_GAP: Next cursor No next - ready %lu, waiting %lu",
                             (unsigned long)rep->rep_ready_pg, (unsigned long)rep->rep_waiting_pg));
                break;
            }
            /*
             * Subtract 1 from waiting_pg because record numbers
             * are 1-based and pages are 0-based and we added 1
             * into the page number when we put it into the db.
             */
            rep->rep_waiting_pg = *(db_pgno_t *)key.data;
            rep->rep_waiting_pg--;
            VPRINT(env, (env, DB_VERB_REP_SYNC, "PAGE_GAP: Next cursor ready %lu, waiting %lu",
                         (unsigned long)rep->rep_ready_pg, (unsigned long)rep->rep_waiting_pg));
        }
    }

    /*
     * If we filled a gap and now have the entire file, there's
     * nothing to do.  We're done when ready_pg is > max_pgno
     * because ready_pg is larger than the last page we received.
     */
    if (rep->rep_ready_pg > rfp->max_pgno)
        goto err;

    /*
     * Check if we need to ask for more pages.
     */
    if ((rep->rep_waiting_pg != PGNO_INVALID && rep->rep_ready_pg != rep->rep_waiting_pg) ||
        type == REP_PAGE_MORE) {
        /*
         * We got a page but we may still be waiting for more.
         * If we got REP_PAGE_MORE we always want to ask for more.
         * We need to set rfp->pgno to the current page number
         * we will use to ask for more pages.
         */
        if (type == REP_PAGE_MORE)
            rfp->pgno = msgfp->pgno;
        if ((__rep_check_doreq(env, rep) || type == REP_PAGE_MORE) &&
            ((ret = __rep_pggap_req(env, rep, rfp, (type == REP_PAGE_MORE) ? REP_GAP_FORCE : 0)) !=
             0))
            goto err;
    } else {
        lp->wait_ts = rep->rep_request_gap;
        rep->rep_max_wait_pg = PGNO_INVALID;
    }

err:
    if (dbc != NULL && (t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 * __rep_init_cleanup -
 *	Clean up internal initialization pieces.
 *
 * !!!
 * Caller must hold client database mutex (mtx_clientdb) and REP_SYSTEM_LOCK.
 */
int __rep_init_cleanup(struct __env *env, REP *rep, int force)
{
    struct db *queue_dbp;
    int ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;
    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    ret = 0;
    /*
     * 1.  Close up the file data pointer we used.
     * 2.  Close/reset the page database.
     * 3.  Close/reset the queue database if we're forcing a cleanup.
     * 4.  Free current file info.
     * 5.  If we have all files or need to force, free original file info.
     */
    if (db_rep->file_mpf != NULL) {
        ret = __memp_fclose(db_rep->file_mpf, 0);
        db_rep->file_mpf = NULL;
    }
    if (db_rep->file_dbp != NULL) {
        t_ret = __db_close(db_rep->file_dbp, NULL, DB_NOSYNC);
        db_rep->file_dbp = NULL;
        if (ret == 0)
            ret = t_ret;
    }
    if (force && db_rep->queue_dbc != NULL) {
        queue_dbp = db_rep->queue_dbc->dbp;
        if ((t_ret = __dbc_close(db_rep->queue_dbc)) != 0 && ret == 0)
            ret = t_ret;
        db_rep->queue_dbc = NULL;
        if ((t_ret = __db_close(queue_dbp, NULL, DB_NOSYNC)) != 0 && ret == 0)
            ret = t_ret;
    }
    if (rep->rep_curinfo_off != INVALID_ROFF) {
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        __env_alloc_free(infop, R_ADDR(infop, rep->rep_curinfo_off));
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
            return DB_RUNRECOVERY;
        rep->rep_curinfo_off = INVALID_ROFF;
    }
    if (IN_INTERNAL_INIT(rep) && force) {
        RPRINT(env, (env, DB_VERB_REP_SYNC, "clean up interrupted internal init"));
        t_ret = f_isset(rep->rep_flags, REP_F_ABBREVIATED)
                    ? __rep_walk_filelist(env, rep->rep_infoversion, R_ADDR(infop, rep->rep_originfo_off),
                                          rep->rep_originfolen, rep->rep_nfiles, __rep_cleanup_nimdbs, NULL)
                    : __rep_clean_interrupted(env);
        if (ret == 0)
            ret = t_ret;

        if (rep->rep_originfo_off != INVALID_ROFF) {
            if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            __env_alloc_free(infop, R_ADDR(infop, rep->rep_originfo_off));
            if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
                return DB_RUNRECOVERY;
            rep->rep_originfo_off = INVALID_ROFF;
        }
    }

    return ret;
}

/*
 * Remove NIMDBs that may have been fully or partially loaded during an
 * abbreviated internal init, when the init gets interrupted.  At this point,
 * we know that any databases we have processed are listed in originfo.
 */
static int __rep_cleanup_nimdbs(struct __env *env, __rep_fileinfo_args *rfp,
    void *unused __attribute__((unused)))
{
    char *namep;
    int ret, t_ret;


    ret = 0;
    struct db *dbp = NULL;

    if (fld_isset(rfp->db_flags, DB_AM_INMEM)) {
        namep = rfp->info.data;

        ret = __db_create_internal(&dbp, env, 0);
        if (ret != 0)
            goto out;
        MAKE_INMEM(dbp);
        f_set(&dbp->flags, DB_AM_RECOVER); /* Skirt locking. */

        /*
         * Some of these "files" (actually NIMDBs) may not exist
         * yet, simply because the interrupted abbreviated
         * internal init had not yet progressed far enough to
         * retrieve them.  So ENOENT is an acceptable outcome.
         */
        if ((ret = __db_inmem_remove(dbp, NULL, namep)) == ENOENT)
            ret = 0;
        if ((t_ret = __db_close(dbp, NULL, DB_NOSYNC)) != 0 && ret == 0)
            ret = t_ret;
    }

out:
    return ret;
}

/*
 * Clean up files involved in an interrupted internal init.
 */
static int __rep_clean_interrupted(struct __env *env)
{
    DB_LOG *dblp;
    LOG *lp;
    int ret, t_ret;

    REP *rep = env->env_rep_handle->region;
    REGINFO *infop = env->env_reginfo;

    /*
     * 1. logs
     *   a) remove old log files
     *   b) set up initial log file #1
     * 2. database files
     * 3. the "init file"
     *
     * Steps 1 and 2 can be attempted independently.  Step 1b is
     * dependent on successful completion of 1a.
     */

    /* Step 1a. */
    ret = __rep_remove_logs(env);
    if (ret == 0) {
        /*
         * Since we have no logs, recover by making it look like
         * the case when a new client first starts up, namely we
         * have nothing but a fresh log file #1.  This is a
         * little wasteful, since we may soon remove this log
         * file again.  But it's insignificant in the context of
         * interrupted internal init.
         */
        dblp = env->env_lg_handle;
        lp = dblp->reginfo.primary;

        /* Step 1b. */
        ret = __rep_log_setup(env, rep, 1, DB_LOGVERSION, &lp->ready_lsn);
    }

    /* Step 2. */
    if ((t_ret = __rep_walk_filelist(env, rep->rep_infoversion, R_ADDR(infop, rep->rep_originfo_off),
                                     rep->rep_originfolen, rep->rep_nfiles, __rep_remove_by_list, NULL)) !=
            0 &&
        ret == 0)
        ret = t_ret;

    /*
     * Step 3 must not be done if anything fails along the way, because the
     * init file's raison d'etre is to show that some files remain to be
     * cleaned up.
     */
    if (ret == 0)
        ret = __rep_remove_init_file(env);

    return ret;
}

/*
 * __rep_filedone -
 *	We need to check if we're done with the current file after
 *	processing the current page.  Stat the database to see if
 *	we have all the pages.  If so, we need to clean up/close
 *	this one, set up for the next one, and ask for its pages,
 *	or if this is the last file, request the log records and
 *	move to the REP_RECOVER_LOG state.
 */
static int __rep_filedone(struct __env *env, DB_THREAD_INFO *ip, int eid, REP *rep,
    __rep_fileinfo_args *msgfp, uint32_t type)
{
    __rep_fileinfo_args *rfp;

    /*
     * We've put our page, now we need to do any gap processing
     * that might be needed to re-request pages.
     */
    int ret = __rep_page_gap(env, rep, msgfp, type);
    /*
     * The world changed while we were doing gap processing.
     * We're done here.
     */
    if (ret == DB_REP_PAGEDONE)
        return 0;

    REGINFO *infop = env->env_reginfo;
    GET_CURINFO(rep, infop, rfp);
    /*
     * max_pgno is 0-based and npages is 1-based, so we don't have
     * all the pages until npages is > max_pgno.
     */
    VPRINT(env, (env, DB_VERB_REP_SYNC, "FILEDONE: have %lu pages. Need %lu.", (unsigned long)rep->rep_npages,
                 (unsigned long)rfp->max_pgno + 1));
    if (rep->rep_npages <= rfp->max_pgno)
        return 0;

    /*
     * If we're queue and we think we have all the pages for this file,
     * we need to do special queue processing.  Queue is handled in
     * several stages.
     */
    if (rfp->type == (uint32_t)DB_QUEUE &&
        ((ret = __rep_queue_filedone(env, ip, rep, rfp)) != DB_REP_PAGEDONE))
        return ret;
    /*
     * We have all the pages for this file.  Clean up.
     */
    ret = __rep_init_cleanup(env, rep, 0);
    if (ret != 0)
        goto err;

    rep->rep_curfile++;
    ret = __rep_nextfile(env, eid, rep);
err:
    return ret;
}

/*
 * Starts requesting pages for the next file in the list (if any), or if not,
 * proceeds to the next stage: requesting logs.
 *
 * !!!
 * Must be called with both clientdb_mutex and REP_SYSTEM, though we may drop
 * REP_SYSTEM_LOCK momentarily in order to send a LOG_REQ (but not a PAGE_REQ).
 */
static int __rep_nextfile(struct __env *env, int eid, REP *rep)
{
    struct db_dbt dbt;
    __rep_logreq_args lr_args;
    DB_LOG *dblp;
    LOG *lp;
    REGENV *renv;
    REGINFO *infop;
    __rep_fileinfo_args *curinfo, *rfp, rf;
    __rep_fileinfo_v6_args *rfpv6;
    int *curbuf, ret;
    uint8_t *buf, *info_ptr, lrbuf[__REP_LOGREQ_SIZE], *nextinfo;
    size_t len, msgsz;
    void *rffree;

    infop = env->env_reginfo;
    renv = infop->primary;
    rfp = NULL;

    /*
     * Always direct the next request to the master (at least nominally),
     * regardless of where the current response came from.  The application
     * can always still redirect it to another client.
     */
    int master = rep->rep_master_id;
    if (master != DB_EID_INVALID)
        eid = master;

    while (rep->rep_curfile < rep->rep_nfiles) {
        /* Set curinfo to next file and examine it. */
        info_ptr = R_ADDR(infop, rep->rep_originfo_off + (rep->rep_originfolen - rep->rep_infolen));
        if (rep->rep_infoversion < DB_REPVERSION_53) {
            /*
             * Build a current struct by copying in the older
             * version struct and then setting up the data_dir.
             * This is safe because all old fields are in the
             * same location in the current struct.
             */
            ret = __rep_fileinfo_v6_unmarshal(env, rep->rep_infoversion, &rfpv6, info_ptr,
                                                   rep->rep_infolen, &nextinfo);
            if (ret != 0)
                return ret;
            memcpy(&rf, rfpv6, sizeof(__rep_fileinfo_v6_args));
            rf.dir.data = NULL;
            rf.dir.size = 0;
            rfp = &rf;
            rffree = rfpv6;
        } else {
            ret = __rep_fileinfo_unmarshal(env, rep->rep_infoversion, &rfp, info_ptr, rep->rep_infolen,
                                                &nextinfo);
            if (ret != 0) {
                RPRINT(env,
                       (env, DB_VERB_REP_SYNC, "NEXTINFO: Fileinfo read: %s", db_strerror(ret)));
                return ret;
            }
            rffree = rfp;
        }
        rep->rep_infolen -= (uint32_t)(nextinfo - info_ptr);
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        ret = __env_alloc(
            infop, sizeof(__rep_fileinfo_args) + rfp->uid.size + rfp->info.size + rfp->dir.size,
            &curbuf);
        if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
            return DB_RUNRECOVERY;
        if (ret != 0) {
            free(rffree);
            return ret;
        } else
            rep->rep_curinfo_off = R_OFFSET(infop, curbuf);
        /* Copy fileinfo basic structure into curinfo. */
        memcpy(R_ADDR(infop, rep->rep_curinfo_off), (uint8_t *)rfp, sizeof(__rep_fileinfo_args));
        /* Set up curinfo pointers to the various struct db_dbt data fields. */
        GET_CURINFO(rep, infop, curinfo);
        /* Copy uid and info struct db_dbt data from originfo buffer. */
        if (rfp->uid.size > 0)
            memcpy(curinfo->uid.data, rfp->uid.data, rfp->uid.size);
        if (rfp->info.size > 0)
            memcpy(curinfo->info.data, rfp->info.data, rfp->info.size);
        if (rfp->dir.size > 0)
            memcpy(curinfo->dir.data, rfp->dir.data, rfp->dir.size);
        free(rffree);

        /* Skip over regular struct db's in "abbreviated" internal inits. */
        if (f_isset(rep->rep_flags, REP_F_ABBREVIATED) && !fld_isset(curinfo->db_flags, DB_AM_INMEM)) {
            VPRINT(env, (env, DB_VERB_REP_SYNC, "Skipping file %d in abbreviated internal init",
                         curinfo->filenum));
            if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            __env_alloc_free(infop, R_ADDR(infop, rep->rep_curinfo_off));
            if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
                return DB_RUNRECOVERY;
            rep->rep_curinfo_off = INVALID_ROFF;
            rep->rep_curfile++;
            continue;
        }

        /* Request this file's pages. */
        DB_ASSERT(env, curinfo->pgno == 0);
        rep->rep_ready_pg = 0;
        rep->rep_npages = 0;
        rep->rep_waiting_pg = PGNO_INVALID;
        rep->rep_max_wait_pg = PGNO_INVALID;
        memset(&dbt, 0, sizeof(dbt));
        RPRINT(env, (env, DB_VERB_REP_SYNC, "Next file %d: pgsize %lu, maxpg %lu", curinfo->filenum,
                     (unsigned long)curinfo->pgsize, (unsigned long)curinfo->max_pgno));
        RPRINT(env, (env, DB_VERB_REP_SYNC, "name %s dir %s",
                     curinfo->info.size > 0 ? (char *)curinfo->info.data : "NULL",
                     curinfo->dir.size > 0 ? (char *)curinfo->dir.data : "NULL"));
        msgsz = __REP_FILEINFO_SIZE + curinfo->dir.size + curinfo->uid.size + curinfo->info.size;
        {
            size_t alloc_num = 1;
            size_t alloc_size = msgsz;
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
        if (rep->rep_infoversion < DB_REPVERSION_53)
            /*
             * It is safe to cast to the old struct
             * because the first part of the current
             * struct matches the old struct.
             */
            ret = __rep_fileinfo_v6_marshal(env, rep->rep_infoversion,
                                            (__rep_fileinfo_v6_args *)curinfo, buf, msgsz, &len);
        else
            ret = __rep_fileinfo_marshal(env, rep->rep_infoversion, curinfo, buf, msgsz, &len);
        if (ret != 0) {
            free(buf);
            return ret;
        }
        dbt_init(&dbt, buf, len);
        (void)__rep_send_message(env, eid, REP_PAGE_REQ, NULL, &dbt, 0, DB_REP_ANYWHERE);
        free(buf);

        return 0;
    }

    RPRINT(env, (env, DB_VERB_REP_SYNC, "NEXTFILE: have %d files.  RECOVER_LOG now", rep->rep_nfiles));
    /*
     * Move to REP_RECOVER_LOG state.
     * Request logs.
     */
    /*
     * We need to do a sync here so that any later opens
     * can find the file and file id.  We need to do it
     * before we clear SYNC_PAGE so that we do not
     * try to flush the log.
     */
    if ((ret = __memp_sync_int(env, NULL, 0, DB_SYNC_CACHE | DB_SYNC_INTERRUPT_OK, NULL, NULL)) !=
        0)
        return ret;
    rep->rep_sync_state = SYNC_LOG;
    memset(&dbt, 0, sizeof(dbt));
    lr_args.endlsn = rep->rep_last_lsn;
    if ((ret = __rep_logreq_marshal(env, &lr_args, lrbuf, __REP_LOGREQ_SIZE, &len)) != 0)
        return ret;
    dbt_init(&dbt, lrbuf, len);

    /*
     * Get the logging subsystem ready to receive the first log record we
     * are going to ask for.  In the case of a normal internal init, this is
     * pretty simple, since we only deal in whole log files.  In the
     * ABBREVIATED case we've already taken care of this, back when we
     * processed the UPDATE message, because we had to do it by rolling back
     * to a sync point at an arbitrary LSN.
     */
    dblp = env->env_lg_handle;
    lp = dblp->reginfo.primary;
    /*
     * Update ready_lsn so that future rerequests and VERIFY_FAILs know
     * where to start.
     */
    if (!f_isset(rep->rep_flags, REP_F_ABBREVIATED) &&
        (ret = __rep_log_setup(env, rep, rep->rep_first_lsn.file, rep->rep_first_vers, &lp->ready_lsn)) !=
            0)
        return ret;
    RPRINT(env, (env, DB_VERB_REP_SYNC, "NEXTFILE: LOG_REQ from LSN [%lu][%lu] to [%lu][%lu]",
                 (unsigned long)rep->rep_first_lsn.file, (unsigned long)rep->rep_first_lsn.offset,
                 (unsigned long)rep->rep_last_lsn.file, (unsigned long)rep->rep_last_lsn.offset));
    REP_SYSTEM_UNLOCK(env);
    __os_gettime(env, &lp->rcvd_ts, CLOCK_MONOTONIC);
    lp->wait_ts = rep->rep_request_gap;
    (void)__rep_send_message(env, eid, REP_LOG_REQ, &rep->rep_first_lsn, &dbt, REPCTL_INIT,
                             DB_REP_ANYWHERE);
    REP_SYSTEM_LOCK(env);
    return 0;
}

/*
 * Run a recovery, for the purpose of rolling back the client environment to a
 * specific sync point, in preparation for doing an abbreviated internal init
 * (materializing only NIMDBs, when we already have the on-disk DBs).
 *
 * REP_SYSTEM_LOCK should be held on entry, and will be held on exit, but we
 * drop it momentarily during the call.
 */
static int __rep_rollback(struct __env *env, struct db_lsn *lsnp)
{
    DB_THREAD_INFO *ip;
    struct db_lsn trunclsn;
    int ret;
    uint32_t unused;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    DB_ASSERT(env,
              fld_isset(rep->rep_lockout_flags, REP_LOCKOUT_API | REP_LOCKOUT_MSG | REP_LOCKOUT_OP));

    REP_SYSTEM_UNLOCK(env);

    ret = __rep_dorecovery(env, lsnp, &trunclsn);
    if (ret != 0)
        goto errlock;

    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    lp->ready_lsn = trunclsn;
    lsn_set_zero(&lp->waiting_lsn);
    lsn_set_zero(&lp->max_wait_lsn);
    lp->max_perm_lsn = *lsnp;
    lp->wait_ts = rep->rep_request_gap;
    __os_gettime(env, &lp->rcvd_ts, CLOCK_MONOTONIC);
    lsn_set_zero(&lp->verify_lsn);

    if (db_rep->rep_db == NULL && (ret = __rep_client_dbinit(env, 0, REP_DB)) != 0) {
        if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
            return DB_RUNRECOVERY;
        goto errlock;
    }

    f_set(&(db_rep->rep_db)->flags, DB_AM_RECOVER);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;
    ret = __db_truncate(db_rep->rep_db, ip, NULL, &unused);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, rep->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    f_clear(&(db_rep->rep_db)->flags, DB_AM_RECOVER);
    STAT_SET(env, rep, log_queued, rep->stat.st_log_queued, 0, lsnp);
    if ((rep->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, rep->rep_mtx_clientdb) != 0)
        return DB_RUNRECOVERY;

errlock:
    REP_SYSTEM_LOCK(env);

    return ret;
}

/*
 * __rep_mpf_open -
 *	Create and open the mpool file for a database.
 *	Used by both master and client to bring files into mpool.
 */
static int __rep_mpf_open(struct __env *env, DB_MPOOLFILE **mpfp, __rep_fileinfo_args *rfp, uint32_t flags)
{
    struct db db;
    int ret;

    ret = __memp_fcreate(env, mpfp);
    if (ret != 0)
        return ret;

    /*
     * We need a dbp to pass into to __env_mpool.  Set up
     * only the parts that it needs.
     */
    memset(&db, 0, sizeof(db));
    db.env = env;
    db.type = (DBTYPE)rfp->type;
    db.pgsize = rfp->pgsize;
    memcpy(db.fileid, rfp->uid.data, DB_FILE_ID_LEN);
    db.flags = rfp->db_flags;
    /* We need to make sure the dbp isn't marked open. */
    f_clear(&(&db)->flags, DB_AM_OPEN_CALLED);
    /*
     * The byte order of this database may be different from my local native
     * byte order.  If so, set the swap bit so that the necessary swapping
     * will be done during file I/O.
     */
    if ((env_isset_flags(env, ENV_LITTLEENDIAN) && !fld_isset(rfp->finfo_flags, REPINFO_DB_LITTLEENDIAN)) ||
        (!env_isset_flags(env, ENV_LITTLEENDIAN) && fld_isset(rfp->finfo_flags, REPINFO_DB_LITTLEENDIAN))) {
        RPRINT(env,
               (env, DB_VERB_REP_SYNC, "rep_mpf_open: Different endian database.  Set swap bit."));
        f_set(&(&db)->flags, DB_AM_SWAP);
    } else
        f_clear(&(&db)->flags, DB_AM_SWAP);

    db.mpf = *mpfp;
    if (f_isset((&db)->flags, DB_AM_INMEM))
        (void)__memp_set_flags(db.mpf, DB_MPOOL_NOFILE, 1);
    ret = __env_mpool(&db, rfp->info.data, flags);
    if (ret != 0) {
        (void)__memp_fclose(db.mpf, 0);
        *mpfp = NULL;
    }
    return ret;
}

/*
 * __rep_pggap_req -
 *	Request a page gap.  Assumes the caller holds the rep_mutex.
 */
int __rep_pggap_req(struct __env *env, REP *rep, __rep_fileinfo_args *reqfp, uint32_t gapflags)
{
    struct db_dbt max_pg_dbt;
    __rep_fileinfo_args *curinfo, *tmpfp, t;
    size_t len, msgsz;
    int alloc, master, ret;
    uint8_t *buf;

    REGINFO *infop = env->env_reginfo;
    ret = 0;
    alloc = 0;
    /*
     * There is a window where we have to set REP_RECOVER_PAGE when
     * we receive the update information to transition from getting
     * file information to getting page information.  However, that
     * thread does release and then reacquire mutexes.  So, we might
     * try re-requesting before the original thread can get curinfo
     * setup.  If curinfo isn't set up there is nothing to do.
     */
    if (rep->rep_curinfo_off == INVALID_ROFF)
        return 0;
    GET_CURINFO(rep, infop, curinfo);
    if (reqfp == NULL) {
        ret = __rep_finfo_alloc(env, curinfo, &tmpfp);
        if (ret != 0)
            return ret;
        alloc = 1;
    } else {
        t = *reqfp;
        tmpfp = &t;
    }

    /*
     * If we've never requested this page, then
     * request everything between it and the first
     * page we have.  If we have requested this page
     * then only request this record, not the entire gap.
     */
    uint32_t flags = 0;
    memset(&max_pg_dbt, 0, sizeof(max_pg_dbt));
    /*
     * If this is a PAGE_MORE and we're forcing then we want to
     * force the request to ask for the next page after this one.
     */
    if (fld_isset(gapflags, REP_GAP_FORCE))
        tmpfp->pgno++;
    else
        tmpfp->pgno = rep->rep_ready_pg;
    msgsz = __REP_FILEINFO_SIZE + tmpfp->dir.size + tmpfp->uid.size + tmpfp->info.size;
    {
        size_t alloc_num = 1;
        size_t alloc_size = msgsz;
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
        goto err;
    if (rep->rep_max_wait_pg == PGNO_INVALID ||
        fld_isset(gapflags, REP_GAP_FORCE | REP_GAP_REREQUEST)) {
        /*
         * Request the gap - set max to waiting_pg - 1 or if
         * there is no waiting_pg, just ask for one.
         */
        if (rep->rep_waiting_pg == PGNO_INVALID) {
            if (fld_isset(gapflags, REP_GAP_FORCE | REP_GAP_REREQUEST))
                rep->rep_max_wait_pg = curinfo->max_pgno;
            else
                rep->rep_max_wait_pg = rep->rep_ready_pg;
        } else {
            /*
             * If we're forcing, and waiting_pg is less than
             * the page we want to start this request at, then
             * we set max_wait_pg to the max pgno in the file.
             */
            if (fld_isset(gapflags, REP_GAP_FORCE) && rep->rep_waiting_pg < tmpfp->pgno)
                rep->rep_max_wait_pg = curinfo->max_pgno;
            else
                rep->rep_max_wait_pg = rep->rep_waiting_pg - 1;
        }
        tmpfp->max_pgno = rep->rep_max_wait_pg;
        /*
         * Gap requests are "new" and can go anywhere.
         */
        if (fld_isset(gapflags, REP_GAP_REREQUEST))
            flags = DB_REP_REREQUEST;
        else
            flags = DB_REP_ANYWHERE;
    } else {
        /*
         * Request 1 page - set max to ready_pg.
         */
        rep->rep_max_wait_pg = rep->rep_ready_pg;
        tmpfp->max_pgno = rep->rep_ready_pg;
        /*
         * If we're dropping to singletons, this is a rerequest.
         */
        flags = DB_REP_REREQUEST;
    }
    if ((master = rep->rep_master_id) != DB_EID_INVALID) {

        STAT_INC(env, rep, pg_request, rep->stat.st_pg_requested, master);
        /*
         * We need to request the pages, but we need to get the
         * new info into rep->finfo.  Assert that the sizes never
         * change.  The only thing this should do is change
         * the pgno field.  Everything else remains the same.
         */
        if (rep->rep_infoversion < DB_REPVERSION_53)
            /*
             * It is safe to cast to the old struct
             * because the first part of the current
             * struct matches the old struct.
             */
            ret = __rep_fileinfo_v6_marshal(env, rep->rep_infoversion, (__rep_fileinfo_v6_args *)tmpfp,
                                            buf, msgsz, &len);
        else
            ret = __rep_fileinfo_marshal(env, rep->rep_infoversion, tmpfp, buf, msgsz, &len);
        if (ret == 0) {
            dbt_init(&max_pg_dbt, buf, len);
            DB_ASSERT(env, len == max_pg_dbt.size);
            (void)__rep_send_message(env, master, REP_PAGE_REQ, NULL, &max_pg_dbt, 0, flags);
        }
    } else
        (void)__rep_send_message(env, DB_EID_BROADCAST, REP_MASTER_REQ, NULL, NULL, 0, 0);

    free(buf);
err:
    if (alloc)
        free(tmpfp);
    return ret;
}

/*
 * __rep_finfo_alloc -
 *	Allocate and initialize a fileinfo structure.
 */
int __rep_finfo_alloc(struct __env *env, __rep_fileinfo_args *rfpsrc, __rep_fileinfo_args **rfpp)
{
    __rep_fileinfo_args *rfp;
    int ret;

    /*
     * Allocate enough for the structure and the struct db_dbt data areas.
     */
    size_t size = sizeof(__rep_fileinfo_args) + rfpsrc->uid.size + rfpsrc->info.size + rfpsrc->dir.size;
    ret = __os_malloc(env, size, &rfp);
    if (ret != 0)
        return ret;

    /*
     * Copy the structure itself, and then set the struct db_dbt data pointers
     * to their space and copy the data itself as well.
     */
    memcpy(rfp, rfpsrc, sizeof(__rep_fileinfo_args));
    void *uidp = (uint8_t *)rfp + sizeof(__rep_fileinfo_args);
    rfp->uid.data = uidp;
    memcpy(uidp, rfpsrc->uid.data, rfpsrc->uid.size);

    void *infop = (uint8_t *)uidp + rfpsrc->uid.size;
    rfp->info.data = infop;
    memcpy(infop, rfpsrc->info.data, rfpsrc->info.size);

    void *dirp = (uint8_t *)infop + rfpsrc->info.size;
    if (rfpsrc->dir.size > 0) {
        rfp->dir.data = dirp;
        memcpy(dirp, rfpsrc->dir.data, rfpsrc->dir.size);
    } else
        rfp->dir.data = NULL;
    *rfpp = rfp;
    return ret;
}

/*
 * __rep_log_setup -
 *	We know our first LSN and need to reset the log subsystem
 *	to get our logs set up for the proper file.
 */
static int __rep_log_setup(struct __env *env, REP *rep, uint32_t file, uint32_t version, struct db_lsn *lsnp)
{
    struct db_lsn lsn;
    int ret;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_TXNREGION *region = mgr->reginfo.primary;

    /*
     * Set up the log starting at the file number of the first LSN we
     * need to get from the master.
     */
    LOG_SYSTEM_LOCK(env);
    if ((ret = __log_newfile(dblp, &lsn, file, version)) == 0 && lsnp != NULL)
        *lsnp = lsn;
    LOG_SYSTEM_UNLOCK(env);

    /*
     * We reset first_lsn to the lp->lsn.  We were given the LSN of
     * the checkpoint and we now need the LSN for the beginning of
     * the file, which __log_newfile conveniently set up for us
     * in lp->lsn.
     */
    rep->rep_first_lsn = lp->lsn;
    TXN_SYSTEM_LOCK(env);
    lsn_set_zero(&region->last_ckp);
    TXN_SYSTEM_UNLOCK(env);
    return ret;
}

/*
 * __rep_queue_filedone -
 *	Determine if we're really done getting the pages for a queue file.
 *	Queue is handled in several steps.
 *	1.  First we get the meta page only.
 *	2.  We use the meta-page information to figure out first and last
 *	    page numbers (and if queue wraps, first can be > last.
 *	3.  If first < last, we do a REP_PAGE_REQ for all pages.
 *	4.  If first > last, we REP_PAGE_REQ from first -> max page number.
 *	    Then we'll ask for page 1 -> last.
 *
 * This function can return several things:
 *	DB_REP_PAGEDONE - if we're done with this file.
 *	0 - if we're not done with this file.
 *	error - if we get an error doing some operations.
 *
 * This function will open a dbp handle to the queue file.  This is needed
 * by most of the QAM macros.  We'll open it on the first pass through
 * here and we'll close it whenever we decide we're done.
 */
static int __rep_queue_filedone(struct __env *env, DB_THREAD_INFO *ip, REP *rep, __rep_fileinfo_args *rfp)
{
#ifndef HAVE_QUEUE
    return (__db_no_queue_am(env));
#else
    db_pgno_t first, last;
    uint32_t flags;
    int empty, ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;
    ret = 0;
    struct db *queue_dbp = NULL;
    if (db_rep->queue_dbc == NULL) {
        /*
         * We need to do a sync here so that the open
         * can find the file and file id.
         */
        if ((ret = __memp_sync_int(env, NULL, 0, DB_SYNC_CACHE | DB_SYNC_INTERRUPT_OK, NULL,
                                   NULL)) != 0)
            goto out;
        ret = __db_create_internal(&queue_dbp, env, 0);
        if (ret != 0)
            goto out;
        flags = DB_NO_AUTO_COMMIT | (env_isset_flags(env, ENV_THREAD) ? DB_THREAD : 0);
        /*
         * We need to check whether this is in-memory so that we pass
         * the name correctly as either the file or the database name.
         */
        if ((ret = __db_open(queue_dbp, ip, NULL,
                             fld_isset(rfp->db_flags, DB_AM_INMEM) ? NULL : rfp->info.data,
                             fld_isset(rfp->db_flags, DB_AM_INMEM) ? rfp->info.data : NULL,
                             DB_QUEUE, flags, 0, PGNO_BASE_MD)) != 0)
            goto out;

        if ((ret = __db_cursor(queue_dbp, ip, NULL, &db_rep->queue_dbc, 0)) != 0)
            goto out;
    } else
        queue_dbp = db_rep->queue_dbc->dbp;

    ret = __queue_pageinfo(queue_dbp, &first, &last, &empty, 0, 0);
    if (ret != 0)
        goto out;
    RPRINT(env, (env, DB_VERB_REP_SYNC, "Queue fileinfo: first %lu, last %lu, empty %d",
                 (unsigned long)first, (unsigned long)last, empty));
    /*
     * We can be at the end of 3 possible states.
     * 1.  We have received the meta-page and now need to get the
     *     rest of the pages in the database.
     * 2.  We have received from first -> max_pgno.  We might be done,
     *     or we might need to ask for wrapped pages.
     * 3.  We have received all pages in the file.  We're done.
     */
    if (rfp->max_pgno == 0) {
        /*
         * We have just received the meta page.  Set up the next
         * pages to ask for and check if the file is empty.
         */
        if (empty)
            goto out;
        if (first > last) {
            rfp->max_pgno = QAM_RECNO_PAGE(db_rep->queue_dbc->dbp, UINT32_MAX);
        } else
            rfp->max_pgno = last;
        RPRINT(env, (env, DB_VERB_REP_SYNC, "Queue fileinfo: First req: first %lu, last %lu",
                     (unsigned long)first, (unsigned long)rfp->max_pgno));
        goto req;
    } else if (rfp->max_pgno != last) {
        /*
         * If max_pgno != last that means we're dealing with a
         * wrapped situation.  Request next batch of pages.
         * Set npages to 1 because we already have page 0, the
         * meta-page, now we need pages 1-max_pgno.
         */
        first = 1;
        rfp->max_pgno = last;
        RPRINT(env, (env, DB_VERB_REP_SYNC, "Queue fileinfo: Wrap req: first %lu, last %lu",
                     (unsigned long)first, (unsigned long)last));
req:
        /*
         * Since we're simulating a "gap" to resend new PAGE_REQ
         * for this file, we need to set waiting page to last + 1
         * so that we'll ask for all from ready_pg -> last.
         */
        rep->rep_npages = first;
        rep->rep_ready_pg = first;
        rep->rep_waiting_pg = rfp->max_pgno + 1;
        rep->rep_max_wait_pg = PGNO_INVALID;
        ret = __rep_pggap_req(env, rep, rfp, 0);
        return ret;
    }
    /*
     * max_pgno == last
     * If we get here, we have all the pages we need.
     * Close the dbp and return.
     */
out:
    if (db_rep->queue_dbc != NULL && (t_ret = __dbc_close(db_rep->queue_dbc)) != 0 && ret == 0)
        ret = t_ret;
    db_rep->queue_dbc = NULL;

    if (queue_dbp != NULL && (t_ret = __db_close(queue_dbp, NULL, DB_NOSYNC)) != 0 && ret == 0)
        ret = t_ret;
    if (ret == 0)
        ret = DB_REP_PAGEDONE;
    return ret;
#endif
}

int __rep_remove_init_file(struct __env *env)
{
    int ret;
    char *name;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;

    /*
     * If running in-memory replication, return without any file
     * operations.
     */
    if (fld_isset(rep->rep_config, REP_C_INMEM))
        return 0;

    /* Abbreviated internal init doesn't use an init file. */
    if (f_isset(rep->rep_flags, REP_F_ABBREVIATED))
        return 0;

    if ((ret = __db_appname(env, DB_APP_META, REP_INITNAME, NULL, &name)) != 0)
        return ret;
    (void)__os_unlink(env, name, 0);
    free(name);
    return 0;
}

/*
 * Checks for the existence of the internal init flag file.  If it exists, we
 * remove all logs and databases, and then remove the flag file.  This is
 * intended to force the internal init to start over again, and thus affords
 * protection against a client crashing during internal init.  This function
 * must be called before normal recovery in order to be properly effective.
 *
 * !!!
 * This function should only be called during initial set-up of the environment,
 * before various subsystems are initialized.  It doesn't rely on the
 * subsystems' code having been initialized, and it summarily deletes files "out
 * from under" them, which might disturb the subsystems if they were up.
 */
int __rep_reset_init(struct __env *env)
{
    DB_FH *fhp;
    struct db_dbt dbt;
    char *allocated_dir, *dir, *init_name;
    size_t cnt;
    uint32_t dbtvers, fvers, zero;
    uint8_t *next;
    int ret, t_ret;

    allocated_dir = NULL;
    __rep_update_args *rup = NULL;
    dbt.data = NULL;

    if ((ret = __db_appname(env, DB_APP_META, REP_INITNAME, NULL, &init_name)) != 0)
        return ret;

    if ((ret = __os_open(env, init_name, 0, DB_OSO_RDONLY, DB_MODE_600, &fhp)) != 0) {
        if (ret == ENOENT)
            ret = 0;
        goto out;
    }

    RPRINT(env, (env, DB_VERB_REP_SYNC, "Cleaning up interrupted internal init"));

    /* There are a few possibilities:
     *   1. no init file, or less than 1 full file list
     *   2. exactly one full file list
     *   3. more than one, less then a second full file list
     *   4. second file list in full
     *
     * In cases 2 or 4, we need to remove all logs, and then remove files
     * according to the (most recent) file list.  (In case 1 or 3, we don't
     * have to do anything.)
     *
     * The __rep_get_file_list function takes care of folding these cases
     * into two simple outcomes.
     *
     * As of 4.7, the first 4 bytes are 0.  Read the first 4 bytes now.
     * If they are non-zero it means we have an old-style init file.
     * Otherwise, pass the file version in to rep_get_file_list.
     */
    ret = __os_read(env, fhp, &zero, sizeof(zero), &cnt);
    if (ret != 0)
        goto out;
    /*
     * If we read successfully, but not enough, then unlink the file.
     */
    if (cnt != sizeof(zero))
        goto rm;
    if (zero != 0) {
        /*
         * Old style file.  We have to set fvers to the 4.6
         * version of the file and also rewind the file so
         * that __rep_get_file_list can read out the length itself.
         */
        ret = __os_seek(env, fhp, 0, 0, 0);
        if (ret != 0)
            goto out;
        fvers = REP_INITVERSION_46;
    } else if ((ret = __os_read(env, fhp, &fvers, sizeof(fvers), &cnt)) != 0)
        goto out;
    else if (cnt != sizeof(fvers))
        goto rm;
    ret = __rep_get_file_list(env, fhp, fvers, &dbtvers, &dbt);
    if ((t_ret = __os_closehandle(env, fhp)) != 0 || ret != 0) {
        if (ret == 0)
            ret = t_ret;
        goto out;
    }
    if (dbt.data == NULL) {
        /*
         * The init file did not end with an intact file list.  Since we
         * never start log/db removal without an intact file list
         * sync'ed to the init file, this must mean we don't have any
         * partial set of files to clean up.  So all we need to do is
         * remove the init file.
         */
        goto rm;
    }

    /* Remove all log files. */
    if (env->env_dbenv->db_log_dir == NULL)
        dir = env->env_db_home;
    else {
        if ((ret = __db_appname(env, DB_APP_NONE, env->env_dbenv->db_log_dir, NULL, &dir)) != 0)
            goto out;
        allocated_dir = dir;
    }

    if ((ret = __rep_remove_by_prefix(env, dir, LFPREFIX, sizeof(LFPREFIX) - 1, DB_APP_LOG)) != 0)
        goto out;

    /*
     * Remove databases according to the list, and queue extent files by
     * searching them out on a walk through the data_dir's.
     */
    ret = __rep_update_unmarshal(env, dbtvers, &rup, dbt.data, dbt.size, &next);
    if (ret != 0)
        goto out;
    ret = __rep_unlink_by_list(env, dbtvers, next, dbt.size, rup->num_files);
    if (ret != 0)
        goto out;

    /* Here, we've established that the file exists. */
rm:
    (void)__os_unlink(env, init_name, 0);
out:
    if (rup != NULL)
        free(rup);
    if (allocated_dir != NULL)
        free(allocated_dir);
    if (dbt.data != NULL)
        free(dbt.data);

    free(init_name);
    return ret;
}

/*
 * Reads the last fully intact file list from the init file.  If the file ends
 * with a partial list (or is empty), we're not interested in it.  Lack of a
 * full file list is indicated by a NULL dbt->data.  On success, the list is
 * returned in allocated space, which becomes the responsibility of the caller.
 *
 * The file format is a uint32_t buffer length, in native format, followed by
 * the file list itself, in the same format as in an UPDATE message (though
 * many parts of it in this case are meaningless).
 */
static int __rep_get_file_list(struct __env *env, DB_FH *fhp, uint32_t fvers, uint32_t *dbtvers, struct db_dbt *dbt)
{
#ifdef HAVE_REPLICATION_THREADS
    struct db_dbt mgrdbt;
#endif
    size_t cnt;
    int i, ret;

    /* At most 2 file lists: old and new. */
    *dbtvers = DB_REPVERSION_46;
    dbt->data = NULL;
    dbt->size = 0;
    uint32_t mvers = DB_REPVERSION_46;
    uint32_t length = 0;
#ifdef HAVE_REPLICATION_THREADS
    mgrdbt.data = NULL;
#endif
    for (i = 1; i <= 2; i++) {
        if (fvers >= REP_INITVERSION_47) {
            ret = __os_read(env, fhp, &mvers, sizeof(mvers), &cnt);
            if (ret != 0)
                goto err;
            if (cnt == 0 && dbt->data != NULL)
                break;
            if (cnt != sizeof(mvers))
                goto err;
        }
        ret = __os_read(env, fhp, &length, sizeof(length), &cnt);
        if (ret != 0)
            goto err;

        /*
         * Reaching the end here is fine, if we've been through at least
         * once already.
         */
        if (cnt == 0 && dbt->data != NULL)
            break;
        if (cnt != sizeof(length))
            goto err;

        ret = __os_realloc(env, (size_t)length, &dbt->data);
        if (ret != 0)
            goto err;

        if ((ret = __os_read(env, fhp, dbt->data, length, &cnt)) != 0 || cnt != (size_t)length)
            goto err;
    }

#ifdef HAVE_REPLICATION_THREADS
    if (i == 3) {
        ret = __os_read(env, fhp, &mgrdbt.size, sizeof(mgrdbt.size), &cnt);
        if (ret != 0)
            goto err;
        if (cnt == 0)
            goto absent;
        if (cnt != sizeof(mgrdbt.size))
            goto err;
        ret = __os_malloc(env, (size_t)mgrdbt.size, &mgrdbt.data);
        if (ret != 0)
            goto err;
        if ((ret = __os_read(env, fhp, mgrdbt.data, mgrdbt.size, &cnt)) != 0 &&
            cnt != (size_t)mgrdbt.size)
            goto err;
        /* Repmgr takes ownership of the allocated memory. */
        ret = __repmgr_init_restore(env, &mgrdbt);
        if (ret != 0)
            goto err;
    }
absent:
#endif

    *dbtvers = mvers;
    dbt->size = length;
    return 0;

err:
#ifdef HAVE_REPLICATION_THREADS
    if (mgrdbt.data != NULL)
        free(mgrdbt.data);
#endif
    /*
     * Note that it's OK to get here with a zero value in 'ret': it means we
     * read less than we expected, and dbt->data == NULL indicates to the
     * caller that we don't have an intact list.
     */
    if (dbt->data != NULL)
        free(dbt->data);
    dbt->data = NULL;
    return ret;
}

/*
 * Removes every file in a given directory that matches a given prefix.  Notice
 * how similar this is to __rep_walk_dir.
 */
static int __rep_remove_by_prefix(
    struct __env *env,
    const char *dir,
    const char *prefix,
    size_t pref_len,
    APPNAME appname) /* What kind of name. */
{
    char *namep, **names;
    int cnt, i, ret;

    ret = __os_dirlist(env, dir, 0, &names, &cnt);
    if (ret != 0)
        return ret;
    for (i = 0; i < cnt; i++) {
        if (strncmp(names[i], prefix, pref_len) == 0) {
            if ((ret = __db_appname(env, appname, names[i], NULL, &namep)) != 0)
                goto out;
            (void)__os_unlink(env, namep, 0);
            free(namep);
        }
    }
out:
    __os_dirfree(names, cnt);
    return ret;
}

/*
 * Removes database files according to the contents of a list.
 *
 * This function must support removal either during environment creation, or
 * when an internal init is reset in the middle.  This means it must work
 * regardless of whether underlying subsystems are initialized.  However, it may
 * assume that databases are not open.  That means there is no REP!
 */
static int __rep_unlink_by_list(struct __env *env, uint32_t version, uint8_t *files, uint32_t size,
    uint32_t count)
{
    char **ddir, *dir;
    int ret;

    DB_ENV *dbenv = env->env_dbenv;

    if ((ret = __rep_walk_filelist(env, version, files, size, count, __rep_unlink_file, NULL)) != 0)
        goto out;

    /* Notice how similar this code is to __rep_find_dbs. */
    if (dbenv->db_data_dir == NULL)
        ret = __rep_remove_by_prefix(env, env->env_db_home, QUEUE_EXTENT_PREFIX,
                                     sizeof(QUEUE_EXTENT_PREFIX) - 1, DB_APP_DATA);
    else {
        for (ddir = dbenv->db_data_dir; *ddir != NULL; ++ddir) {
            if ((ret = __db_appname(env, DB_APP_NONE, *ddir, NULL, &dir)) != 0)
                break;
            ret = __rep_remove_by_prefix(env, dir, QUEUE_EXTENT_PREFIX,
                                         sizeof(QUEUE_EXTENT_PREFIX) - 1, DB_APP_DATA);
            free(dir);
            if (ret != 0)
                break;
        }
    }

out:
    return ret;
}

static int __rep_unlink_file(struct __env *env, __rep_fileinfo_args *rfp,
    void *unused __attribute__((unused)))
{
    char *namep;
    int ret;


    if ((ret = __db_appname(env, DB_APP_DATA, rfp->info.data, NULL, &namep)) == 0) {
        (void)__os_unlink(env, namep, 0);
        free(namep);
    }
    return ret;
}

static int __rep_remove_by_list(struct __env *env, __rep_fileinfo_args *rfp,
    void *unused __attribute__((unused)))
{
    int ret;


    if ((ret = __rep_remove_file(env, rfp, NULL)) == ENOENT) {
        /*
         * If the file already doesn't exist, that's perfectly
         * OK.  This can easily happen if we're cleaning up an
         * interrupted internal init, and we only got part-way
         * through the list of files.
         */
        ret = 0;
    }
    return ret;
}

static int __rep_walk_filelist(struct __env *env, uint32_t version, uint8_t *files, uint32_t size,
    uint32_t count, FILE_WALK_FN *fn, void *arg)
{
    __rep_fileinfo_args *rfp, rf;
    uint8_t *next;

    int ret = 0;
    rfp = NULL;
    __rep_fileinfo_v6_args *rfpv6 = NULL;
    void *rffree = NULL;
    while (count-- > 0) {
        if (version < DB_REPVERSION_53) {
            /*
             * Build a current struct by copying in the older
             * version struct and then setting up the data_dir.
             * This is safe because all old fields are in the
             * same location in the current struct.
             */
            ret = __rep_fileinfo_v6_unmarshal(env, version, &rfpv6, files, size, &next);
            if (ret != 0)
                break;
            memcpy(&rf, rfpv6, sizeof(__rep_fileinfo_v6_args));
            rf.dir.data = NULL;
            rf.dir.size = 0;
            rfp = &rf;
            rffree = rfpv6;
        } else {
            ret = __rep_fileinfo_unmarshal(env, version, &rfp, files, size, &next);
            if (ret != 0)
                break;
            rffree = rfp;
        }
        size -= (uint32_t)(next - files);
        files = next;

        ret = (*fn)(env, rfp, arg);
        if (ret != 0)
            break;
        free(rffree);
        rfp = NULL;
        rfpv6 = NULL;
        rffree = NULL;
    }

    if (rffree != NULL)
        free(rffree);
    return ret;
}
