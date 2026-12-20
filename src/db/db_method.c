#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stdio.h>
#include <stdarg.h>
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

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/hash.h"
#include "dbinc/heap.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"
#include "dbinc_auto/xa_ext.h"
#include "dbinc/db_am.h"

static int __db_get_byteswapped(struct db *, int *);
static int __db_get_dbname(struct db *, const char **, const char **);
static DB_ENV *__db_get_env(struct db *);
static void __db_get_msgcall(struct db *, void (**)(const DB_ENV *, const char *));
static DB_MPOOLFILE *__db_get_mpf(struct db *);
static int __db_get_multiple(struct db *);
static int __db_get_transactional(struct db *);
static int __db_get_type(struct db *, DBTYPE *dbtype);
static int __db_init(struct db *, uint32_t);
static int __db_get_append_recno(struct db *, int (**)(struct db *, struct db_dbt *, db_recno_t));
static int __db_set_append_recno(struct db *, int (*)(struct db *, struct db_dbt *, db_recno_t));
static int __db_get_cachesize(struct db *, uint32_t *, uint32_t *, int *);
static int __db_set_cachesize(struct db *, uint32_t, uint32_t, int);
static int __db_get_create_dir(struct db *, const char **);
static int __db_set_create_dir(struct db *, const char *);
static int __db_get_dup_compare(struct db *, int (**)(struct db *, const struct db_dbt *, const struct db_dbt *));
static int __db_set_dup_compare(struct db *, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *));
static int __db_get_encrypt_flags(struct db *, uint32_t *);
static int __db_set_encrypt(struct db *, const char *, uint32_t);
static int __db_get_feedback(struct db *, void (**)(struct db *, int, int));
static int __db_set_feedback(struct db *, void (*)(struct db *, int, int));
static int __db_get_lk_exclusive(struct db *, int *, int *);
static int __db_set_lk_exclusive(struct db *, int);
static int __db_get_pagesize(struct db *, uint32_t *);
static int __db_set_paniccall(struct db *, void (*)(DB_ENV *, int));
static int __db_set_priority(struct db *, DB_CACHE_PRIORITY);
static int __db_get_priority(struct db *, DB_CACHE_PRIORITY *);
static void __db_get_errcall(struct db *, void (**)(const DB_ENV *, const char *, const char *));
static void __db_set_errcall(struct db *, void (*)(const DB_ENV *, const char *, const char *));
static void __db_get_errfile(struct db *, FILE **);
static void __db_set_errfile(struct db *, FILE *);
static void __db_get_errpfx(struct db *, const char **);
static void __db_set_errpfx(struct db *, const char *);
static void __db_set_msgcall(struct db *, void (*)(const DB_ENV *, const char *));
static void __db_get_msgfile(struct db *, FILE **);
static void __db_set_msgfile(struct db *, FILE *);
static int __db_get_assoc_flags(struct db *, uint32_t *);
static void __dbh_err(struct db *, int, const char *, ...);
static void __dbh_errx(struct db *, const char *, ...);

/*
 *	struct db constructor.
 *
 * EXTERN: int db_create (struct db **, DB_ENV *, uint32_t);
 */
int db_create(struct db **dbpp, DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    struct __env *env;
    int ret;

    ip = NULL;
    env = dbenv == NULL ? NULL : dbenv->env;

    /* Check for invalid function flags. */
    switch (flags) {
    case 0:
        break;
    case DB_XA_CREATE:
        if (dbenv != NULL) {
            __db_errx(
                env, DB_STR("0504", "XA applications may not specify an environment to db_create"));
            return EINVAL;
        }

        /*
         * If it's an XA database, open it within the XA environment,
         * taken from the global list of environments.  (When the XA
         * transaction manager called our xa_start() routine the
         * "current" environment was moved to the start of the list.
         */
        env = envq_first(&DB_GLOBAL(envq));
        if (env == NULL) {
            __db_errx(env, DB_STR("0505", "Cannot open XA database before XA is enabled"));
            return EINVAL;
        }
        break;
    default:
        return (__db_ferr(env, "db_create", 0));
    }

    if (env != NULL) {
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
    }

    /*
     * If we are opening an XA database, make sure we don't have a global XA
     * transaction running.
     */
    if (flags_isset(flags, DB_XA_CREATE)) {
        ret = xa_require_no_txn(ip);
        if (ret != 0)
            goto err;
    }

    ret = __db_create_internal(dbpp, env, flags);
err:
    if (env != NULL)
        env_leave(env, ip);

    return ret;
}

