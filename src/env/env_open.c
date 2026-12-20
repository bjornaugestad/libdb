#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_version.h"
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

static int __env_open_arg(DB_ENV *, uint32_t);
static int __file_handle_cleanup(struct __env *);

/*
 *	Return legacy version information, including struct db Major Version,
 *	struct db Minor Version, and struct db Patch/Build numbers.
 *
 * EXTERN: char *db_version (int *, int *, int *);
 */
char *db_version(int *majverp, int *minverp, int *patchp)
{
    if (majverp != NULL)
        *majverp = DB_VERSION_MAJOR;
    if (minverp != NULL)
        *minverp = DB_VERSION_MINOR;
    if (patchp != NULL)
        *patchp = DB_VERSION_PATCH;
    return ((char *)DB_VERSION_STRING);
}

/*
 *	Return complete version information, including Oracle Family,
 *	Oracle Release, struct db Major Version, struct db Minor Version, and struct db
 *	Patch/Build numbers.
 *
 * EXTERN: char *db_full_version (int *, int *, int *, int *, int *);
 */
char *db_full_version(int *familyp, int *releasep, int *majverp, int *minverp, int *patchp)
{
    if (familyp != NULL)
        *familyp = DB_VERSION_FAMILY;
    if (releasep != NULL)
        *releasep = DB_VERSION_RELEASE;
    if (majverp != NULL)
        *majverp = DB_VERSION_MAJOR;
    if (minverp != NULL)
        *minverp = DB_VERSION_MINOR;
    if (patchp != NULL)
        *patchp = DB_VERSION_PATCH;
    return ((char *)DB_VERSION_FULL_STRING);
}

/*
 *	DB_ENV->open pre/post processing.
 */
int __env_open_pp(DB_ENV *dbenv, const char *db_home, uint32_t flags, int mode)
{
    int ret;

    struct __env *env = dbenv->env;
    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->open", 1);

#undef OKFLAGS
#define OKFLAGS                                                                                    \
    (DB_CREATE | DB_FAILCHK | DB_FAILCHK_ISALIVE | DB_INIT_CDB | DB_INIT_LOCK | DB_INIT_LOG |      \
     DB_INIT_MPOOL | DB_INIT_REP | DB_INIT_TXN | DB_LOCKDOWN | DB_NO_CHECKPOINT | DB_PRIVATE |     \
     DB_RECOVER | DB_RECOVER_FATAL | DB_REGISTER | DB_SYSTEM_MEM | DB_THREAD | DB_USE_ENVIRON |    \
     DB_USE_ENVIRON_ROOT)
#undef OKFLAGS_CDB
#define OKFLAGS_CDB                                                                                \
    (DB_CREATE | DB_INIT_CDB | DB_INIT_MPOOL | DB_LOCKDOWN | DB_PRIVATE | DB_SYSTEM_MEM |          \
     DB_THREAD | DB_USE_ENVIRON | DB_USE_ENVIRON_ROOT)

    if ((ret = __db_fchk(env, "DB_ENV->open", flags, OKFLAGS)) != 0)
        return ret;
    if ((ret = __db_fcchk(env, "DB_ENV->open", flags, DB_INIT_CDB, ~OKFLAGS_CDB)) != 0)
        return ret;


    return (__env_open(dbenv, db_home, flags, mode));
}

/*
 *	DB_ENV->open.
 */