/*
 *	struct db constructor internal routine.
 */
int __db_create_internal(struct db **dbpp, struct __env *env, uint32_t flags)
{
    struct db *dbp;
    DB_ENV *dbenv;
    int ret;

    *dbpp = NULL;

    /* If we don't have an environment yet, allocate a local one. */
    if (env == NULL) {
        if ((ret = db_env_create(&dbenv, 0)) != 0)
            return ret;
        env = dbenv->env;
        env_set_flags(env, ENV_DBLOCAL);
    } else
        dbenv = env->env_dbenv;

    /* Allocate and initialize the struct db handle. */
    dbp = calloc(1, sizeof(*dbp));
    ret = 0;
    if (dbp == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(*dbp)));
        goto err;
    }

    dbp->dbenv = env->env_dbenv;
    dbp->env = env;
    ret = __db_init(dbp, flags);
    if (ret != 0)
        goto err;

    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_lock(env, env->env_mtx_dblist, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    ++env->env_db_ref;
    if ((env->env_mtx_dblist) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_dblist) != 0)
        return DB_RUNRECOVERY;

    /*
     * Set the replication timestamp; it's 0 if we're not in a replicated
     * environment.  Don't acquire a lock to read the value, even though
     * it's opaque: all we check later is value equality, nothing else.
     */
    dbp->timestamp = env_rep_on(env) ? ((REGENV *)env->env_reginfo->primary)->rep_timestamp : 0;
    /*
     * Set the replication generation number for fid management; valid
     * replication generations start at 1.  Don't acquire a lock to
     * read the value.  All we check later is value equality.
     */
    DB_REP *db_rep = env->env_rep_handle;
    dbp->fid_gen = env_rep_on(env) ? ((REP *)db_rep->region)->rep_gen : 0;

    /* Open a backing DB_MPOOLFILE handle in the memory pool. */
    ret = __memp_fcreate(env, &dbp->mpf);
    if (ret != 0)
        goto err;

    dbp->type = DB_UNKNOWN;

    *dbpp = dbp;
    return 0;

err:
    if (dbp != NULL) {
        /*
         * Free the access-method-specific handle state (bt_internal,
         * h_internal, q_internal, ...) that the __{bam,ham,heap,qam}_
         * db_create calls above may already have allocated before a later
         * failure on this path.  The close routines are NULL-safe (they
         * no-op when their *_internal is unset), so this is safe whether
         * or not each was reached.  Without this the handle's AM state
         * leaks -- *dbpp is left NULL, so the caller cannot free it either.
         */
        (void)__bam_db_close(dbp);
        (void)__ham_db_close(dbp);
        (void)__heap_db_close(dbp);
        (void)__qam_db_close(dbp, 0);
        if (dbp->mpf != NULL)
            (void)__memp_fclose(dbp->mpf, 0);
        free(dbp);
    }

    if (dbp != NULL && env_isset_flags(env, ENV_DBLOCAL))
        (void)__env_close(dbp->dbenv, 0);

    return ret;
}

/*
 *	Initialize a struct db structure.
 */
static int __db_init(struct db *dbp, uint32_t flags __attribute__((unused)))
{
    int ret;

    dbp->locker = NULL;
    dbp->alt_close = NULL;
    lock_init(&dbp->handle_lock);

    {
        uint32_t cqi;

        for (cqi = 0; cqi < DB_CURSOR_NPART; cqi++) {
            dbp->cq_parts[cqi].mutex = MUTEX_INVALID;
            cq_free_init(&dbp->cq_parts[cqi].free_queue);
            cq_active_init(&dbp->cq_parts[cqi].active_queue);
        }
    }
    cq_join_init(&dbp->join_queue);
    LIST_INIT(&dbp->s_secondaries);

    fld_set(&(dbp->am_ok), DB_OK_BTREE | DB_OK_HASH | DB_OK_HEAP | DB_OK_QUEUE | DB_OK_RECNO);

    /* struct db PUBLIC HANDLE LIST BEGIN */
    dbp->associate = __db_associate_pp;
    dbp->associate_foreign = __db_associate_foreign_pp;
    dbp->close = __db_close_pp;
    dbp->compact = __db_compact_pp;
    dbp->cursor = __db_cursor_pp;
    dbp->del = __db_del_pp;
    dbp->dump = __db_dump_pp;
    dbp->err = __dbh_err;
    dbp->errx = __dbh_errx;
    dbp->exists = __db_exists;
    dbp->fd = __db_fd_pp;
    dbp->get = __db_get_pp;
    dbp->get_append_recno = __db_get_append_recno;
    dbp->get_assoc_flags = __db_get_assoc_flags;
    dbp->get_byteswapped = __db_get_byteswapped;
    dbp->get_cachesize = __db_get_cachesize;
    dbp->get_create_dir = __db_get_create_dir;
    dbp->get_dbname = __db_get_dbname;
    dbp->get_dup_compare = __db_get_dup_compare;
    dbp->get_encrypt_flags = __db_get_encrypt_flags;
    dbp->get_env = __db_get_env;
    dbp->get_errcall = __db_get_errcall;
    dbp->get_errfile = __db_get_errfile;
    dbp->get_errpfx = __db_get_errpfx;
    dbp->get_feedback = __db_get_feedback;
    dbp->get_flags = __db_get_flags;
    dbp->get_lorder = __db_get_lorder;
    dbp->get_mpf = __db_get_mpf;
    dbp->get_msgcall = __db_get_msgcall;
    dbp->get_msgfile = __db_get_msgfile;
    dbp->get_multiple = __db_get_multiple;
    dbp->get_open_flags = __db_get_open_flags;
    dbp->get_partition_dirs = __partition_get_dirs;
    dbp->get_partition_callback = __partition_get_callback;
    dbp->get_partition_keys = __partition_get_keys;
    dbp->get_pagesize = __db_get_pagesize;
    dbp->get_priority = __db_get_priority;
    dbp->get_transactional = __db_get_transactional;
    dbp->get_type = __db_get_type;
    dbp->join = __db_join_pp;
    dbp->key_range = __db_key_range_pp;
    dbp->get_lk_exclusive = __db_get_lk_exclusive;
    dbp->set_lk_exclusive = __db_set_lk_exclusive;
    dbp->open = __db_open_pp;
    dbp->pget = __db_pget_pp;
    dbp->put = __db_put_pp;
    dbp->remove = __db_remove_pp;
    dbp->rename = __db_rename_pp;
    dbp->set_append_recno = __db_set_append_recno;
    dbp->set_cachesize = __db_set_cachesize;
    dbp->set_create_dir = __db_set_create_dir;
    dbp->set_dup_compare = __db_set_dup_compare;
    dbp->set_encrypt = __db_set_encrypt;
    dbp->set_errcall = __db_set_errcall;
    dbp->set_errfile = __db_set_errfile;
    dbp->set_errpfx = __db_set_errpfx;
    dbp->set_feedback = __db_set_feedback;
    dbp->set_flags = __db_set_flags;
    dbp->set_lorder = __db_set_lorder;
    dbp->set_msgcall = __db_set_msgcall;
    dbp->set_msgfile = __db_set_msgfile;
    dbp->set_pagesize = __db_set_pagesize;
    dbp->set_paniccall = __db_set_paniccall;
    dbp->set_partition = __partition_set;
    dbp->set_partition_dirs = __partition_set_dirs;
    dbp->set_priority = __db_set_priority;
    dbp->sort_multiple = __db_sort_multiple;
    dbp->stat = __db_stat_pp;
    dbp->stat_print = __db_stat_print_pp;
    dbp->sync = __db_sync_pp;
    dbp->truncate = __db_truncate_pp;
    dbp->upgrade = __db_upgrade_pp;
    dbp->verify = __db_verify_pp;
    /* struct db PUBLIC HANDLE LIST END */

    /* Access method specific. */
    ret = __bam_db_create(dbp);
    if (ret != 0)
        return ret;
    ret = __ham_db_create(dbp);
    if (ret != 0)
        return ret;
    ret = __heap_db_create(dbp);
    if (ret != 0)
        return ret;
    ret = __qam_db_create(dbp);
    if (ret != 0)
        return ret;

    return 0;
}

/*
 *	Error if an unreasonable method is called.
 */