int __env_open(DB_ENV *dbenv, const char *db_home, uint32_t flags, int mode)
{
    int register_recovery, ret, t_ret;

    DB_THREAD_INFO *ip = NULL;
    struct __env *env = dbenv->env;
    register_recovery = 0;

    /* Initial configuration. */
    ret = __env_config(dbenv, db_home, &flags, mode);
    if (ret != 0)
        return ret;

    /*
     * Save the DB_ENV handle's configuration flags as set by user-called
     * configuration methods and the environment directory's DB_CONFIG
     * file.  If we use this DB_ENV structure to recover the existing
     * environment or to remove an environment we created after failure,
     * we'll restore the DB_ENV flags to these values.
     */
    uint32_t orig_flags = dbenv->flags;

    /* Check open flags. */
    ret = __env_open_arg(dbenv, flags);
    if (ret != 0)
        return ret;

    /*
     * If we're going to register with the environment, that's the first
     * thing we do.
     */
    if (flags_isset(flags, DB_REGISTER)) {
        /*
         * Through the SQL interface (btree.c) we set
         * DB_FAILCHK_ISALIVE.  When set, we want to run failchk
         * if a recovery is needed. Set up the infrastructure to run
         * it.   SQL applications have no way to specify the thread
         * count or an isalive, so force it here. Failchk is run
         * inside of register code.
         */
        if (flags_isset(flags, DB_FAILCHK_ISALIVE)) {
            (void)__env_set_thread_count(dbenv, 50);
            dbenv->is_alive = __envreg_isalive;
        }

        ret = __envreg_register(env, &register_recovery, flags);
        if (ret != 0)
            goto err;
        if (register_recovery) {
            if (!flags_isset(flags, DB_RECOVER)) {
                __db_errx(env,
                          DB_STR("1567",
                                 "The DB_RECOVER flag was not specified, and recovery is needed"));
                ret = DB_RUNRECOVERY;
                goto err;
            }
        } else
            flags_clear(&flags, DB_RECOVER);
    }

    /*
     * If we're doing recovery, destroy the environment so that we create
     * all the regions from scratch.  The major concern I have is if the
     * application stomps the environment with a rogue pointer.  We have
     * no way of detecting that, and we could be forced into a situation
     * where we start up and then crash, repeatedly.
     *
     * We do not check any flags like DB_PRIVATE before calling remove.
     * We don't care if the current environment was private or not, we
     * want to remove files left over for any reason, from any session.
     */
retry:
    if (flags_isset(flags, DB_RECOVER | DB_RECOVER_FATAL))
#ifdef HAVE_REPLICATION
        if ((ret = __rep_reset_init(env)) != 0 || (ret = __env_remove_env(env)) != 0 ||
#else
        if ((ret = __env_remove_env(env)) != 0 ||
#endif
            (ret = __env_refresh(dbenv, orig_flags, 0)) != 0)
            goto err;

    ret = __env_attach_regions(dbenv, flags, orig_flags, 1);
    if (ret != 0)
        goto err;

    /*
     * After attached to env, run failchk if not doing register
     * recovery.  Not providing this option with the DB_FAILCHK_ISALIVE
     * flag.
     */
    if (flags_isset(flags, DB_FAILCHK) && !register_recovery) {
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        ret = __env_failchk_int(dbenv);
        if (ret != 0)
            goto err;
        env_leave(env, ip);
    }

err:
    if (ret != 0)
        (void)__env_refresh(dbenv, orig_flags, 0);

    if (register_recovery) {
        /*
         * If recovery succeeded, release our exclusive lock, other
         * processes can now proceed.
         *
         * If recovery failed, unregister now and let another process
         * clean up.
         */
        if (ret == 0 && (t_ret = __envreg_xunlock(env)) != 0)
            ret = t_ret;
        if (ret != 0)
            (void)__envreg_unregister(env, 1);
    }

    /*
     * If the open is called with DB_REGISTER we can potentially skip
     * running recovery on a panicked environment. We can't check the panic
     * bit earlier since checking requires opening the environment.
     * Only retry if DB_RECOVER was specified - the register_recovery flag
     * indicates that.
     */
    if (ret == DB_RUNRECOVERY && !register_recovery && !flags_isset(flags, DB_RECOVER) &&
        flags_isset(flags, DB_REGISTER)) {
        flags_set(&flags, DB_RECOVER);
        goto retry;
    }

    return ret;
}

/*
 *	DB_ENV->open flags checking.
 */
static int __env_open_arg(DB_ENV *dbenv, uint32_t flags)
{

    struct __env *env = dbenv->env;
    int ret = 0;

    if (flags_isset(flags, DB_REGISTER)) {
        if (!__os_support_db_register()) {
            __db_errx(
                env,
                DB_STR("1568", "Berkeley struct db library does not support DB_REGISTER on this system"));
            return EINVAL;
        }
        if ((ret = __db_fcchk(env, "DB_ENV->open", flags, DB_PRIVATE,
                              DB_REGISTER | DB_SYSTEM_MEM)) != 0)
            return ret;
        if (flags_isset(flags, DB_CREATE) && !flags_isset(flags, DB_INIT_TXN)) {
            __db_errx(env, DB_STR("1569", "registration requires transaction support"));
            return EINVAL;
        }
    }
    /*
     * Only check for flags compatible with DB_INIT_REP when creating
     * since otherwise it'll be ignored anyway.
     */
    if (flags_isset(flags, DB_INIT_REP) && flags_isset(flags, DB_CREATE)) {
        if (!__os_support_replication()) {
            __db_errx(
                env,
                DB_STR("1570", "Berkeley struct db library does not support replication on this system"));
            return EINVAL;
        }
        if (!flags_isset(flags, DB_INIT_LOCK)) {
            __db_errx(env, DB_STR("1571", "replication requires locking support"));
            return EINVAL;
        }
        if (!flags_isset(flags, DB_INIT_TXN)) {
            __db_errx(env, DB_STR("1572", "replication requires transaction support"));
            return EINVAL;
        }
    }
    if (flags_isset(flags, DB_RECOVER | DB_RECOVER_FATAL)) {
        if ((ret = __db_fcchk(env, "DB_ENV->open", flags, DB_RECOVER, DB_RECOVER_FATAL)) != 0)
            return ret;
        if ((ret = __db_fcchk(env, "DB_ENV->open", flags, DB_REGISTER, DB_RECOVER_FATAL)) != 0)
            return ret;
        if (!flags_isset(flags, DB_CREATE)) {
            __db_errx(env, DB_STR("1573", "recovery requires the create flag"));
            return EINVAL;
        }
        if (!flags_isset(flags, DB_INIT_TXN)) {
            __db_errx(env, DB_STR("1574", "recovery requires transaction support"));
            return EINVAL;
        }
    }
    if (flags_isset(flags, DB_FAILCHK)) {
        if (!env_alive_on(env)) {
            __db_errx(env, DB_STR("1575", "DB_FAILCHK requires DB_ENV->is_alive be configured"));
            return EINVAL;
        }
        if (dbenv->thr_max == 0) {
            __db_errx(env,
                      DB_STR("1576", "DB_FAILCHK requires DB_ENV->set_thread_count be configured"));
            return EINVAL;
        }
    }

#ifdef HAVE_MUTEX_THREAD_ONLY
    /*
     * Currently we support one kind of mutex that is intra-process only,
     * POSIX 1003.1 pthreads, because a variety of systems don't support
     * the full pthreads API, and our only alternative is test-and-set.
     */
    if (!flags_isset(flags, DB_PRIVATE)) {
        __db_errx(
            env,
            DB_STR("1577", "Berkeley struct db library configured to support only private environments"));
        return EINVAL;
    }
#endif

#ifdef HAVE_MUTEX_FCNTL
    /*
     * !!!
     * We need a file descriptor for fcntl(2) locking.  We use the file
     * handle from the REGENV file for this purpose.
     *
     * Since we may be using shared memory regions, e.g., shmget(2), and
     * not a mapped-in regular file, the backing file may be only a few
     * bytes in length.  So, this depends on the ability to call fcntl to
     * lock file offsets much larger than the actual physical file.  I
     * think that's safe -- besides, very few systems actually need this
     * kind of support, SunOS is the only one still in wide use of which
     * I'm aware.
     *
     * The error case is if an application lacks spinlocks and wants to be
     * threaded.  That doesn't work because fcntl will lock the underlying
     * process, including all its threads.
     */
    if (env_isset_flags(env, ENV_THREAD)) {
        __db_errx(env, DB_STR("1578",
                              "architecture lacks fast mutexes: applications cannot be threaded"));
        return EINVAL;
    }
#endif
    return ret;
}

/*
 *	DB_ENV->remove.
 */
int __env_remove(DB_ENV *dbenv, const char *db_home, uint32_t flags)
{
    int ret, t_ret;

    struct __env *env = dbenv->env;

#undef OKFLAGS
#define OKFLAGS (DB_FORCE | DB_USE_ENVIRON | DB_USE_ENVIRON_ROOT)

    /* Validate arguments. */
    if ((ret = __db_fchk(env, "DB_ENV->remove", flags, OKFLAGS)) != 0)
        return ret;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->remove", 1);

    ret = __env_config(dbenv, db_home, &flags, 0);
    if (ret != 0)
        return ret;

    /*
     * Turn the environment off -- if the environment is corrupted, this
     * could fail.  Ignore any error if we're forcing the question.
     */
    if ((ret = __env_turn_off(env, flags)) == 0 || flags_isset(flags, DB_FORCE))
        ret = __env_remove_env(env);

    if ((t_ret = __env_close(dbenv, 0)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Argument-based initialization.
 */
int __env_config(DB_ENV *dbenv, const char *db_home, uint32_t *flagsp, int mode)
{
    struct __env *env;
    int ret;
    uint32_t flags;
    char home_buf[DB_MAXPATHLEN];

    env = dbenv->env;
    flags = *flagsp;

    /*
     * Set the database home.
     *
     * Use db_home by default, this allows utilities to reasonably
     * override the environment either explicitly or by using a -h
     * option.  Otherwise, use the environment if it's permitted
     * and initialized.
     */
    const char *home = db_home;
    if (home == NULL &&
        (flags_isset(flags, DB_USE_ENVIRON) || (flags_isset(flags, DB_USE_ENVIRON_ROOT) && __os_isroot()))) {
        char *home_value = home_buf;
        ret = __os_getenv(env, "DB_HOME", &home_value, sizeof(home_buf));
        if (ret != 0)
            return ret;
        /*
         * home_value is NULL if __os_getenv did not find DB_HOME.
         */
        home = home_value;
    }
    if (home != NULL) {
        free(env->env_db_home);
        ret = __os_strdup(env, home, &env->env_db_home);
        if (ret != 0)
            return ret;
    }

    /* Save a copy of the DB_ENV->open method flags. */
    env->env_open_flags = flags;

    /* Default permissions are read-write for both owner and group. */
    env->env_db_mode = mode == 0 ? DB_MODE_660 : mode;

    /* Read the DB_CONFIG file. */
    ret = __env_read_db_config(env);
    if (ret != 0)
        return ret;

    /*
     * Update the DB_ENV->open method flags. The copy of the flags might
     * have been changed during reading DB_CONFIG file.
     */
    flags = env->env_open_flags;

    /*
     * If no temporary directory path was specified in the config file,
     * choose one.
     */
    if (dbenv->db_tmp_dir == NULL && (ret = __os_tmpdir(env, flags)) != 0)
        return ret;

    *flagsp = flags;
    return 0;
}

/*
 *	DB_ENV->close pre/post processor.
 */
int __env_close_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int rep_check, ret, t_ret;
    uint32_t close_flags, flags_orig;

    struct __env *env = dbenv->env;
    ret = 0;
    close_flags = flags_orig = 0;

    /*
     * Validate arguments, but as a DB_ENV handle destructor, we can't
     * fail.
     */
    if (flags != 0 && flags != DB_FORCESYNC && (t_ret = __db_ferr(env, "DB_ENV->close", 0)) != 0 &&
        ret == 0)
        ret = t_ret;

#define DBENV_FORCESYNC 0x00000001
#define DBENV_CLOSE_REPCHECK 0x00000010
    if (flags == DB_FORCESYNC)
        close_flags |= DBENV_FORCESYNC;

    /*
     * If the environment has panic'd, all we do is try and discard
     * the important resources.
     */
    if (PANIC_ISSET(env)) {
        /* clean up from registry file */
        if (dbenv->registry != NULL) {
            /*
             * Temporarily set no panic so we do not trigger the
             * LAST_PANIC_CHECK_BEFORE_IO check in __os_physwr
             * thus allowing the unregister to happen correctly.
             */
            flags_orig = f_isset(dbenv->flags, DB_ENV_NOPANIC);
            f_set(&dbenv->flags, DB_ENV_NOPANIC);
            (void)__envreg_unregister(env, 0);
            dbenv->registry = NULL;
            if (!flags_orig)
                f_clear(&dbenv->flags, DB_ENV_NOPANIC);
        }

        /* Close all underlying threads and sockets. */
        if (IS_ENV_REPLICATED(env))
            (void)__repmgr_close(env);

        /*
         * For a shared (multi-process) environment we stop here: the
         * panicked region may be corrupt and belongs to other processes,
         * so we must not tear it down.  But a DB_PRIVATE environment is
         * just this process's heap -- there is no other process to hand
         * it to, and returning here leaks every malloc'd region (mpool,
         * log, ...) and all their buffers.  So for a private env we fall
         * through to __env_close/__env_refresh to free the heap, exactly
         * as __env_open's own post-panic error path does.
         *
         * For the shared case, force-close any leaked file handles now and
         * bail via PANIC_CHECK.  For the private case we must NOT do that
         * force-close here: the orderly teardown below closes files
         * through the mpoolfile path (__memp_fclose), which still
         * dereferences env->fdlist handles -- freeing them first would be
         * a use-after-free.
         *
         * To reach the teardown we suppress the panic for the duration of
         * the close: both this explicit check and the PANIC_CHECK inside
         * env_enter below would otherwise bail out.  We also suppress the
         * cache flush (__env_refresh's __memp_sync_int) -- the pages may
         * be corrupt and there is nothing durable to preserve for a
         * private, panicked env; we only want to reclaim memory.
         */
        if (!env_isset_flags(env, ENV_PRIVATE)) {
            /* Close all underlying file handles. */
            (void)__file_handle_cleanup(env);
            PANIC_CHECK(env);
        }
        f_set(&dbenv->flags, DB_ENV_NOPANIC | DB_ENV_NOIO);
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    rep_check = IS_ENV_REPLICATED(env) ? 1 : 0;
    if (rep_check) {
#ifdef HAVE_REPLICATION_THREADS
        /*
         * Shut down Replication Manager threads first of all.  This
         * must be done before __env_rep_enter to avoid a deadlock that
         * could occur if repmgr's background threads try to do a rep
         * operation that needs __rep_lockout.
         */
        if ((t_ret = __repmgr_close(env)) != 0 && ret == 0)
            ret = t_ret;
#endif
        if ((t_ret = __env_rep_enter(env, 0)) != 0 && ret == 0)
            ret = t_ret;
    }

    if (rep_check)
        close_flags |= DBENV_CLOSE_REPCHECK;
    if ((t_ret = __env_close(dbenv, close_flags)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * Note: we do NOT restore the NOPANIC/NOFLUSH bits we may have set
     * above -- __env_close is the DB_ENV handle destructor and has freed
     * dbenv by now, so touching its flags here is a use-after-free.
     */

    /* Don't env_leave as we have already detached from the region. */
    return ret;
}

/*
 *	DB_ENV->close.
 */
int __env_close(DB_ENV *dbenv, uint32_t flags)
{
    struct db *dbp;
    int ret, rep_check, t_ret;
    char **p;

    struct __env *env = dbenv->env;
    ret = 0;
    uint32_t close_flags = flags_isset(flags, DBENV_FORCESYNC) ? 0 : DB_NOSYNC;
    rep_check = flags_isset(flags, DBENV_CLOSE_REPCHECK);

    /*
     * Check to see if we were in the middle of restoring transactions and
     * need to close the open files.
     */
    if (env_txn_on(env) && (t_ret = __txn_preclose(env)) != 0 && ret == 0)
        ret = t_ret;

#ifdef HAVE_REPLICATION
    if ((t_ret = __rep_env_close(env)) != 0 && ret == 0)
        ret = t_ret;
#endif

    /*
     * Close all databases opened in this environment after the rep region
     * is closed. Rep region's internal database is already closed now.
     */
    while ((dbp = dblist_first(&env->env_dblist)) != NULL) {
        /*
         * Do not close the handle on a database partition, since it
         * will be closed when closing the handle on the main database.
         */
        while (dbp != NULL && f_isset(dbp->flags, DB_AM_PARTDB))
            dbp = dblist_next(dbp);
        DB_ASSERT(env, dbp != NULL);
        /*
         * Note down and ignore the error code. Since we can't do
         * anything about the dbp handle anyway if the close
         * operation fails. But we want to return the error to the
         * caller. This is how this function takes care of various
         * close operation errors.
         */
        if (dbp->alt_close != NULL)
            t_ret = dbp->alt_close(dbp, close_flags);
        else
            t_ret = __db_close(dbp, NULL, close_flags);
        if (t_ret != 0 && ret == 0)
            ret = t_ret;
    }

    /*
     * Detach from the regions and undo the allocations done by
     * DB_ENV->open.
     */
    if ((t_ret = __env_refresh(dbenv, 0, rep_check)) != 0 && ret == 0)
        ret = t_ret;

#ifdef HAVE_CRYPTO
    /*
     * Crypto comes last, because higher level close functions need
     * cryptography.
     */
    if ((t_ret = __crypto_env_close(env)) != 0 && ret == 0)
        ret = t_ret;
#endif

    /* If we're registered, clean up. */
    if (dbenv->registry != NULL) {
        (void)__envreg_unregister(env, 0);
        dbenv->registry = NULL;
    }

    /* Check we've closed all underlying file handles. */
    if ((t_ret = __file_handle_cleanup(env)) != 0 && ret == 0)
        ret = t_ret;

    /* Release any string-based configuration parameters we've copied. */
    free(dbenv->db_log_dir);
    dbenv->db_log_dir = NULL;
    free(dbenv->db_tmp_dir);
    dbenv->db_tmp_dir = NULL;
    free(dbenv->db_md_dir);
    dbenv->db_md_dir = NULL;
    if (dbenv->db_data_dir != NULL) {
        for (p = dbenv->db_data_dir; *p != NULL; ++p)
            free(*p);
        free(dbenv->db_data_dir);
        dbenv->db_data_dir = NULL;
        dbenv->data_next = 0;
    }
    
    free(dbenv->intermediate_dir_mode);
    free(env->env_db_home);
    env->env_db_home = NULL;

    free(env->env_backup_handle);
    env->env_backup_handle = NULL;

    /* Discard the structure. */
    __db_env_destroy(dbenv);

    return ret;
}

/*
 *	Refresh the DB_ENV structure.
 */
int __env_refresh(DB_ENV *dbenv, uint32_t orig_flags, int rep_check)
{
    struct db *ldbp;
    DB_THREAD_INFO *ip;
    int ret, t_ret;

    struct __env *env = dbenv->env;
    ret = 0;

    /*
     * Release resources allocated by DB_ENV->open, and return it to the
     * state it was in just before __env_open was called.  (This means
     * state set by pre-open configuration functions must be preserved.)
     *
     * Refresh subsystems, in the reverse order they were opened (txn
     * must be first, it may want to discard locks and flush the log).
     *
     * !!!
     * Note that these functions, like all of __env_refresh, only undo
     * the effects of __env_open.  Functions that undo work done by
     * db_env_create or by a configuration function should go in
     * __env_close.
     */
    if (env_txn_on(env) && (t_ret = __txn_env_refresh(env)) != 0 && ret == 0)
        ret = t_ret;

    if (env_logging_on(env) && (t_ret = __log_env_refresh(env)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * Locking should come after logging, because closing log results
     * in files closing which may require locks being released.
     */
    if (env_locking_on(env)) {
        if (!env_isset_flags(env, ENV_THREAD) && env->env_lref != NULL &&
            (t_ret = __lock_id_free(env, env->env_lref)) != 0 && ret == 0)
            ret = t_ret;
        env->env_lref = NULL;

        if ((t_ret = __lock_env_refresh(env)) != 0 && ret == 0)
            ret = t_ret;
    }

    /* Discard the DB_ENV, struct __env handle mutexes. */
    if ((t_ret = __mutex_free(env, &dbenv->mtx_db_env)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __mutex_free(env, &env->env_mtx_env)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * Discard struct db list and its mutex.
     * Discard the MT mutex.
     *
     * !!!
     * This must be done after we close the log region, because we close
     * database handles and so acquire this mutex when we close log file
     * handles.
     */
    if (env->env_db_ref != 0) {
        __db_errx(env, DB_STR("1579", "Database handles still open at environment close"));
        for (ldbp = dblist_first(&env->env_dblist); ldbp != NULL;
             ldbp = dblist_next(ldbp)) {
            __db_errx(env, DB_STR_A("1580", "Open database handle: %s%s%s", "%s %s %s"),
                      ldbp->fname == NULL ? "unnamed" : ldbp->fname, ldbp->dname == NULL ? "" : "/",
                      ldbp->dname == NULL ? "" : ldbp->dname);
        }
        if (ret == 0)
            ret = EINVAL;
    }
    dblist_init(&env->env_dblist);
    if ((t_ret = __mutex_free(env, &env->env_mtx_dblist)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __mutex_free(env, &env->env_mtx_mt)) != 0 && ret == 0)
        ret = t_ret;

    free(env->env_mt);
    env->env_mt = NULL;

    if (env_mpool_on(env)) {
        /*
         * If it's a private environment, flush the contents to disk.
         * Recovery would have put everything back together, but it's
         * faster and cleaner to flush instead.
         *
         * Ignore application max-write configuration, we're shutting
         * down.
         */
        if (env_isset_flags(env, ENV_PRIVATE) && !f_isset(dbenv->flags, DB_ENV_NOFLUSH) &&
            (t_ret = __memp_sync_int(env, NULL, 0, DB_SYNC_CACHE | DB_SYNC_SUPPRESS_WRITE, NULL,
                                     NULL)) != 0 &&
            ret == 0)
            ret = t_ret;

        if ((t_ret = __memp_env_refresh(env)) != 0 && ret == 0)
            ret = t_ret;
    }

    /*
     * If we're included in a shared replication handle count, this
     * is our last chance to decrement that count.
     *
     * !!!
     * We can't afford to do anything dangerous after we decrement the
     * handle count, of course, as replication may be proceeding with
     * client recovery.  However, since we're discarding the regions
     * as soon as we drop the handle count, there's little opportunity
     * to do harm.
     */
    if (rep_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    /*
     * Refresh the replication region.
     *
     * Must come after we call __env_db_rep_exit above.
     */
    if (env_rep_on(env) && (t_ret = __rep_env_refresh(env)) != 0 && ret == 0)
        ret = t_ret;

#ifdef HAVE_CRYPTO
    /*
     * Crypto comes last, because higher level close functions need
     * cryptography.
     */
    if (env->env_reginfo != NULL && (t_ret = __crypto_env_refresh(env)) != 0 && ret == 0)
        ret = t_ret;
#endif

    /*
     * Mark the thread as out of the env before we get rid of the handles
     * needed to do so.
     */
    if (env->env_thr_hashtab != NULL && (t_ret = __env_set_state(env, &ip, THREAD_OUT)) != 0 &&
        ret == 0)
        ret = t_ret;

    /*
     * We are about to detach from the mutex region.  This is the last
     * chance we have to acquire/destroy a mutex -- acquire/destroy the
     * mutex and release our reference.
     *
     * !!!
     * There are two DbEnv methods that care about environment reference
     * counts: DbEnv.close and DbEnv.remove.  The DbEnv.close method is
     * not a problem because it only decrements the reference count and
     * no actual resources are discarded -- lots of threads of control
     * can call DbEnv.close at the same time, and regardless of racing
     * on the reference count mutex, we wouldn't have a problem.  Since
     * the DbEnv.remove method actually discards resources, we can have
     * a problem.
     *
     * If we decrement the reference count to 0 here, go to sleep, and
     * the DbEnv.remove method is called, by the time we run again, the
     * underlying shared regions could have been removed.  That's fine,
     * except we might actually need the regions to resolve outstanding
     * operations in the various subsystems, and if we don't have hard
     * OS references to the regions, we could get screwed.  Of course,
     * we should have hard OS references to everything we need, but just
     * in case, we put off decrementing the reference count as long as
     * possible.
     */
    if ((t_ret = __env_ref_decrement(env)) != 0 && ret == 0)
        ret = t_ret;

    if (env_mutex_on(env) && (t_ret = __mutex_env_refresh(env)) != 0 && ret == 0)
        ret = t_ret;
    /* Free memory for thread tracking. */
    if (env->env_reginfo != NULL) {
        if (env_isset_flags(env, ENV_PRIVATE)) {
            __env_thread_destroy(env);
            t_ret = __env_detach(env, 1);
        } else
            t_ret = __env_detach(env, 0);

        if (t_ret != 0 && ret == 0)
            ret = t_ret;

        /*
         * !!!
         * Don't free env->env_reginfo or set the reference to NULL,
         * that was done by __env_detach().
         */
    }

    if (env->env_recover_dtab.int_dispatch != NULL) {
        free(env->env_recover_dtab.int_dispatch);
        env->env_recover_dtab.int_size = 0;
        env->env_recover_dtab.int_dispatch = NULL;
    }
    if (env->env_recover_dtab.ext_dispatch != NULL) {
        free(env->env_recover_dtab.ext_dispatch);
        env->env_recover_dtab.ext_size = 0;
        env->env_recover_dtab.ext_dispatch = NULL;
    }

    dbenv->flags = orig_flags;

    return ret;
}

/*
 *	Close any underlying open file handles so we don't leak system
 *	resources.
 */
static int __file_handle_cleanup(struct __env *env)
{
    DB_FH *fhp;

    if (fdlist_first(&env->env_fdlist) == NULL)
        return 0;

    __db_errx(env, DB_STR("1581", "File handles still open at environment close"));
    while ((fhp = fdlist_first(&env->env_fdlist)) != NULL) {
        __db_errx(env, DB_STR_A("1582", "Open file handle: %s", "%s"), fhp->name);
        (void)__os_closehandle(env, fhp);
    }
    return EINVAL;
}

/*
 *	DbEnv.get_open_flags method.
 */
int __env_get_open_flags(DB_ENV *dbenv, uint32_t *flagsp)
{

    struct __env *env = dbenv->env;

    if (!env_open_called(env))
        return __db_mi_open(env, "DB_ENV->get_open_flags", 0);

    *flagsp = env->env_open_flags;
    return 0;
}
/*
 *	Perform attaches to env and required regions (subsystems)
 */
int __env_attach_regions(DB_ENV *dbenv, uint32_t flags, uint32_t orig_flags, int retry_ok)
{
    int create_ok, rep_check, ret;

    DB_THREAD_INFO *ip = NULL;
    struct __env *env = dbenv->env;
    rep_check = 0;

    /* Convert the DB_ENV->open flags to internal flags. */
    create_ok = flags_isset(flags, DB_CREATE) ? 1 : 0;
    if (flags_isset(flags, DB_LOCKDOWN))
        env_set_flags(env, ENV_LOCKDOWN);
    if (flags_isset(flags, DB_PRIVATE))
        env_set_flags(env, ENV_PRIVATE);
    if (flags_isset(flags, DB_RECOVER_FATAL))
        env_set_flags(env, ENV_RECOVER_FATAL);
    if (flags_isset(flags, DB_SYSTEM_MEM))
        env_set_flags(env, ENV_SYSTEM_MEM);
    if (flags_isset(flags, DB_THREAD))
        env_set_flags(env, ENV_THREAD);

    /*
     * Create/join the environment.  We pass in the flags of interest to
     * a thread subsequently joining an environment we create.  If we're
     * not the ones to create the environment, our flags will be updated
     * to match the existing environment.
     */
    uint32_t init_flags = 0;
    if (flags_isset(flags, DB_INIT_CDB))
        fld_set(&(init_flags), DB_INITENV_CDB);
    if (f_isset(dbenv->flags, DB_ENV_CDB_ALLDB))
        fld_set(&(init_flags), DB_INITENV_CDB_ALLDB);
    if (flags_isset(flags, DB_INIT_LOCK))
        fld_set(&(init_flags), DB_INITENV_LOCK);
    if (flags_isset(flags, DB_INIT_LOG))
        fld_set(&(init_flags), DB_INITENV_LOG);
    if (flags_isset(flags, DB_INIT_MPOOL))
        fld_set(&(init_flags), DB_INITENV_MPOOL);
    if (flags_isset(flags, DB_INIT_REP))
        fld_set(&(init_flags), DB_INITENV_REP);
    if (flags_isset(flags, DB_INIT_TXN))
        fld_set(&(init_flags), DB_INITENV_TXN);
    ret = __env_attach(env, &init_flags, create_ok, retry_ok);
    if (ret != 0)
        goto err;

    /*
     * __env_attach will return the saved init_flags field, which contains
     * the DB_INIT_* flags used when the environment was created.
     *
     * We may be joining an environment -- reset our flags to match the
     * ones in the environment.
     */
    if (fld_isset(init_flags, DB_INITENV_CDB))
        flags_set(&flags, DB_INIT_CDB);
    if (fld_isset(init_flags, DB_INITENV_LOCK))
        flags_set(&flags, DB_INIT_LOCK);
    if (fld_isset(init_flags, DB_INITENV_LOG))
        flags_set(&flags, DB_INIT_LOG);
    if (fld_isset(init_flags, DB_INITENV_MPOOL))
        flags_set(&flags, DB_INIT_MPOOL);
    if (fld_isset(init_flags, DB_INITENV_REP))
        flags_set(&flags, DB_INIT_REP);
    if (fld_isset(init_flags, DB_INITENV_TXN))
        flags_set(&flags, DB_INIT_TXN);
    if (fld_isset(init_flags, DB_INITENV_CDB_ALLDB) &&
        (ret = __env_set_flags(dbenv, DB_CDB_ALLDB, 1)) != 0)
        goto err;

    /* Initialize for CDB product. */
    if (flags_isset(flags, DB_INIT_CDB)) {
        flags_set(&flags, DB_INIT_LOCK);
        env_set_flags(env, ENV_CDB);
    }

    /*
     * Update the flags to match the database environment.  The application
     * may have specified flags of 0 to join the environment, and this line
     * replaces that value with the flags corresponding to the existing,
     * underlying set of subsystems.  This means the DbEnv.get_open_flags
     * method returns the flags to open the existing environment instead of
     * the specific flags passed to the DbEnv.open method.
     */
    env->env_open_flags = flags;

    /*
     * The DB_ENV structure has now been initialized.  Turn off further
     * use of the DB_ENV structure and most initialization methods, we're
     * about to act on the values we currently have.
     */
    env_set_flags(env, ENV_OPEN_CALLED);

    REGINFO *infop = env->env_reginfo;

    /*
     * Initialize the mutex regions first before env_enter().
     * Mutexes need to be 'on' when attaching to an existing env
     * in order to safely allocate the thread tracking info.
     */
    ret = __mutex_open(env, create_ok);
    if (ret != 0)
        goto err;
    /* The lock assertion in __env_alloc() expects this to be set. */
    infop->mtx_alloc = ((REGENV *)infop->primary)->mtx_regenv;
    /*
     * Initialize thread tracking and enter the API.
     */
    if ((ret = __env_thread_init(env, f_isset(infop->flags, REGION_CREATE) ? 1 : 0)) != 0)
        goto err;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /*
     * Initialize the subsystems.
     */
    /*
     * We can now acquire/create mutexes: increment the region's reference
     * count.
     */
    ret = __env_ref_increment(env);
    if (ret != 0)
        goto err;

    /*
     * Initialize the handle mutexes.
     */
    if ((ret = __mutex_alloc(env, MTX_ENV_HANDLE, DB_MUTEX_PROCESS_ONLY, &dbenv->mtx_db_env)) !=
            0 ||
        (ret = __mutex_alloc(env, MTX_ENV_HANDLE, DB_MUTEX_PROCESS_ONLY, &env->env_mtx_env)) != 0)
        goto err;

    /*
     * Initialize the replication area next, so that we can lock out this
     * call if we're currently running recovery for replication.
     */
    if (flags_isset(flags, DB_INIT_REP) && (ret = __rep_open(env)) != 0)
        goto err;

    rep_check = IS_ENV_REPLICATED(env) ? 1 : 0;
    if (rep_check && (ret = __env_rep_enter(env, 0)) != 0)
        goto err;

    if (flags_isset(flags, DB_INIT_MPOOL)) {
        ret = __memp_open(env, create_ok);
        if (ret != 0)
            goto err;

        /*
         * BDB does do cache I/O during recovery and when starting up
         * replication.  If creating a new environment, then suppress
         * any application max-write configuration.
         */
        if (create_ok)
            (void)__memp_set_config(dbenv, DB_MEMP_SUPPRESS_WRITE, 1);

        /*
         * Initialize the struct db list and its mutex.  If the mpool is
         * not initialized, we can't ever open a struct db handle, which
         * is why this code lives here.
         *
         * The list latch is SHARED (a reader/writer latch).  Mutating
         * the list -- __env_setup inserting a handle, __db_refresh
         * removing one -- still takes it exclusively via MUTEX_LOCK.
         * The one hot path that only READS the list, __db_walk_cursors
         * (reached from __bam_ca_di on every B-tree insert), takes it
         * shared, so concurrent inserts no longer serialize on it.  The
         * cursor queues it walks have their own per-partition mutexes.
         */
        dblist_init(&env->env_dblist);
        if ((ret = __mutex_alloc(env, MTX_ENV_DBLIST, DB_MUTEX_PROCESS_ONLY | DB_MUTEX_SHARED,
                                 &env->env_mtx_dblist)) != 0)
            goto err;

        /* Register struct db's pgin/pgout functions.  */
        if ((ret = __memp_register(env, DB_FTYPE_SET, __db_pgin, __db_pgout)) != 0)
            goto err;
    }

    /*
     * Initialize the ciphering area prior to any running of recovery so
     * that we can initialize the keys, etc. before recovery, including
     * the MT mutex.
     *
     * !!!
     * This must be after the mpool init, but before the log initialization
     * because log_open may attempt to run log_recover during its open.
     */
    if (flags_isset(flags, DB_INIT_MPOOL | DB_INIT_LOG | DB_INIT_TXN) &&
        (ret = __crypto_region_init(env)) != 0)
        goto err;
    if ((ret = __mutex_alloc(env, MTX_TWISTER, DB_MUTEX_PROCESS_ONLY, &env->env_mtx_mt)) != 0)
        goto err;

    /*
     * Transactions imply logging but do not imply locking.  While almost
     * all applications want both locking and logging, it would not be
     * unreasonable for a single threaded process to want transactions for
     * atomicity guarantees, but not necessarily need concurrency.
     */
    if (flags_isset(flags, DB_INIT_LOG | DB_INIT_TXN))
        if ((ret = __log_open(env)) != 0)
            goto err;
    if (flags_isset(flags, DB_INIT_LOCK))
        if ((ret = __lock_open(env)) != 0)
            goto err;

    if (flags_isset(flags, DB_INIT_TXN)) {
        ret = __txn_open(env);
        if (ret != 0)
            goto err;

        /*
         * If the application is running with transactions, initialize
         * the function tables.
         */
        ret = __env_init_rec(env, ((LOG *)env->env_lg_handle->reginfo.primary)->persist.version);
        if (ret != 0)
            goto err;
    }

    /* Perform recovery for any previous run. */
    if (flags_isset(flags, DB_RECOVER | DB_RECOVER_FATAL) &&
        (ret = __db_apprec(env, ip, NULL, NULL, 1,
                           flags_isset(flags, DB_RECOVER | DB_RECOVER_FATAL | DB_NO_CHECKPOINT))) != 0)
        goto err;

    /*
     * If we've created the regions, are running with transactions, and did
     * not just run recovery, we need to log the fact that the transaction
     * IDs got reset.
     *
     * If we ran recovery, there may be prepared-but-not-yet-committed
     * transactions that need to be resolved.  Recovery resets the minimum
     * transaction ID and logs the reset if that's appropriate, so we
     * don't need to do anything here in the recover case.
     */
    if (env_txn_on(env) && !fld_isset(dbenv->lg_flags, DB_LOG_IN_MEMORY) &&
        f_isset(infop->flags, REGION_CREATE) && !flags_isset(flags, DB_RECOVER | DB_RECOVER_FATAL) &&
        (ret = __txn_reset(env)) != 0)
        goto err;

    /* The database environment is ready for business. */
    ret = __env_turn_on(env);
    if (ret != 0)
        goto err;

    if (rep_check)
        ret = __env_db_rep_exit(env);

    /* Turn any application-specific max-write configuration back on. */
    if (flags_isset(flags, DB_INIT_MPOOL))
        (void)__memp_set_config(dbenv, DB_MEMP_SUPPRESS_WRITE, 0);

err:
    if (ret == 0)
        env_leave(env, ip);
    else {
        /*
         * If we fail after creating regions, panic and remove them.
         *
         * !!!
         * No need to call __env_db_rep_exit, that work is done by the
         * calls to __env_refresh.
         */
        infop = env->env_reginfo;
        if (infop != NULL && f_isset(infop->flags, REGION_CREATE)) {
            /*
             * A transient, process-local resource shortage (out of
             * file descriptors) while bringing the regions up is not
             * corruption, and this process is the sole creator of the
             * region it is about to remove -- nothing else has
             * attached yet (we hold the exclusive creation lock).  Do
             * not panic (which aborts the process in diagnostic
             * builds): just remove the half-created regions and return
             * the error so the caller can free descriptors and retry.
             * This mirrors __log_name, which returns EMFILE/ENFILE to
             * the caller rather than panicking the environment.
             */
            if (ret != EMFILE && ret != ENFILE)
                ret = __env_panic(env, ret);

            /* Refresh the DB_ENV so can use it to call remove. */
            (void)__env_refresh(dbenv, orig_flags, rep_check);
            (void)__env_remove_env(env);
            (void)__env_refresh(dbenv, orig_flags, 0);
        } else
            (void)__env_refresh(dbenv, orig_flags, rep_check);
        /* clear the fact that the region had been opened */
        env_clear_flags(env, ENV_OPEN_CALLED);
    }

    return ret;
}