int __dbh_am_chk(struct db *dbp, uint32_t flags)
{
    /*
     * We start out allowing any access methods to be called, and as the
     * application calls the methods the options become restricted.  The
     * idea is to quit as soon as an illegal method combination is called.
     */
    if ((flags_isset(flags, DB_OK_BTREE) && fld_isset(dbp->am_ok, DB_OK_BTREE)) ||
        (flags_isset(flags, DB_OK_HASH) && fld_isset(dbp->am_ok, DB_OK_HASH)) ||
        (flags_isset(flags, DB_OK_HEAP) && fld_isset(dbp->am_ok, DB_OK_HEAP)) ||
        (flags_isset(flags, DB_OK_QUEUE) && fld_isset(dbp->am_ok, DB_OK_QUEUE)) ||
        (flags_isset(flags, DB_OK_RECNO) && fld_isset(dbp->am_ok, DB_OK_RECNO))) {
        fld_clear(&(dbp->am_ok), ~flags);
        return 0;
    }

    __db_errx(
        dbp->env,
        DB_STR("0506", "call implies an access method which is inconsistent with previous calls"));
    return EINVAL;
}

/*
 *	Db.err method.
 */
static void
__dbh_err(struct db *dbp, int error, const char *fmt, ...)
{
    /* Message with error string, to stderr by default. */
    va_list ap;
    va_start(ap, fmt);
    db_real_err(dbp->dbenv, error, DB_ERROR_SET, 1, fmt, ap);
    va_end(ap);
}

/*
 *	Db.errx method.
 */
static void
__dbh_errx(struct db *dbp, const char *fmt, ...)
{
    /* Message without error string, to stderr by default. */
    va_list ap;
    va_start(ap, fmt);
    db_real_err(dbp->dbenv, 0, DB_ERROR_NOT_SET, 1, fmt, ap);
    va_end(ap);
}

/*
 *	Return if database requires byte swapping.
 */
static int __db_get_byteswapped(struct db *dbp, int *isswapped)
{
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->get_byteswapped");

    *isswapped = f_isset(dbp->flags, DB_AM_SWAP) ? 1 : 0;
    return 0;
}

/*
 *	Get the name of the database as passed to struct db->open.
 */
static int __db_get_dbname(struct db *dbp, const char **fnamep, const char **dnamep)
{
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->get_dbname");

    if (fnamep != NULL)
        *fnamep = dbp->fname;
    if (dnamep != NULL)
        *dnamep = dbp->dname;
    return 0;
}

/*
 *	Get the DB_ENV handle that was passed to db_create.
 */
static DB_ENV *__db_get_env(struct db *dbp)
{
    return dbp->dbenv;
}

/*
 *	Get the underlying DB_MPOOLFILE handle.
 */
static DB_MPOOLFILE *__db_get_mpf(struct db *dbp)
{
    return dbp->mpf;
}

/*
 * get_multiple --
 *	Return whether this struct db handle references a physical file with multiple
 *	databases.
 */
static int __db_get_multiple(struct db *dbp)
{
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->get_multiple");

    /*
     * Only return TRUE if the handle is for the master database, not for
     * any subdatabase in the physical file.  If it's a Btree, with the
     * subdatabases flag set, and the meta-data page has the right value,
     * return TRUE.  (We don't need to check it's a Btree, I suppose, but
     * it doesn't hurt.)
     */
    return (dbp->type == DB_BTREE && f_isset(dbp->flags, DB_AM_SUBDB) && dbp->meta_pgno == PGNO_BASE_MD
                ? 1
                : 0);
}

/*
 * get_transactional --
 *	Return whether this database was created in a transaction.
 */
static int __db_get_transactional(struct db *dbp)
{
    return (f_isset(dbp->flags, DB_AM_TXN) ? 1 : 0);
}

/*
 *	Return type of underlying database.
 */
static int __db_get_type(struct db *dbp, DBTYPE *dbtype)
{
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->get_type");

    *dbtype = dbp->type;
    return 0;
}

/*
 *	Get record number append routine.
 */
static int __db_get_append_recno(struct db *dbp, int (**funcp)(struct db *, struct db_dbt *, db_recno_t))
{
    DB_ILLEGAL_METHOD(dbp, DB_OK_QUEUE | DB_OK_RECNO);
    if (funcp)
        *funcp = dbp->db_append_recno;

    return 0;
}
/*
 *	Set record number append routine.
 */
static int __db_set_append_recno(struct db *dbp, int (*func)(struct db *, struct db_dbt *, db_recno_t))
{
    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_append_recno");
    DB_ILLEGAL_METHOD(dbp, DB_OK_QUEUE | DB_OK_RECNO);

    dbp->db_append_recno = func;

    return 0;
}

/*
 *	Get underlying cache size.
 */
static int __db_get_cachesize(struct db *dbp, uint32_t *cache_gbytesp, uint32_t *cache_bytesp,
    int *ncachep)
{
    DB_ILLEGAL_IN_ENV(dbp, "struct db->get_cachesize");

    return (__memp_get_cachesize(dbp->dbenv, cache_gbytesp, cache_bytesp, ncachep));
}

/*
 *	Set underlying cache size.
 */
static int __db_set_cachesize(struct db *dbp, uint32_t cache_gbytes, uint32_t cache_bytes, int ncache)
{
    DB_ILLEGAL_IN_ENV(dbp, "struct db->set_cachesize");
    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_cachesize");

    return (__memp_set_cachesize(dbp->dbenv, cache_gbytes, cache_bytes, ncache));
}

static int __db_set_create_dir(struct db *dbp, const char *dir)
{
    int i;

    DB_ENV *dbenv = dbp->dbenv;

    for (i = 0; i < dbenv->data_next; i++)
        if (strcmp(dir, dbenv->db_data_dir[i]) == 0)
            break;

    if (i == dbenv->data_next) {
        __db_errx(dbp->env, DB_STR_A("0507", "Directory %s not in environment list.", "%s"), dir);
        return EINVAL;
    }

    dbp->dirname = dbenv->db_data_dir[i];
    return 0;
}

static int __db_get_create_dir(struct db *dbp, const char **dirp)
{
    *dirp = dbp->dirname;
    return 0;
}

/*
 *	Get duplicate comparison routine.
 */
static int __db_get_dup_compare(struct db *dbp, int (**funcp)(struct db *, const struct db_dbt *, const struct db_dbt *))
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE | DB_OK_HASH);

    if (funcp != NULL) {
#ifdef HAVE_COMPRESSION
        if (DB_IS_COMPRESSED(dbp)) {
            *funcp = ((BTREE *)dbp->bt_internal)->compress_dup_compare;
        } else
#endif
            *funcp = dbp->dup_compare;
    }

    return 0;
}

/*
 *	Set duplicate comparison routine.
 */
static int __db_set_dup_compare(struct db *dbp, int (*func)(struct db *, const struct db_dbt *, const struct db_dbt *))
{
    int ret;

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_dup_compare");
    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE | DB_OK_HASH);

    if ((ret = __db_set_flags(dbp, DB_DUPSORT)) != 0)
        return ret;

#ifdef HAVE_COMPRESSION
    if (DB_IS_COMPRESSED(dbp)) {
        dbp->dup_compare = __bam_compress_dupcmp;
        ((BTREE *)dbp->bt_internal)->compress_dup_compare = func;
    } else
#endif
        dbp->dup_compare = func;

    return 0;
}

static int __db_get_encrypt_flags(struct db *dbp, uint32_t *flagsp)
{
    DB_ILLEGAL_IN_ENV(dbp, "struct db->get_encrypt_flags");

    return (__env_get_encrypt_flags(dbp->dbenv, flagsp));
}

/*
 *	Set database passwd.
 */
static int __db_set_encrypt(struct db *dbp, const char *passwd, uint32_t flags)
{
    int ret;

    DB_ILLEGAL_IN_ENV(dbp, "struct db->set_encrypt");
    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_encrypt");

    ret = __env_set_encrypt(dbp->dbenv, passwd, flags);
    if (ret != 0)
        return ret;

    /*
     * In a real env, this gets initialized with the region.  In a local
     * env, we must do it here.
     */
    DB_CIPHER *db_cipher = dbp->env->env_crypto_handle;
    if (!f_isset(db_cipher->flags, CIPHER_ANY) && (ret = db_cipher->init(dbp->env, db_cipher)) != 0)
        return ret;

    return (__db_set_flags(dbp, DB_ENCRYPT));
}

static void __db_get_errcall(struct db *dbp, void (**errcallp)(const DB_ENV *, const char *, const char *))
{
    __env_get_errcall(dbp->dbenv, errcallp);
}

static void __db_set_errcall(struct db *dbp, void (*errcall)(const DB_ENV *, const char *, const char *))
{
    __env_set_errcall(dbp->dbenv, errcall);
}

static void __db_get_errfile(struct db *dbp, FILE **errfilep)
{
    __env_get_errfile(dbp->dbenv, errfilep);
}

static void __db_set_errfile(struct db *dbp, FILE *errfile)
{
    __env_set_errfile(dbp->dbenv, errfile);
}

static void __db_get_errpfx(struct db *dbp, const char **errpfxp)
{
    __env_get_errpfx(dbp->dbenv, errpfxp);
}

static void __db_set_errpfx(struct db *dbp, const char *errpfx)
{
    __env_set_errpfx(dbp->dbenv, errpfx);
}

static int __db_get_feedback(struct db *dbp, void (**feedbackp)(struct db *, int, int))
{
    if (feedbackp != NULL)
        *feedbackp = dbp->db_feedback;
    return 0;
}

static int __db_set_feedback(struct db *dbp, void (*feedback)(struct db *, int, int))
{
    dbp->db_feedback = feedback;
    return 0;
}

static int __db_get_lk_exclusive(struct db *dbp, int *onoff, int *nowait)
{
    *onoff = (f2_isset(dbp, DB2_AM_EXCL) ? 1 : 0);
    *nowait = (f2_isset(dbp, DB2_AM_NOWAIT) ? 1 : 0);
    return 0;
}

static int __db_set_lk_exclusive(struct db *dbp, int nowait)
{
    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_lk_exclusive");

    f2_clear(dbp, DB2_AM_NOWAIT);
    f2_set(dbp, (nowait ? DB2_AM_NOWAIT | DB2_AM_EXCL : DB2_AM_EXCL));
    return 0;
}

/*
 *	Maps between public and internal flag values.
 *      This function doesn't check for validity, so it can't fail.
 */
static void __db_map_flags(uint32_t *inflagsp, uint32_t *outflagsp)
{
    if (fld_isset(*inflagsp, DB_CHKSUM)) {
        fld_set(&(*outflagsp), DB_AM_CHKSUM);
        fld_clear(&(*inflagsp), DB_CHKSUM);
    }
    if (fld_isset(*inflagsp, DB_ENCRYPT)) {
        fld_set(&(*outflagsp), DB_AM_ENCRYPT | DB_AM_CHKSUM);
        fld_clear(&(*inflagsp), DB_ENCRYPT);
    }
    if (fld_isset(*inflagsp, DB_TXN_NOT_DURABLE)) {
        fld_set(&(*outflagsp), DB_AM_NOT_DURABLE);
        fld_clear(&(*inflagsp), DB_TXN_NOT_DURABLE);
    }
}

static int __db_get_assoc_flags(struct db *dbp, uint32_t *flagsp)
{
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->get_assoc_flags");

    *flagsp = dbp->s_assoc_flags;
    return 0;
}

/*
 *	The struct db->get_flags method.
 */
int __db_get_flags(struct db *dbp, uint32_t *flagsp)
{
    static const uint32_t db_flags[] = {
        DB_CHKSUM,  DB_DUP,      DB_DUPSORT,     DB_ENCRYPT,
#ifdef HAVE_QUEUE
        DB_INORDER,
#endif
        DB_RECNUM,  DB_RENUMBER, DB_REVSPLITOFF, DB_SNAPSHOT, DB_TXN_NOT_DURABLE, 0};
    uint32_t f, flags, mapped_flag;
    int i;

    flags = 0;
    for (i = 0; (f = db_flags[i]) != 0; i++) {
        mapped_flag = 0;
        __db_map_flags(&f, &mapped_flag);
        __bam_map_flags(dbp, &f, &mapped_flag);
        __ram_map_flags(dbp, &f, &mapped_flag);
#ifdef HAVE_QUEUE
        __qam_map_flags(dbp, &f, &mapped_flag);
#endif
        DB_ASSERT(dbp->env, f == 0);
        if (f_isset(dbp->flags, mapped_flag) == mapped_flag)
            flags_set(&flags, db_flags[i]);
    }

    *flagsp = flags;
    return 0;
}

/*
 *	struct db->set_flags.
 */
int __db_set_flags(struct db *dbp, uint32_t flags)
{
    int ret;

    struct __env *env = dbp->env;

    if (flags_isset(flags, DB_ENCRYPT) && !env_crypto_on(env)) {
        __db_errx(env, DB_STR("0508", "Database environment not configured for encryption"));
        return EINVAL;
    }
    if (flags_isset(flags, DB_TXN_NOT_DURABLE) && !env_txn_on(env))
        return __env_not_config(env, "DB_NOT_DURABLE", DB_INIT_TXN);

    __db_map_flags(&flags, &dbp->flags);

    ret = __bam_set_flags(dbp, &flags);
    if (ret != 0)
        return ret;
    ret = __ram_set_flags(dbp, &flags);
    if (ret != 0)
        return ret;
#ifdef HAVE_QUEUE
    ret = __qam_set_flags(dbp, &flags);
    if (ret != 0)
        return ret;
#endif

    return (flags == 0 ? 0 : __db_ferr(env, "struct db->set_flags", 0));
}

/*
 *	Get whether lorder is swapped or not.
 */
int __db_get_lorder(struct db *dbp, int *db_lorderp)
{
    int ret;

    /* Flag if the specified byte order requires swapping. */
    switch (ret = __db_byteorder(dbp->env, 1234)) {
    case 0:
        *db_lorderp = f_isset(dbp->flags, DB_AM_SWAP) ? 4321 : 1234;
        break;
    case DB_SWAPBYTES:
        *db_lorderp = f_isset(dbp->flags, DB_AM_SWAP) ? 1234 : 4321;
        break;
    default:
        return ret;
        /* NOTREACHED */
    }

    return 0;
}

/*
 *	Set whether lorder is swapped or not.
 */
int __db_set_lorder(struct db *dbp, int db_lorder)
{
    int ret;

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_lorder");

    /* Flag if the specified byte order requires swapping. */
    switch (ret = __db_byteorder(dbp->env, db_lorder)) {
    case 0:
        f_clear(&dbp->flags, DB_AM_SWAP);
        break;
    case DB_SWAPBYTES:
        f_set(&dbp->flags, DB_AM_SWAP);
        break;
    default:
        return ret;
        /* NOTREACHED */
    }
    return 0;
}

static void __db_get_msgcall(struct db *dbp, void (**msgcallp)(const DB_ENV *, const char *))
{
    __env_get_msgcall(dbp->dbenv, msgcallp);
}

static void __db_set_msgcall(struct db *dbp, void (*msgcall)(const DB_ENV *, const char *))
{
    __env_set_msgcall(dbp->dbenv, msgcall);
}

static void __db_get_msgfile(struct db *dbp, FILE **msgfilep)
{
    __env_get_msgfile(dbp->dbenv, msgfilep);
}

static void __db_set_msgfile(struct db *dbp, FILE *msgfile)
{
    __env_set_msgfile(dbp->dbenv, msgfile);
}

static int __db_get_pagesize(struct db *dbp, uint32_t *db_pagesizep)
{
    *db_pagesizep = dbp->pgsize;
    return 0;
}

/*
 *	struct db->set_pagesize
 */
int __db_set_pagesize(struct db *dbp, uint32_t db_pagesize)
{
    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_pagesize");

    if (db_pagesize < DB_MIN_PGSIZE) {
        __db_errx(dbp->env, DB_STR_A("0509", "page sizes may not be smaller than %lu", "%lu"),
                  (unsigned long)DB_MIN_PGSIZE);
        return EINVAL;
    }
    if (db_pagesize > DB_MAX_PGSIZE) {
        __db_errx(dbp->env, DB_STR_A("0510", "page sizes may not be larger than %lu", "%lu"),
                  (unsigned long)DB_MAX_PGSIZE);
        return EINVAL;
    }

    /*
     * We don't want anything that's not a power-of-2, as we rely on that
     * for alignment of various types on the pages.
     */
    if (!is_power_of_two_or_zero(db_pagesize)) {
        __db_errx(dbp->env, DB_STR("0511", "page sizes must be a power-of-2"));
        return EINVAL;
    }

    /*
     * XXX
     * Should we be checking for a page size that's not a multiple of 512,
     * so that we never try and write less than a disk sector?
     */
    dbp->pgsize = db_pagesize;

    return 0;
}

static int __db_set_paniccall(struct db *dbp, void (*paniccall)(DB_ENV *, int))
{
    return (__env_set_paniccall(dbp->dbenv, paniccall));
}

static int __db_set_priority(struct db *dbp, DB_CACHE_PRIORITY priority)
{
    dbp->priority = priority;
    return 0;
}

static int __db_get_priority(struct db *dbp, DB_CACHE_PRIORITY *priority)
{
    if (dbp->priority == DB_PRIORITY_UNCHANGED)
        return (__memp_get_priority(dbp->mpf, priority));
    else
        *priority = dbp->priority;

    return 0;
}
