#include "dbinc/db_dbt.h"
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
#include "dbinc/db_compact.h"
#include "dbinc/db_key_range.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/hash.h"
#ifndef HAVE_QUEUE
#include "dbinc/qam.h" /* For __db_no_queue_am(). */
#endif
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/txn.h"
#include "dbinc_auto/xa_ext.h"
#include "dbinc/db_am.h"

static int __db_associate_arg __P((struct db *, struct db *, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *),
                                   uint32_t));
static int __dbc_del_arg(DBC *, uint32_t);
static int __dbc_pget_arg(DBC *, struct db_dbt *, uint32_t);
static int __dbc_put_arg(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
static int __db_curinval(const struct __env *);
static int __db_cursor_arg(struct db *, uint32_t);
static int __db_del_arg(struct db *, struct db_dbt *, uint32_t);
static int __db_get_arg(const struct db *, struct db_dbt *, struct db_dbt *, uint32_t);
static int __db_join_arg(struct db *, DBC **, uint32_t);
static int __db_open_arg __P((struct db *, DB_TXN *, const char *, const char *, DBTYPE, uint32_t));
static int __db_pget_arg(struct db *, struct db_dbt *, uint32_t);
static int __db_put_arg(struct db *, struct db_dbt *, struct db_dbt *, uint32_t);
static int __dbt_ferr(const struct db *, const char *, const struct db_dbt *, int);
static int __db_associate_foreign_arg __P((struct db *, struct db *,
                                           int (*)(struct db *, const struct db_dbt *, struct db_dbt *, const struct db_dbt *, int *),
                                           uint32_t));

/*
 * These functions implement the Berkeley struct db API.  They are organized in a
 * layered fashion.  The interface functions (XXX_pp) perform all generic
 * error checks (for example, PANIC'd region, replication state change
 * in progress, inconsistent transaction usage), call function-specific
 * check routines (_arg) to check for proper flag usage, etc., do pre-amble
 * processing (incrementing handle counts, handling local transactions),
 * call the function and then do post-amble processing (local transactions,
 * decrement handle counts).
 *
 * The basic structure is:
 *	Check for simple/generic errors (PANIC'd region)
 *	Check if replication is changing state (increment handle count).
 *	Call function-specific argument checking routine
 *	Create internal transaction if necessary
 *	Call underlying worker function
 *	Commit/abort internal transaction if necessary
 *	Decrement handle count
 */

/*
 *	struct db->associate pre/post processing.
 */
int __db_associate_pp(struct db *dbp, DB_TXN *txn, struct db *sdbp,
    int (*callback)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *), uint32_t flags)
{
    DBC *sdbc;
    DB_THREAD_INFO *ip;
    uint32_t cq_i;
    int handle_check, ret, t_ret, txn_local;

    struct __env *env = dbp->env;
    txn_local = 0;

    STRIP_AUTO_COMMIT(flags);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    /*
     * Secondary cursors may have the primary's lock file ID, so we need
     * to make sure that no older cursors are lying around when we make
     * the transition.
     */
    if (__db_cq_active_any(sdbp) || cq_join_first(&sdbp->join_queue) != NULL) {
        __db_errx(env, DB_STR("0572",
                              "Databases may not become secondary indices while cursors are open"));
        ret = EINVAL;
        goto err;
    }

    ret = __db_associate_arg(dbp, sdbp, callback, flags);
    if (ret != 0)
        goto err;

    /*
     * Create a local transaction as necessary, check for consistent
     * transaction usage, and, if we have no transaction but do have
     * locking on, acquire a locker id for the handle lock acquisition.
     */
    if (IS_DB_AUTO_COMMIT(dbp, txn)) {
        if ((ret = __txn_begin(env, ip, NULL, &txn, 0)) != 0)
            goto err;
        txn_local = 1;
    }

    /* Check for consistent transaction usage. */
    if ((ret = __db_check_txn(dbp, txn, DB_LOCK_INVALIDID, 0)) != 0)
        goto err;

    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++)
        while ((sdbc = cq_free_first(&sdbp->cq_parts[cq_i].free_queue)) != NULL)
            if ((ret = __dbc_destroy(sdbc)) != 0)
                goto err;

    ret = __db_associate(dbp, ip, txn, sdbp, callback, flags);

err:
    if (txn_local && (t_ret = __db_txn_auto_resolve(env, txn, 0, ret)) && ret == 0)
        ret = t_ret;

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;
    env_leave(env, ip);
    return ret;
}

/*
 *	Check struct db->associate arguments.
 */
static int __db_associate_arg(struct db *dbp, struct db *sdbp,
    int (*callback)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *), uint32_t flags)
{
    int ret;

    struct __env *env = dbp->env;

    if (sdbp->type == DB_HEAP) {
        __db_errx(env, "Heap databases may not be used as secondary databases");
        return EINVAL;
    }

    if (f_isset(sdbp->flags, DB_AM_SECONDARY)) {
        __db_errx(env, DB_STR("0573", "Secondary index handles may not be re-associated"));
        return EINVAL;
    }
    if (f_isset(dbp->flags, DB_AM_SECONDARY)) {
        __db_errx(env, DB_STR("0574", "Secondary indices may not be used as primary databases"));
        return EINVAL;
    }
    if (f_isset(dbp->flags, DB_AM_DUP)) {
        __db_errx(env, DB_STR("0575", "Primary databases may not be configured with duplicates"));
        return EINVAL;
    }
    if (f_isset(dbp->flags, DB_AM_RENUMBER)) {
        __db_errx(env, DB_STR("0576",
                              "Renumbering recno databases may not be used as primary databases"));
        return EINVAL;
    }

    /*
     * It's OK for the primary and secondary to not share an environment IFF
     * the environments are local to the struct db handle.  (Specifically, cursor
     * adjustment will work correctly in this case.)  The environment being
     * local implies the environment is not configured for either locking or
     * transactions, as neither of those could work correctly.
     */
    if (dbp->env != sdbp->env &&
        (!f_isset((dbp->env)->flags, ENV_DBLOCAL) || !f_isset((sdbp->env)->flags, ENV_DBLOCAL))) {
        __db_errx(env, DB_STR("0577",
                              "The primary and secondary must be opened in the same environment"));
        return EINVAL;
    }
    if ((DB_IS_THREADED(dbp) && !DB_IS_THREADED(sdbp)) ||
        (!DB_IS_THREADED(dbp) && DB_IS_THREADED(sdbp))) {
        __db_errx(env, DB_STR("0578",
                              "The DB_THREAD setting must be the same for primary and secondary"));
        return EINVAL;
    }
    if (callback == NULL && (!f_isset(dbp->flags, DB_AM_RDONLY) || !f_isset(sdbp->flags, DB_AM_RDONLY))) {
        __db_errx(env,
                  DB_STR("0579",
                         "Callback function may be NULL only when database handles are read-only"));
        return EINVAL;
    }

    if ((ret = __db_fchk(env, "struct db->associate", flags, DB_CREATE | DB_IMMUTABLE_KEY)) != 0)
        return ret;

    return 0;
}

/*
 *	struct db->close pre/post processing.
 */
int __db_close_pp(struct db *dbp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct __env *env = dbp->env;
    ret = 0;

    /*
     * Close a struct db handle -- as a handle destructor, we can't fail.
     *
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     */
    if (flags != 0 && flags != DB_NOSYNC)
        ret = __db_ferr(env, "struct db->close", 0);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (t_ret = __db_rep_enter(dbp, 0, 0, 0)) != 0) {
        handle_check = 0;
        if (ret == 0)
            ret = t_ret;
    }

    if ((t_ret = __db_close(dbp, NULL, flags)) != 0 && ret == 0)
        ret = t_ret;

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    return ret;
}

/*
 *	struct db->cursor pre/post processing.
 */
int __db_cursor_pp(struct db *dbp, DB_TXN *txn, DBC **dbcp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    REGENV *renv;
    int rep_blocked, ret;

    struct __env *env = dbp->env;
    (*dbcp) = NULL;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->cursor");

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    rep_blocked = 0;
    if (IS_ENV_REPLICATED(env)) {
        if (!txn_is_real(txn)) {
            ret = __op_rep_enter(env, 0, 1);
            if (ret != 0)
                goto err;
            rep_blocked = 1;
        }
        renv = env->env_reginfo->primary;
        if (dbp->timestamp != renv->rep_timestamp) {
            __db_errx(env, DB_STR("0580", "replication recovery unrolled committed transactions;"
                                          "open struct db and DBcursor handles must be closed"));
            ret = DB_REP_HANDLE_DEAD;
            goto err;
        }
    }
    ret = __db_cursor_arg(dbp, flags);
    if (ret != 0)
        goto err;

    /*
     * Check for consistent transaction usage.  For now, assume this
     * cursor might be used for read operations only (in which case
     * it may not require a txn).  We'll check more stringently in
     * c_del and c_put.  (Note this means the read-op txn tests have
     * to be a subset of the write-op ones.)
     */
    if ((ret = __db_check_txn(dbp, txn, DB_LOCK_INVALIDID, 1)) != 0)
        goto err;

    ret = __db_cursor(dbp, ip, txn, dbcp, flags);

    /*
     * Register externally created cursors into the valid transaction.
     * If a family transaction was passed in, the transaction handle in
     * the cursor may not match.
     */
    if ((*dbcp) != NULL)
        txn = (*dbcp)->txn;
    if (txn != NULL && ret == 0)
        txn_cursors_insert_head(&(txn->my_cursors), *dbcp);

err: /* Release replication block on error. */
    if (ret != 0 && rep_blocked)
        (void)__op_rep_exit(env);

    env_leave(env, ip);
    return ret;
}

/*
 *	struct db->cursor.
 */
int __db_cursor(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, DBC **dbcp, uint32_t flags)
{
    DBC *dbc;
    db_lockmode_t mode;
    int ret;

    struct __env *env = dbp->env;

    if (MULTIVERSION(dbp) && txn == NULL &&
        (flags_isset(flags, DB_TXN_SNAPSHOT | DB_TXN_SERIALIZABLE) ||
         f_isset((env->env_dbenv)->flags, DB_ENV_TXN_SNAPSHOT | DB_ENV_TXN_SERIALIZABLE))) {
        /*
         * Auto-create a snapshot txn for the cursor at the isolation
         * level requested: SERIALIZABLE (SSI) if asked for explicitly or
         * defaulted by the env, otherwise plain snapshot isolation.
         */
        uint32_t txnflags =
            (flags_isset(flags, DB_TXN_SERIALIZABLE) || f_isset((env->env_dbenv)->flags, DB_ENV_TXN_SERIALIZABLE))
                ? DB_TXN_SERIALIZABLE
                : DB_TXN_SNAPSHOT;
        if ((ret = __txn_begin(env, ip, NULL, &txn, txnflags)) != 0)
            return ret;
        f_set(&txn->flags, TXN_PRIVATE);
    }


    if ((ret = __db_cursor_int(dbp, ip, txn, dbp->type, PGNO_INVALID,
                               flags_isset(flags, DB_CURSOR_BULK | DB_CURSOR_TRANSIENT | DB_RECOVER), NULL,
                               &dbc)) != 0)
        return ret;

    /*
     * If this is CDB, do all the locking in the interface, which is
     * right here.
     */
    if (env_cdb_locking(env)) {
        mode = (flags_isset(flags, DB_WRITELOCK))
                   ? DB_LOCK_WRITE
                   : ((flags_isset(flags, DB_WRITECURSOR) || txn != NULL) ? DB_LOCK_IWRITE : DB_LOCK_READ);
        ret = __lock_get(env, dbc->locker, 0, &dbc->lock_dbt, mode, &dbc->mylock);
        if (ret != 0)
            goto err;
        if (flags_isset(flags, DB_WRITECURSOR))
            f_set(&dbc->flags, DBC_WRITECURSOR);
        if (flags_isset(flags, DB_WRITELOCK))
            f_set(&dbc->flags, DBC_WRITER);
    }

    if (flags_isset(flags, DB_READ_UNCOMMITTED) || (txn != NULL && f_isset(txn->flags, TXN_READ_UNCOMMITTED)))
        f_set(&dbc->flags, DBC_READ_UNCOMMITTED);

    if (flags_isset(flags, DB_READ_COMMITTED) || (txn != NULL && f_isset(txn->flags, TXN_READ_COMMITTED)))
        f_set(&dbc->flags, DBC_READ_COMMITTED);

    *dbcp = dbc;
    return 0;

err:
    (void)__dbc_close(dbc);
    return ret;
}

/*
 *	Check struct db->cursor arguments.
 */
static int __db_cursor_arg(struct db *dbp, uint32_t flags)
{

    struct __env *env = dbp->env;

    /*
     * DB_READ_COMMITTED and DB_READ_UNCOMMITTED require locking.
     */
    if (flags_isset(flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED)) {
        if (!env_locking_on(env))
            return (__db_fnl(env, "struct db->cursor"));
    }

    flags_clear(&flags, DB_CURSOR_BULK | DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_TXN_SNAPSHOT |
           DB_TXN_SERIALIZABLE);

    /* Check for invalid function flags. */
    if (flags_isset(flags, DB_WRITECURSOR)) {
        if (DB_IS_READONLY(dbp))
            return (__db_rdonly(env, "struct db->cursor"));
        if (!env_cdb_locking(env))
            return (__db_ferr(env, "struct db->cursor", 0));
        flags_clear(&flags, DB_WRITECURSOR);
    } else if (flags_isset(flags, DB_WRITELOCK)) {
        if (DB_IS_READONLY(dbp))
            return (__db_rdonly(env, "struct db->cursor"));
        flags_clear(&flags, DB_WRITELOCK);
    }

    if (flags != 0)
        return (__db_ferr(env, "struct db->cursor", 0));

    return 0;
}

/*
 *	struct db->del pre/post processing.
 */
int __db_del_pp(struct db *dbp, DB_TXN *txn, struct db_dbt *key, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret, txn_local;

    struct __env *env = dbp->env;
    txn_local = 0;

    STRIP_AUTO_COMMIT(flags);
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->del");

#ifdef CONFIG_TEST
    if (IS_REP_MASTER(env))
        DB_TEST_WAIT(env, env->test_check);
#endif
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __db_del_arg(dbp, key, flags);
    if (ret != 0)
        goto err;

    /* Create local transaction as necessary. */
    if (IS_DB_AUTO_COMMIT(dbp, txn)) {
        if ((ret = __txn_begin(env, ip, NULL, &txn, 0)) != 0)
            goto err;
        txn_local = 1;
    }

    /* Check for consistent transaction usage. */
    if ((ret = __db_check_txn(dbp, txn, DB_LOCK_INVALIDID, 0)) != 0)
        goto err;

    ret = __db_del(dbp, ip, txn, key, flags);

err:
    if (txn_local && (t_ret = __db_txn_auto_resolve(env, txn, 0, ret)) && ret == 0)
        ret = t_ret;

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;
    env_leave(env, ip);
    __dbt_userfree(key, NULL, NULL);
    return ret;
}

/*
 *	Check struct db->delete arguments.
 */
static int __db_del_arg(struct db *dbp, struct db_dbt *key, uint32_t flags)
{
    int ret;

    struct __env *env = dbp->env;

    /* Check for changes to a read-only tree. */
    if (DB_IS_READONLY(dbp))
        return (__db_rdonly(env, "struct db->del"));

    /* Check for invalid function flags. */
    switch (flags) {
    case DB_CONSUME:
        if (dbp->type != DB_QUEUE)
            return (__db_ferr(env, "struct db->del", 0));
        goto copy;
    case DB_MULTIPLE:
    case DB_MULTIPLE_KEY:
        if (!f_isset(key->flags, DB_DBT_BULK)) {
            __db_errx(env, DB_STR("0581",
                                  "struct db->del with DB_MULTIPLE(_KEY) requires multiple key records"));
            return EINVAL;
        }
        /* FALL THROUGH */
    case 0:
copy:
        if ((ret = __dbt_usercopy(env, key)) != 0)
            return ret;
        break;
    default:
        return (__db_ferr(env, "struct db->del", 0));
    }

    return 0;
}

/*
 *	struct db->exists implementation.
 */
int __db_exists(struct db *dbp, DB_TXN *txn, struct db_dbt *key, uint32_t flags)
{
    struct db_dbt data;
    int ret;

    /*
     * Most flag checking is done in the struct db->get call, we only check for
     * specific incompatibilities here.  This saves making __get_arg
     * aware of the exist method's API constraints.
     */
    STRIP_AUTO_COMMIT(flags);

    if ((ret = __db_fchk(dbp->env, "struct db->exists", flags,
                         DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW)) != 0)
        return ret;

    /*
     * Configure a data struct db_dbt that returns no bytes so there's no copy
     * of the data.
     */
    memset(&data, 0, sizeof(data));
    data.dlen = 0;
    data.flags = DB_DBT_PARTIAL | DB_DBT_USERMEM;

    return (dbp->get(dbp, txn, key, &data, flags));
}

/*
 *	struct db->fd pre/post processing.
 */
int __db_fd_pp(struct db *dbp, int *fdp)
{
    DB_FH *fhp;
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct __env *env = dbp->env;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->fd");

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, 0)) != 0)
        goto err;

    /*
     * !!!
     * There's no argument checking to be done.
     *
     * !!!
     * The actual method call is simple, do it inline.
     *
     * XXX
     * Truly spectacular layering violation.
     */
    ret = __mp_xxx_fh(dbp->mpf, &fhp);
    if (ret == 0) {
        if (fhp == NULL) {
            *fdp = -1;
            __db_errx(env, DB_STR("0582", "Database does not have a valid file handle"));
            ret = ENOENT;
        } else
            *fdp = fhp->fd;
    }

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

err:
    env_leave(env, ip);
    return ret;
}

/*
 *	struct db->get pre/post processing.
 */
int __db_get_pp(struct db *dbp, DB_TXN *txn, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ignore_lease, ret, t_ret, txn_local;

    struct __env *env = dbp->env;
    uint32_t mode = 0;
    txn_local = 0;

    STRIP_AUTO_COMMIT(flags);
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->get");

    ignore_lease = flags_isset(flags, DB_IGNORE_LEASE) ? 1 : 0;
    flags_clear(&flags, DB_IGNORE_LEASE);

    ret = __db_get_arg(dbp, key, data, flags);
    if (ret != 0) {
        __dbt_userfree(key, NULL, data);
        return ret;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    if (flags_isset(flags, DB_READ_UNCOMMITTED))
        mode = DB_READ_UNCOMMITTED;
    else if ((flags & DB_OPFLAGS_MASK) == DB_CONSUME ||
             (flags & DB_OPFLAGS_MASK) == DB_CONSUME_WAIT) {
        mode = DB_WRITELOCK;
        if (IS_DB_AUTO_COMMIT(dbp, txn)) {
            if ((ret = __txn_begin(env, ip, NULL, &txn, 0)) != 0)
                goto err;
            txn_local = 1;
        }
    }

    /* Check for consistent transaction usage. */
    if ((ret = __db_check_txn(dbp, txn, DB_LOCK_INVALIDID,
                              mode == DB_WRITELOCK || flags_isset(flags, DB_RMW) ? 0 : 1)) != 0)
        goto err;

    ret = __db_get(dbp, ip, txn, key, data, flags);
    /*
     * Check for master leases.
     */
    if (ret == 0 && IS_REP_MASTER(env) && IS_USING_LEASES(env) && !ignore_lease)
        ret = __rep_lease_check(env, 1);

err:
    if (txn_local && (t_ret = __db_txn_auto_resolve(env, txn, 0, ret)) && ret == 0)
        ret = t_ret;

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    __dbt_userfree(key, NULL, data);
    return ret;
}

/*
 *	struct db->get.
 */
int __db_get(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    DBC *dbc;
    int ret, t_ret;

    /*
     * The DB_CURSOR_TRANSIENT flag indicates that we're just doing a single
     * operation with this cursor, and that in case of error we don't need
     * to restore it to its old position.  Thus, we can perform the get
     * without duplicating the cursor, saving some cycles in this common
     * case.
     */
    uint32_t mode = DB_CURSOR_TRANSIENT;
    if (flags_isset(flags, DB_READ_UNCOMMITTED)) {
        mode |= DB_READ_UNCOMMITTED;
        flags_clear(&flags, DB_READ_UNCOMMITTED);
    } else if (flags_isset(flags, DB_READ_COMMITTED)) {
        mode |= DB_READ_COMMITTED;
        flags_clear(&flags, DB_READ_COMMITTED);
    } else if ((flags & DB_OPFLAGS_MASK) == DB_CONSUME ||
               (flags & DB_OPFLAGS_MASK) == DB_CONSUME_WAIT)
        mode |= DB_WRITELOCK;

    ret = __db_cursor(dbp, ip, txn, &dbc, mode);
    if (ret != 0)
        return ret;

    DEBUG_LREAD(dbc, txn, "struct db->get", key, NULL, flags);

    /*
     * The semantics of bulk gets are different for struct db->get vs DBC->get.
     * Mark the cursor so the low-level bulk get routines know which
     * behavior we want.
     */
    f_set(&dbc->flags, DBC_FROM_DB_GET);

    /*
     * SET_RET_MEM indicates that if key and/or data have no struct db_dbt
     * flags set and struct db manages the returned-data memory, that memory
     * will belong to this handle, not to the underlying cursor.
     */
    set_ret_mem_db(dbc, dbp);

    if (flags_isset(flags, ~(DB_RMW | DB_MULTIPLE)) == 0)
        flags_set(&flags, DB_SET);

#ifdef HAVE_PARTITION
    if (f_isset(dbc->flags, DBC_PARTITIONED))
        ret = __partc_get(dbc, key, data, flags);
    else
#endif
        ret = __dbc_get(dbc, key, data, flags);

    if (dbc != NULL && (t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	struct db->get argument checking, used by both struct db->get and struct db->pget.
 */
static int __db_get_arg(const struct db *dbp, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    int dirty, multi, ret;

    struct __env *env = dbp->env;

    /*
     * Check for read-modify-write validity.  DB_RMW doesn't make sense
     * with CDB cursors since if you're going to write the cursor, you
     * had to create it with DB_WRITECURSOR.  Regardless, we check for
     * env_locking_on and not STD_LOCKING, as we don't want to disallow it.
     * If this changes, confirm that struct db does not itself set the DB_RMW
     * flag in a path where CDB may have been configured.
     */
    dirty = 0;
    if (flags_isset(flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW)) {
        if (!env_locking_on(env))
            return (__db_fnl(env, "struct db->get"));
        if ((ret = __db_fcchk(env, "struct db->get", flags, DB_READ_UNCOMMITTED, DB_READ_COMMITTED)) != 0)
            return ret;
        if (flags_isset(flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED))
            dirty = 1;
        flags_clear(&flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW);
    }

    multi = 0;
    if (flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY)) {
        if (flags_isset(flags, DB_MULTIPLE_KEY))
            goto multi_err;
        multi = flags_isset(flags, DB_MULTIPLE) ? 1 : 0;
        flags_clear(&flags, DB_MULTIPLE);
    }

    /* Check for invalid function flags. */
    switch (flags) {
    case DB_GET_BOTH:
        if ((ret = __dbt_usercopy(env, data)) != 0)
            return ret;
        /* FALLTHROUGH */
    case 0:
        if ((ret = __dbt_usercopy(env, key)) != 0) {
            __dbt_userfree(key, NULL, data);
            return ret;
        }
        break;
    case DB_SET_RECNO:
        if (!f_isset(dbp->flags, DB_AM_RECNUM))
            goto err;
        ret = __dbt_usercopy(env, key);
        if (ret != 0)
            return ret;
        break;
    case DB_CONSUME:
    case DB_CONSUME_WAIT:
        if (dirty) {
            __db_errx(
                env,
                DB_STR_A("0583", "%s is not supported with DB_CONSUME or DB_CONSUME_WAIT", "%s"),
                flags_isset(flags, DB_READ_UNCOMMITTED) ? "DB_READ_UNCOMMITTED" : "DB_READ_COMMITTED");
            return EINVAL;
        }
        if (multi)
multi_err:
            return (__db_ferr(env, "struct db->get", 1));
        if (dbp->type == DB_QUEUE)
            break;
        /* FALLTHROUGH */
    default:
err:
        return (__db_ferr(env, "struct db->get", 0));
    }

    /*
     * Check for invalid key/data flags.
     */
    if ((ret = __dbt_ferr(dbp, "key", key, DB_RETURNS_A_KEY(dbp, flags))) != 0)
        return ret;

    if (f_isset(data->flags, DB_DBT_READONLY)) {
        __db_errx(env, DB_STR("0584", "DB_DBT_READONLY should not be set on data struct db_dbt."));
        return EINVAL;
    }
    ret = __dbt_ferr(dbp, "data", data, 1);
    if (ret != 0)
        return ret;

    if (multi) {
        if (!f_isset(data->flags, DB_DBT_USERMEM)) {
            __db_errx(env, DB_STR("0585", "DB_MULTIPLE requires DB_DBT_USERMEM be set"));
            return EINVAL;
        }
        if (f_isset(key->flags, DB_DBT_PARTIAL) || f_isset(data->flags, DB_DBT_PARTIAL)) {
            __db_errx(env, DB_STR("0586", "DB_MULTIPLE does not support DB_DBT_PARTIAL"));
            return EINVAL;
        }
        if (data->ulen < 1024 || data->ulen < dbp->pgsize || data->ulen % 1024 != 0) {
            __db_errx(env, DB_STR("0587", "DB_MULTIPLE buffers must be aligned, "
                                          "at least page size and multiples of 1KB"));
            return EINVAL;
        }
    }

    /* Check invalid partial key. */
    if (f_isset(key->flags, DB_DBT_PARTIAL) &&
        !(flags_isset(flags, DB_CONSUME) && flags_isset(flags, DB_CONSUME_WAIT) && flags_isset(flags, DB_SET_RECNO))) {
        __db_errx(env, DB_STR("0708", "Invalid positioning flag combined with DB_DBT_PARTIAL"));
        return EINVAL;
    }

    return 0;
}

/*
 *	Fetch N scattered keys in one API crossing.
 *
 *	Semantically identical to calling struct db->get() once per key: each key is
 *	looked up by its own B-tree descent, with its own page read lock (or
 *	SIREAD marker under DB_TXN_SERIALIZABLE), and per-key results land in
 *	data[i]/ret[i] exactly as the individual call would return them.  What
 *	is amortized is only the PER-CALL overhead: one env_enter/env_leave,
 *	one replication-block check, one transaction-consistency check, and
 *	above all ONE cursor allocate/free pair (cursor-queue partition mutex
 *	acquisitions) instead of N.
 *
 *	This is a free function rather than a struct db method because adding a method
 *	pointer to struct db would change both sizeof(struct db) (public ABI) and
 *	__env_struct_sig() (src/env/env_sig.c hashes struct db), and the
 *	latter makes env_region.c refuse to attach existing environments.
 *
 *	On return every rets[i] holds that key's individual return code (0,
 *	DB_NOTFOUND, DB_BUFFER_SMALL, ...).  The function's own return value is
 *	0 if every key succeeded or was merely not found, otherwise the first
 *	non-0/non-DB_NOTFOUND per-key code -- and lookups stop at the first
 *	such error, exactly where a caller looping over struct db->get() and breaking
 *	on error would stop.  rets may be NULL if the caller does not need
 *	per-key codes.
 *
 * EXTERN: int db_get_multiple __P((struct db *, DB_TXN *,
 * EXTERN:     struct db_dbt *, struct db_dbt *, int *, uint32_t, uint32_t));
 */
int db_get_multiple(struct db *dbp, DB_TXN *txn, struct db_dbt *keys, struct db_dbt *datas, int *rets, uint32_t nkeys,
    uint32_t flags)
{
    DBC *dbc;
    DB_THREAD_INFO *ip;
    struct __env *env;
    uint32_t i, mode;
    int handle_check, ignore_lease, ret, t_ret;

    env = dbp->env;
    dbc = NULL;
    ret = 0;

    STRIP_AUTO_COMMIT(flags);
    DB_ILLEGAL_BEFORE_OPEN(dbp, "db_get_multiple");

    if (keys == NULL || datas == NULL)
        return EINVAL;
    if (nkeys == 0)
        return 0;

    ignore_lease = flags_isset(flags, DB_IGNORE_LEASE) ? 1 : 0;
    flags_clear(&flags, DB_IGNORE_LEASE);

    /*
     * Only the read flags that are meaningful per-key and cheap to hold
     * constant across the batch are accepted.  DB_MULTIPLE, DB_CONSUME*,
     * DB_SET_RECNO and the positioning flags are deliberately rejected:
     * they either change the cursor's position semantics (which the batch
     * resets between keys) or return bulk buffers, and supporting them here
     * would not be equivalent to the per-key path.
     */
    if (flags_isset(flags, ~(DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW | DB_GET_BOTH)) != 0)
        return (__db_ferr(env, "db_get_multiple", 0));
    if (flags_isset(flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW) && !env_locking_on(env))
        return (__db_fnl(env, "db_get_multiple"));
    if ((ret = __db_fcchk(env, "db_get_multiple", flags, DB_READ_UNCOMMITTED, DB_READ_COMMITTED)) !=
        0)
        return ret;

    /* Per-key argument checks, before any state is entered. */
    for (i = 0; i < nkeys; i++) {
        if ((ret = __dbt_ferr(dbp, "key", &keys[i], DB_RETURNS_A_KEY(dbp, flags))) != 0)
            return ret;
        if (f_isset((&datas[i])->flags, DB_DBT_READONLY)) {
            __db_errx(env, DB_STR("0750", "DB_DBT_READONLY should not be set on data struct db_dbt."));
            return EINVAL;
        }
        if ((ret = __dbt_ferr(dbp, "data", &datas[i], 1)) != 0)
            return ret;
    }

    /*
     * Realize any DB_DBT_USERCOPY key/data up front, as struct db->get's argument
     * checking does, and free them all on exit.  Doing this before
     * env_enter matches struct db->get, whose __db_get_arg runs outside the
     * environment.
     */
    for (i = 0; i < nkeys; i++) {
        if (flags_isset(flags, DB_GET_BOTH) && (ret = __dbt_usercopy(env, &datas[i])) != 0)
            goto ufree;
        if ((ret = __dbt_usercopy(env, &keys[i])) != 0)
            goto ufree;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block -- once for the whole batch. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    /* Check for consistent transaction usage -- once for the batch. */
    if ((ret = __db_check_txn(dbp, txn, DB_LOCK_INVALIDID, flags_isset(flags, DB_RMW) ? 0 : 1)) != 0)
        goto err;

    /*
     * Open one cursor for the whole batch.  DB_CURSOR_TRANSIENT is what
     * struct db->get uses: it says this cursor does no position restoration on
     * error, which is what lets __dbc_iget operate on the cursor itself
     * rather than a duplicate.  Every key is a fresh DB_SET search, and
     * __bamc_search's DISCARD_CUR drops the previous key's page and (per
     * __TLPUT) its read lock when there is no transaction -- identical to
     * what closing and reopening the cursor did.
     */
    mode = DB_CURSOR_TRANSIENT;
    if (flags_isset(flags, DB_READ_UNCOMMITTED))
        mode |= DB_READ_UNCOMMITTED;
    else if (flags_isset(flags, DB_READ_COMMITTED))
        mode |= DB_READ_COMMITTED;
    if ((ret = __db_cursor(dbp, ip, txn, &dbc, mode)) != 0)
        goto err;
    f_set(&dbc->flags, DBC_FROM_DB_GET);
    set_ret_mem_db(dbc, dbp);

    for (i = 0; i < nkeys; i++) {
        uint32_t kflags;

        kflags = (flags & (DB_RMW | DB_GET_BOTH));
        if (!flags_isset(flags, DB_GET_BOTH))
            kflags |= DB_SET;

        DEBUG_LREAD(dbc, txn, "db_get_multiple", &keys[i], NULL, flags);
#ifdef HAVE_PARTITION
        if (f_isset(dbc->flags, DBC_PARTITIONED))
            t_ret = __partc_get(dbc, &keys[i], &datas[i], kflags);
        else
#endif
            t_ret = __dbc_get(dbc, &keys[i], &datas[i], kflags);
        if (rets != NULL)
            rets[i] = t_ret;
        if (t_ret != 0 && t_ret != DB_NOTFOUND) {
            /*
             * Stop where a caller looping over struct db->get() and
             * breaking on error would stop.  Any remaining rets[]
             * entries are left as the caller supplied them.
             */
            ret = t_ret;
            break;
        }
    }

    /*
     * Master-lease check: one per call, as struct db->get does.  A lease covers
     * the reads performed under it, so checking once after the batch is the
     * same guarantee N calls would give -- with the batch, a lease that
     * expires mid-batch fails the whole batch.
     */
    if (ret == 0 && IS_REP_MASTER(env) && IS_USING_LEASES(env) && !ignore_lease)
        ret = __rep_lease_check(env, 1);

err:
    if (dbc != NULL && (t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
ufree:
    for (i = 0; i < nkeys; i++)
        __dbt_userfree(&keys[i], NULL, &datas[i]);
    return ret;
}

/*
 *	struct db->join pre/post processing.
 */
int __db_join_pp(struct db *primary, DBC **curslist, DBC **dbcp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct __env *env = primary->env;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(primary, 1, 0, txn_is_real(curslist[0]->txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __db_join_arg(primary, curslist, flags);
    if (ret == 0)
        ret = __db_join(primary, curslist, dbcp, flags);

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

err:
    env_leave(env, ip);
    return ret;
}

/*
 *	Check struct db->join arguments.
 */
static int __db_join_arg(struct db *primary, DBC **curslist, uint32_t flags)
{
    DB_TXN *txn;
    int i;

    struct __env *env = primary->env;

    switch (flags) {
    case 0:
    case DB_JOIN_NOSORT:
        break;
    default:
        return (__db_ferr(env, "struct db->join", 0));
    }

    if (curslist == NULL || curslist[0] == NULL) {
        __db_errx(env,
                  DB_STR("0588", "At least one secondary cursor must be specified to struct db->join"));
        return EINVAL;
    }

    txn = curslist[0]->txn;
    for (i = 1; curslist[i] != NULL; i++)
        if (curslist[i]->txn != txn) {
            __db_errx(env, DB_STR("0589", "All secondary cursors must share the same transaction"));
            return EINVAL;
        }

    return 0;
}

/*
 *	struct db->key_range pre/post processing.
 */
int __db_key_range_pp(struct db *dbp, DB_TXN *txn, struct db_dbt *key, struct db_key_range *kr, uint32_t flags)
{
    DBC *dbc;
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct __env *env = dbp->env;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->key_range");

    /*
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     */
    if (flags != 0)
        return (__db_ferr(env, "struct db->key_range", 0));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    /* Check for consistent transaction usage. */
    if ((ret = __db_check_txn(dbp, txn, DB_LOCK_INVALIDID, 1)) != 0)
        goto err;

    /*
     * !!!
     * The actual method call is simple, do it inline.
     */
    switch (dbp->type) {
    case DB_BTREE:
        if ((ret = __dbt_usercopy(env, key)) != 0)
            goto err;

        /* Acquire a cursor. */
        ret = __db_cursor(dbp, ip, txn, &dbc, 0);
        if (ret != 0) {
            __dbt_userfree(key, NULL, NULL);
            break;
        }

        DEBUG_LWRITE(dbc, NULL, "bam_key_range", NULL, NULL, 0);
#ifdef HAVE_PARTITION
        if (DB_IS_PARTITIONED(dbp))
            ret = __part_key_range(dbc, key, kr, flags);
        else
#endif
            ret = __bam_key_range(dbc, key, kr, flags);

        if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
            ret = t_ret;
        __dbt_userfree(key, NULL, NULL);
        break;
    case DB_HASH:
    case DB_QUEUE:
    case DB_RECNO:
        ret = __dbh_am_chk(dbp, DB_OK_BTREE);
        break;
    case DB_UNKNOWN:
    default:
        ret = __db_unknown_type(env, "struct db->key_range", dbp->type);
        break;
    }

err: /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    return ret;
}

/*
 *	struct db->open pre/post processing.
 */
int __db_open_pp(struct db *dbp, DB_TXN *txn, const char *fname, const char *dname, DBTYPE type,
    uint32_t flags, int mode)
{
    DB_THREAD_INFO *ip;
    int handle_check, nosync, remove_me, ret, t_ret, txn_local;

    struct __env *env = dbp->env;
    nosync = 1;
    handle_check = remove_me = txn_local = 0;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /*
     * Save the flags.  We do this here because we don't pass all of the
     * flags down into the actual struct db->open method call, we strip
     * DB_AUTO_COMMIT at this layer.
     */
    dbp->open_flags = flags;

    /* Save the current struct db handle flags for refresh. */
    dbp->orig_flags = dbp->flags;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    /*
     * A replication client can't create a database, but it's convenient to
     * allow a repmgr application to specify DB_CREATE anyway.  Thus for
     * such an application the meaning of DB_CREATE becomes "create it if
     * I'm a master, and otherwise ignore the flag".  A repmgr application
     * running as master can't be sure that it won't spontaneously become a
     * client, so there's a race condition.
     */
    if (IS_REP_CLIENT(env) && !f_isset(dbp->flags, DB_AM_NOT_DURABLE))
        flags_clear(&flags, DB_CREATE);

    /*
     * Create local transaction as necessary, check for consistent
     * transaction usage.
     */
    if (IS_ENV_AUTO_COMMIT(env, txn, flags)) {
        ret = __db_txn_auto_init(env, ip, &txn);
        if (ret != 0)
            goto err;
        txn_local = 1;
    } else if (txn != NULL && !env_txn_on(env) && (!env_cdb_locking(env) || !f_isset(txn->flags, TXN_FAMILY))) {
        ret = __db_not_txn_env(env);
        goto err;
    }
    flags_clear(&flags, DB_AUTO_COMMIT);

    /*
     * We check arguments after possibly creating a local transaction,
     * which is unusual -- the reason is some flags are illegal if any
     * kind of transaction is in effect.
     */
    ret = __db_open_arg(dbp, txn, fname, dname, type, flags);
    if (ret == 0)
        if ((ret = __db_open(dbp, ip, txn, fname, dname, type, flags, mode, PGNO_BASE_MD)) != 0)
            goto txnerr;

    /*
     * You can open the database that describes the subdatabases in the
     * rest of the file read-only.  The content of each key's data is
     * unspecified and applications should never be adding new records
     * or updating existing records.  However, during recovery, we need
     * to open these databases R/W so we can redo/undo changes in them.
     * Likewise, we need to open master databases read/write during
     * rename and remove so we can be sure they're fully sync'ed, so
     * we provide an override flag for the purpose.
     */
    if (dname == NULL && !env_is_recovering(env) && !flags_isset(flags, DB_RDONLY) && !flags_isset(flags, DB_RDWRMASTER) &&
        f_isset(dbp->flags, DB_AM_SUBDB)) {
        __db_errx(env, DB_STR("0590",
                              "files containing multiple databases may only be opened read-only"));
        ret = EINVAL;
        goto txnerr;
    }

    /*
     * Success: file creations have to be synchronous, otherwise we don't
     * care.
     */
    if (f_isset(dbp->flags, DB_AM_CREATED | DB_AM_CREATED_MSTR))
        nosync = 0;

    /* Success: don't discard the file on close. */
    f_clear(&dbp->flags, DB_AM_DISCARD | DB_AM_CREATED | DB_AM_CREATED_MSTR);

    /*
     * If not transactional, remove the databases/subdatabases if it is
     * persistent.  If we're transactional, the child transaction abort
     * cleans up.
     */
txnerr:
    if (ret != 0 && !txn_is_real(txn)) {
        remove_me = (f_isset(dbp->flags, DB_AM_CREATED) && (fname != NULL || dname != NULL)) ? 1 : 0;
        if (f_isset(dbp->flags, DB_AM_CREATED_MSTR) || (dname == NULL && remove_me))
            /* Remove file. */
            (void)__db_remove_int(dbp, ip, txn, fname, NULL, DB_FORCE);
        else if (remove_me)
            /* Remove subdatabase. */
            (void)__db_remove_int(dbp, ip, txn, fname, dname, DB_FORCE);
    }

    if (txn_local && (t_ret = __db_txn_auto_resolve(env, txn, nosync, ret)) && ret == 0)
        ret = t_ret;

err: /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    return ret;
}

/*
 *	Check struct db->open arguments.
 */
static int __db_open_arg(struct db *dbp, DB_TXN *txn, const char *fname, const char *dname, DBTYPE type,
    uint32_t flags)
{
    uint32_t ok_flags;
    int ret;

    struct __env *env = dbp->env;

    /* Validate arguments. */
#undef OKFLAGS
#define OKFLAGS                                                                                    \
    (DB_AUTO_COMMIT | DB_CREATE | DB_EXCL | DB_FCNTL_LOCKING | DB_MULTIVERSION | DB_NOMMAP |       \
     DB_NO_AUTO_COMMIT | DB_RDONLY | DB_RDWRMASTER | DB_READ_UNCOMMITTED | DB_THREAD |             \
     DB_TRUNCATE)
    if ((ret = __db_fchk(env, "struct db->open", flags, OKFLAGS)) != 0)
        return ret;
    if (flags_isset(flags, DB_EXCL) && !flags_isset(flags, DB_CREATE))
        return (__db_ferr(env, "struct db->open", 1));
    if (flags_isset(flags, DB_RDONLY) && flags_isset(flags, DB_CREATE))
        return (__db_ferr(env, "struct db->open", 1));

    switch (type) {
    case DB_UNKNOWN:
        if (flags_isset(flags, DB_CREATE | DB_TRUNCATE)) {
            __db_errx(env,
                      DB_STR("0592", "DB_UNKNOWN type specified with DB_CREATE or DB_TRUNCATE"));
            return EINVAL;
        }
        ok_flags = 0;
        break;
    case DB_BTREE:
        ok_flags = DB_OK_BTREE;
        break;
    case DB_HASH:
#ifndef HAVE_HASH
        return (__db_no_hash_am(env));
#endif
        ok_flags = DB_OK_HASH;
        break;
    case DB_HEAP:
        ok_flags = DB_OK_HEAP;
        break;
    case DB_QUEUE:
#ifndef HAVE_QUEUE
        return (__db_no_queue_am(env));
#endif
        ok_flags = DB_OK_QUEUE;
        break;
    case DB_RECNO:
        ok_flags = DB_OK_RECNO;
        break;
    default:
        __db_errx(env, DB_STR_A("0593", "unknown type: %lu", "%lu"), (unsigned long)type);
        return EINVAL;
    }
    if (ok_flags)
        DB_ILLEGAL_METHOD(dbp, ok_flags);

    /* The environment may have been created, but never opened. */
    if (!env_isset_flags(env, ENV_DBLOCAL | ENV_OPEN_CALLED)) {
        __db_errx(env, DB_STR("0594", "database environment not yet opened"));
        return EINVAL;
    }

    /*
     * Historically, you could pass in an environment that didn't have a
     * mpool, and struct db would create a private one behind the scenes.  This
     * no longer works.
     */
    if (!env_isset_flags(env, ENV_DBLOCAL) && !env_mpool_on(env)) {
        __db_errx(env, DB_STR("0595", "environment did not include a memory pool"));
        return EINVAL;
    }

    /*
     * You can't specify threads during struct db->open if subsystems in the
     * environment weren't configured with them.
     */
    if (flags_isset(flags, DB_THREAD) && !env_isset_flags(env, ENV_DBLOCAL | ENV_THREAD)) {
        __db_errx(env, DB_STR("0596", "environment not created using DB_THREAD"));
        return EINVAL;
    }

    /* Exclusive database handles cannot be threaded.*/
    if (flags_isset(flags, DB_THREAD) && f2_isset(dbp, DB2_AM_EXCL)) {
        __db_errx(env, DB_STR("0744", "Exclusive database handles cannot be threaded."));
        return EINVAL;
    }

    /* Exclusive database handles require transactional environments. */
    if (f2_isset(dbp, DB2_AM_EXCL) && !env_txn_on(env)) {
        __db_errx(env,
                  DB_STR("0745", "Exclusive database handles require transactional environments."));
        return EINVAL;
    }

    /* Replication clients cannot open exclusive database handles. */
    if (f2_isset(dbp, DB2_AM_EXCL) && IS_REP_CLIENT(env)) {
        __db_errx(
            env,
            DB_STR("0746", "Exclusive database handles cannot be opened on replication clients."));
        return EINVAL;
    }

    /* DB_MULTIVERSION requires a database configured for transactions. */
    if (flags_isset(flags, DB_MULTIVERSION) && !txn_is_real(txn)) {
        __db_errx(env, DB_STR("0597", "DB_MULTIVERSION illegal without a transaction specified"));
        return EINVAL;
    }

    if (flags_isset(flags, DB_MULTIVERSION) && type == DB_QUEUE) {
        __db_errx(env, DB_STR("0598", "DB_MULTIVERSION illegal with queue databases"));
        return EINVAL;
    }

    /* DB_TRUNCATE is neither transaction recoverable nor lockable. */
    if (flags_isset(flags, DB_TRUNCATE) && (env_locking_on(env) || txn != NULL)) {
        __db_errx(env, DB_STR_A("0599", "DB_TRUNCATE illegal with %s specified", "%s"),
                  env_locking_on(env) ? "locking" : "transactions");
        return EINVAL;
    }

    /* Subdatabase checks. */
    if (dname != NULL) {
        /*
         * DB_TRUNCATE truncates the FILE, and a subdatabase is only part
         * of one.  Unchecked, the pre-open in __db_open truncates the
         * whole file to zero bytes, destroying every other subdatabase
         * in it, and the open then fails anyway.  Refuse before any file
         * is touched.  A named in-memory database (fname == NULL) has no
         * file, so it is left as it was.
         */
        if (flags_isset(flags, DB_TRUNCATE) && fname != NULL) {
            __db_errx(env, DB_STR("5384", "DB_TRUNCATE illegal with a subdatabase name: it would "
                                          "truncate the whole file"));
            return EINVAL;
        }

        /* QAM can only be done on in-memory subdatabases. */
        if (type == DB_QUEUE && fname != NULL) {
            __db_errx(env, DB_STR("0600", "Queue databases must be one-per-file"));
            return EINVAL;
        }

        /*
         * Named in-memory databases can't support certain flags,
         * so check here.
         */
        if (fname == NULL)
            f_clear(&dbp->flags, DB_AM_CHKSUM | DB_AM_ENCRYPT);
    }

    return 0;
}

/*
 *	struct db->pget pre/post processing.
 */
int __db_pget_pp(struct db *dbp, DB_TXN *txn, struct db_dbt *skey, struct db_dbt *pkey, struct db_dbt *data, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ignore_lease, ret, t_ret;

    struct __env *env = dbp->env;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->pget");

    ignore_lease = flags_isset(flags, DB_IGNORE_LEASE) ? 1 : 0;
    flags_clear(&flags, DB_IGNORE_LEASE);

    if ((ret = __db_pget_arg(dbp, pkey, flags)) != 0 ||
        (ret = __db_get_arg(dbp, skey, data, flags)) != 0) {
        __dbt_userfree(skey, pkey, data);
        return ret;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __db_pget(dbp, ip, txn, skey, pkey, data, flags);
    /*
     * Check for master leases.
     */
    if (ret == 0 && IS_REP_MASTER(env) && IS_USING_LEASES(env) && !ignore_lease)
        ret = __rep_lease_check(env, 1);

err: /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    __dbt_userfree(skey, pkey, data);
    return ret;
}

/*
 *	struct db->pget.
 */
int __db_pget(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, struct db_dbt *skey, struct db_dbt *pkey, struct db_dbt *data,
    uint32_t flags)
{
    DBC *dbc;
    int ret, t_ret;

    uint32_t mode = DB_CURSOR_TRANSIENT;
    if (flags_isset(flags, DB_READ_UNCOMMITTED)) {
        mode |= DB_READ_UNCOMMITTED;
        flags_clear(&flags, DB_READ_UNCOMMITTED);
    } else if (flags_isset(flags, DB_READ_COMMITTED)) {
        mode |= DB_READ_COMMITTED;
        flags_clear(&flags, DB_READ_COMMITTED);
    }

    ret = __db_cursor(dbp, ip, txn, &dbc, mode);
    if (ret != 0)
        return ret;

    set_ret_mem_db(dbc, dbp);

    DEBUG_LREAD(dbc, txn, "__db_pget", skey, NULL, flags);

    /*
     * !!!
     * The actual method call is simple, do it inline.
     *
     * The underlying cursor pget will fill in a default struct db_dbt for null
     * pkeys, and use the cursor's returned-key memory internally to
     * store any intermediate primary keys.  However, we've just set
     * the returned-key memory to the struct db handle's key memory, which
     * is unsafe to use if the struct db handle is threaded.  If the pkey
     * argument is NULL, use the DBC-owned returned-key memory
     * instead;  it'll go away when we close the cursor before we
     * return, but in this case that's just fine, as we're not
     * returning the primary key.
     */
    if (pkey == NULL)
        dbc->rkey = &dbc->my_rkey;

    /*
     * The cursor is just a perfectly ordinary secondary database cursor.
     * Call its c_pget() method to do the dirty work.
     */
    if (flags == 0 || flags == DB_RMW)
        flags |= DB_SET;

    ret = __dbc_pget(dbc, skey, pkey, data, flags);

    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Check struct db->pget arguments.
 */
static int __db_pget_arg(struct db *dbp, struct db_dbt *pkey, uint32_t flags)
{
    int ret;

    struct __env *env = dbp->env;

    if (!f_isset(dbp->flags, DB_AM_SECONDARY)) {
        __db_errx(env, DB_STR("0601", "struct db->pget may only be used on secondary indices"));
        return EINVAL;
    }

    if (flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY)) {
        __db_errx(
            env,
            DB_STR("0602", "DB_MULTIPLE and DB_MULTIPLE_KEY may not be used on secondary indices"));
        return EINVAL;
    }

    /* DB_CONSUME makes no sense on a secondary index. */
    flags_clear(&flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW);
    switch (flags) {
    case DB_CONSUME:
    case DB_CONSUME_WAIT:
        return (__db_ferr(env, "struct db->pget", 0));
    default:
        /* __db_get_arg will catch the rest. */
        break;
    }

    /*
     * We allow the pkey field to be NULL, so that we can make the
     * two-struct db_dbt get calls into wrappers for the three-struct db_dbt ones.
     */
    if (pkey != NULL && (ret = __dbt_ferr(dbp, "primary key", pkey, 1)) != 0)
        return ret;

    /* Check invalid partial pkey. */
    if (pkey != NULL && f_isset(pkey->flags, DB_DBT_PARTIAL)) {
        __db_errx(env, DB_STR("0709", "The primary key returned by pget can't be partial"));
        return EINVAL;
    }

    if (flags == DB_GET_BOTH) {
        /* The pkey field can't be NULL if we're doing a DB_GET_BOTH. */
        if (pkey == NULL) {
            __db_errx(env,
                      DB_STR("0603", "DB_GET_BOTH on a secondary index requires a primary key"));
            return EINVAL;
        }
        ret = __dbt_usercopy(env, pkey);
        if (ret != 0)
            return ret;
    }

    return 0;
}

/*
 *	struct db->put pre/post processing.
 */
int __db_put_pp(struct db *dbp, DB_TXN *txn, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, txn_local, t_ret;

    struct __env *env = dbp->env;
    txn_local = 0;

    STRIP_AUTO_COMMIT(flags);
    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->put");

    ret = __db_put_arg(dbp, key, data, flags);
    if (ret != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    /* Create local transaction as necessary. */
    if (IS_DB_AUTO_COMMIT(dbp, txn)) {
        if ((ret = __txn_begin(env, ip, NULL, &txn, 0)) != 0)
            goto err;
        txn_local = 1;
    }

    /* Check for consistent transaction usage. */
    if ((ret = __db_check_txn(dbp, txn, DB_LOCK_INVALIDID, 0)) != 0)
        goto err;

    ret = __db_put(dbp, ip, txn, key, data, flags);

err:
    if (txn_local && (t_ret = __db_txn_auto_resolve(env, txn, 0, ret)) && ret == 0)
        ret = t_ret;

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    __dbt_userfree(key, NULL, data);
    return ret;
}

/*
 *	Check struct db->put arguments.
 */
static int __db_put_arg(struct db *dbp, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    int ret, returnkey;

    struct __env *env = dbp->env;
    returnkey = 0;

    /* Check for changes to a read-only tree. */
    if (DB_IS_READONLY(dbp))
        return (__db_rdonly(env, "struct db->put"));

    /* Check for puts on a secondary. */
    if (f_isset(dbp->flags, DB_AM_SECONDARY)) {
        __db_errx(env, DB_STR("0604", "struct db->put forbidden on secondary indices"));
        return EINVAL;
    }

    if (flags_isset(flags, DB_MULTIPLE_KEY | DB_MULTIPLE)) {
        if (flags_isset(flags, DB_MULTIPLE) && flags_isset(flags, DB_MULTIPLE_KEY))
            goto err;

        switch (flags_isset(flags, DB_OPFLAGS_MASK)) {
        case 0:
        case DB_OVERWRITE_DUP:
            break;
        default:
            __db_errx(
                env,
                DB_STR("0605",
                       "struct db->put: DB_MULTIPLE(_KEY) can only be combined with DB_OVERWRITE_DUP"));
            return EINVAL;
        }

        if (!f_isset(key->flags, DB_DBT_BULK)) {
            __db_errx(env,
                      DB_STR("0606", "struct db->put with DB_MULTIPLE(_KEY) requires a bulk key buffer"));
            return EINVAL;
        }
    }
    if (flags_isset(flags, DB_MULTIPLE)) {
        if (!f_isset(data->flags, DB_DBT_BULK)) {
            __db_errx(env, DB_STR("0607", "struct db->put with DB_MULTIPLE requires a bulk data buffer"));
            return EINVAL;
        }
    }

    /* Check for invalid function flags. */
    switch (flags_isset(flags, DB_OPFLAGS_MASK)) {
    case 0:
    case DB_NOOVERWRITE:
    case DB_OVERWRITE_DUP:
        break;
    case DB_APPEND:
        if (dbp->type != DB_RECNO && dbp->type != DB_QUEUE && dbp->type != DB_HEAP)
            goto err;
        returnkey = 1;
        break;
    case DB_NODUPDATA:
        if (f_isset(dbp->flags, DB_AM_DUPSORT))
            break;
        /* FALLTHROUGH */
    default:
err:
        return (__db_ferr(env, "struct db->put", 0));
    }

    /*
     * Check for invalid key/data flags.  The key may reasonably be NULL
     * if DB_APPEND is set and the application doesn't care about the
     * returned key.
     */
    if (((returnkey && key != NULL) || !returnkey) &&
        (ret = __dbt_ferr(dbp, "key", key, returnkey)) != 0)
        return ret;
    if (!flags_isset(flags, DB_MULTIPLE_KEY) && (ret = __dbt_ferr(dbp, "data", data, 0)) != 0)
        return ret;

    /*
     * The key parameter should not be NULL or have the "partial" flag set
     * in a put call unless the user doesn't care about a key value we'd
     * return.  The user tells us they don't care about the returned key by
     * setting the key parameter to NULL or configuring the key struct db_dbt to not
     * return any information.  (Returned keys from a put are always record
     * numbers, and returning part of a record number  doesn't make sense:
     * only accept a partial return if the length returned is 0.)
     */
    if ((returnkey && key != NULL && f_isset(key->flags, DB_DBT_PARTIAL) && key->dlen != 0) ||
        (!returnkey && f_isset(key->flags, DB_DBT_PARTIAL)))
        return (__db_ferr(env, "key struct db_dbt", 0));

    /* Check for partial puts in the presence of duplicates. */
    if (data != NULL && f_isset(data->flags, DB_DBT_PARTIAL) &&
        (f_isset(dbp->flags, DB_AM_DUP) || f_isset(key->flags, DB_DBT_DUPOK))) {
        __db_errx(
            env, DB_STR("0608",
                        "a partial put in the presence of duplicates requires a cursor operation"));
        return EINVAL;
    }

    if ((flags != DB_APPEND && (ret = __dbt_usercopy(env, key)) != 0) ||
        (!flags_isset(flags, DB_MULTIPLE_KEY) && (ret = __dbt_usercopy(env, data)) != 0))
        return ret;

    return 0;
}

/*
 *	Callback routine to report if the txn has open cursors.
 */
static int __db_compact_func(DBC *dbc, DBC *my_dbc __attribute__((unused)),
    uint32_t *countp __attribute__((unused)), db_pgno_t pgno __attribute__((unused)),
    uint32_t indx __attribute__((unused)), void *args)
{

    DB_TXN *txn = (DB_TXN *)args;

    if (txn == dbc->txn)
        return EEXIST;
    return 0;
}
/*
 *	struct db->compact pre/post processing.
 */
int __db_compact_pp(struct db *dbp, DB_TXN *txn, struct db_dbt *start, struct db_dbt *stop, struct db_compact *c_data, uint32_t flags,
    struct db_dbt *end)
{
    struct db_compact *dp, l_data;
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;
    uint32_t count;

    struct __env *env = dbp->env;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->compact");

    /*
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     */
    if ((ret = __db_fchk(env, "struct db->compact", flags, DB_FREELIST_ONLY | DB_FREE_SPACE)) != 0)
        return ret;

    /* Check for changes to a read-only database. */
    if (DB_IS_READONLY(dbp))
        return (__db_rdonly(env, "struct db->compact"));

    if (start != NULL && (ret = __dbt_usercopy(env, start)) != 0)
        return ret;
    if (stop != NULL && (ret = __dbt_usercopy(env, stop)) != 0) {
        __dbt_userfree(start, NULL, NULL);
        return ret;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    txn = xa_resolve_txn(env, ip, txn);

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    if (txn != NULL) {
        if ((ret = __db_walk_cursors(dbp, NULL, __db_compact_func, &count, 0, 0, txn)) != 0) {
            if (ret == EEXIST) {
                __db_errx(
                    env,
                    DB_STR(
                        "0609",
                        "struct db->compact may not be called with active cursors in the transaction."));
                ret = EINVAL;
            }
            goto err;
        }
    }

    if (c_data == NULL) {
        dp = &l_data;
        memset(dp, 0, sizeof(*dp));
    } else
        dp = c_data;
#ifdef HAVE_PARTITION
    if (DB_IS_PARTITIONED(dbp))
        ret = __part_compact(dbp, ip, txn, start, stop, dp, flags, end);
    else
#endif
        switch (dbp->type) {
        case DB_HASH:
        case DB_BTREE:
        case DB_RECNO:
            ret = __db_compact_int(dbp, ip, txn, start, stop, dp, flags, end);
            break;
        case DB_HEAP:
            break;
        default:
            ret = __dbh_am_chk(dbp, DB_OK_BTREE);
            break;
        }

    /* Release replication block. */
err:
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    __dbt_userfree(start, stop, NULL);
    return ret;
}

/*
 *	struct db->associate_foreign pre/post processing.
 */
int __db_associate_foreign_pp(struct db *fdbp, struct db *dbp,
    int (*callback)(struct db *, const struct db_dbt *, struct db_dbt *, const struct db_dbt *, int *), uint32_t flags)
{
    /* Most of this is based on the implementation of associate */
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct __env *env = dbp->env;

    PANIC_CHECK(env);
    STRIP_AUTO_COMMIT(flags);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, 0)) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __db_associate_foreign_arg(fdbp, dbp, callback, flags);
    if (ret != 0)
        goto err;

    ret = __db_associate_foreign(fdbp, dbp, callback, flags);

err: /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;
    env_leave(env, ip);
    return ret;
}

/*
 *	struct db->associate_foreign argument checking.
 */
static int __db_associate_foreign_arg(struct db *fdbp, struct db *dbp,
    int (*callback)(struct db *, const struct db_dbt *, struct db_dbt *, const struct db_dbt *, int *), uint32_t flags)
{

    struct __env *env = fdbp->env;

    if (f_isset(fdbp->flags, DB_AM_SECONDARY)) {
        __db_errx(env, DB_STR("0610", "Secondary indices may not be used as foreign databases"));
        return EINVAL;
    }
    if (f_isset(fdbp->flags, DB_AM_DUP)) {
        __db_errx(env, DB_STR("0611", "Foreign databases may not be configured with duplicates"));
        return EINVAL;
    }
    if (f_isset(fdbp->flags, DB_AM_RENUMBER)) {
        __db_errx(env, DB_STR("0612",
                              "Renumbering recno databases may not be used as foreign databases"));
        return EINVAL;
    }
    if (!f_isset(dbp->flags, DB_AM_SECONDARY)) {
        __db_errx(env, DB_STR("0613", "The associating database must be a secondary index."));
        return EINVAL;
    }
    if (flags_isset(flags, DB_FOREIGN_NULLIFY) && callback == NULL) {
        __db_errx(env, DB_STR("0614", "When specifying a delete action of nullify, a callback "
                                      "function needs to be configured"));
        return EINVAL;
    } else if (!flags_isset(flags, DB_FOREIGN_NULLIFY) && callback != NULL) {
        __db_errx(env, DB_STR("0615", "When not specifying a delete action of nullify, a "
                                      "callback function cannot be configured"));
        return EINVAL;
    }

    return 0;
}

/*
 *	struct db->sync pre/post processing.
 */
int __db_sync_pp(struct db *dbp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct __env *env = dbp->env;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->sync");

    /*
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     */
    if (flags != 0)
        return (__db_ferr(env, "struct db->sync", 0));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, 0)) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __db_sync(dbp);

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

err:
    env_leave(env, ip);
    return ret;
}

/*
 *	DBC->close pre/post processing.
 */
int __dbc_close_pp(DBC *dbc)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;
    DB_TXN *txn = dbc->txn;

    /*
     * If the cursor is already closed we have a serious problem, and we
     * assume that the cursor isn't on the active queue.  Don't do any of
     * the remaining cursor close processing.
     */
    if (!f_isset(dbc->flags, DBC_ACTIVE)) {
        __db_errx(env, DB_STR("0616", "Closing already-closed cursor"));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = !txn_is_real(dbc->txn) && IS_ENV_REPLICATED(env);

    /* Unregister the cursor from its transaction, regardless of ret. */
    if (txn != NULL) {
        txn_cursors_remove(&(txn->my_cursors), dbc);
        dbc->txn_cursors.tqe_next = NULL;
        dbc->txn_cursors.tqe_prev = NULL;
    } else {
        DB_ASSERT(env, dbc->txn_cursors.tqe_next == NULL && dbc->txn_cursors.tqe_prev == NULL);
    }

    ret = __dbc_close(dbc);

    /* Release replication block. */
    if (handle_check && (t_ret = __op_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    return ret;
}

/*
 *	DBC->cmp pre/post processing.
 */
int __dbc_cmp_pp(DBC *dbc, DBC *other_cursor, int *result, uint32_t flags)
{
    DB_THREAD_INFO *ip;

    struct db *dbp = dbc->dbp;
    struct db *odbp = other_cursor->dbp;
    struct __env *env = dbp->env;

    if (flags != 0)
        return (__db_ferr(env, "DBcursor->cmp", 0));

    if (other_cursor == NULL) {
        __db_errx(env, DB_STR("0617", "DBcursor->cmp dbc pointer must not be null"));
        return EINVAL;
    }

    if (dbp != odbp) {
        __db_errx(env,
                  DB_STR("0618", "DBcursor->cmp both cursors must refer to the same database."));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    int ret = __dbc_cmp(dbc, other_cursor, result);
    env_leave(env, ip);
    return ret;
}

/*
 *	DBC->count pre/post processing.
 */
int __dbc_count_pp(DBC *dbc, db_recno_t *recnop, uint32_t flags)
{
    DB_THREAD_INFO *ip;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    /*
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     *
     * The cursor must be initialized, return EINVAL for an invalid cursor.
     */
    if (flags != 0)
        return (__db_ferr(env, "DBcursor->count", 0));

    if (!IS_INITIALIZED(dbc))
        return (__db_curinval(env));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    int ret = __dbc_count(dbc, recnop);
    env_leave(env, ip);
    return ret;
}

/*
 *	DBC->del pre/post processing.
 */
int __dbc_del_pp(DBC *dbc, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    ret = __dbc_del_arg(dbc, flags);
    if (ret != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for consistent transaction usage. */
    ret = __db_check_txn(dbp, dbc->txn, dbc->locker, 0);
    if (ret != 0)
        goto err;

    DEBUG_LWRITE(dbc, dbc->txn, "DBcursor->del", NULL, NULL, flags);
    ret = __dbc_del(dbc, flags);

err:
    env_leave(env, ip);
    return ret;
}

/*
 *	Check DBC->del arguments.
 */
static int __dbc_del_arg(DBC *dbc, uint32_t flags)
{

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    /* Check for changes to a read-only tree. */
    if (DB_IS_READONLY(dbp))
        return (__db_rdonly(env, "DBcursor->del"));

    /* Check for invalid function flags. */
    switch (flags) {
    case 0:
        break;
    case DB_CONSUME:
        if (dbp->type != DB_QUEUE)
            return (__db_ferr(env, "DBC->del", 0));
        break;
    case DB_UPDATE_SECONDARY:
        DB_ASSERT(env, f_isset(dbp->flags, DB_AM_SECONDARY));
        break;
    default:
        return (__db_ferr(env, "DBcursor->del", 0));
    }

    /*
     * The cursor must be initialized, return EINVAL for an invalid cursor,
     * otherwise 0.
     */
    if (!IS_INITIALIZED(dbc))
        return (__db_curinval(env));

    return 0;
}

/*
 *	DBC->dup pre/post processing.
 */
int __dbc_dup_pp(DBC *dbc, DBC **dbcp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int rep_blocked, ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    /*
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     */
    if (flags != 0 && flags != DB_POSITION)
        return (__db_ferr(env, "DBcursor->dup", 0));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    rep_blocked = 0;
    if (dbc->txn == NULL && IS_ENV_REPLICATED(env)) {
        ret = __op_rep_enter(env, 1, 1);
        if (ret != 0)
            goto err;
        rep_blocked = 1;
    }
    ret = __dbc_dup(dbc, dbcp, flags);

    /* Register externally created cursors into the valid transaction. */
    DB_ASSERT(env, (*dbcp)->txn == dbc->txn);
    if ((*dbcp)->txn != NULL && ret == 0)
        txn_cursors_insert_head(&((*dbcp)->txn->my_cursors), *dbcp);
err:
    if (ret != 0 && rep_blocked)
        (void)__op_rep_exit(env);

    env_leave(env, ip);

    return ret;
}

/*
 *	DBC->get pre/post processing.
 */
int __dbc_get_pp(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ignore_lease, ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    ignore_lease = flags_isset(flags, DB_IGNORE_LEASE) ? 1 : 0;
    flags_clear(&flags, DB_IGNORE_LEASE);
    ret = __dbc_get_arg(dbc, key, data, flags);
    if (ret != 0) {
        __dbt_userfree(key, NULL, data);
        return ret;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    DEBUG_LREAD(dbc, dbc->txn, "DBcursor->get",
                flags == DB_SET || flags == DB_SET_RANGE ? key : NULL, NULL, flags);
    ret = __dbc_get(dbc, key, data, flags);

    /*
     * Check for master leases.
     */
    if (ret == 0 && IS_REP_MASTER(env) && IS_USING_LEASES(env) && !ignore_lease)
        ret = __rep_lease_check(env, 1);

    env_leave(env, ip);
    __dbt_userfree(key, NULL, data);
    return ret;
}

/*
 *	Common DBC->get argument checking, used by both DBC->get and DBC->pget.
 */
int __dbc_get_arg(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    int dirty, multi, ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    /*
     * Typically in checking routines that modify the flags, we have
     * to save them and restore them, because the checking routine
     * calls the work routine.  However, this is a pure-checking
     * routine which returns to a function that calls the work routine,
     * so it's OK that we do not save and restore the flags, even though
     * we modify them.
     *
     * Check for read-modify-write validity.  DB_RMW doesn't make sense
     * with CDB cursors since if you're going to write the cursor, you
     * had to create it with DB_WRITECURSOR.  Regardless, we check for
     * env_locking_on and not STD_LOCKING, as we don't want to disallow it.
     * If this changes, confirm that struct db does not itself set the DB_RMW
     * flag in a path where CDB may have been configured.
     */
    dirty = 0;
    if (flags_isset(flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW)) {
        if (!env_locking_on(env))
            return (__db_fnl(env, "DBcursor->get"));
        if (flags_isset(flags, DB_READ_UNCOMMITTED))
            dirty = 1;
        flags_clear(&flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_RMW);
    }

    multi = 0;
    if (flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY)) {
        multi = 1;
        if (flags_isset(flags, DB_MULTIPLE) && flags_isset(flags, DB_MULTIPLE_KEY))
            goto multi_err;
        flags_clear(&flags, DB_MULTIPLE | DB_MULTIPLE_KEY);
    }

    /* Check for invalid function flags. */
    switch (flags) {
    case DB_CONSUME:
    case DB_CONSUME_WAIT:
        if (dirty) {
            __db_errx(
                env,
                DB_STR("0619",
                       "DB_READ_UNCOMMITTED is not supported with DB_CONSUME or DB_CONSUME_WAIT"));
            return EINVAL;
        }
        if (dbp->type != DB_QUEUE)
            goto err;
        break;
    case DB_CURRENT:
    case DB_FIRST:
    case DB_NEXT:
    case DB_NEXT_DUP:
    case DB_NEXT_NODUP:
        break;
    case DB_LAST:
    case DB_PREV:
    case DB_PREV_DUP:
    case DB_PREV_NODUP:
        if (multi)
multi_err:
            return (__db_ferr(env, "DBcursor->get", 1));
        break;
    case DB_GET_BOTHC:
        if (dbp->type == DB_QUEUE)
            goto err;
        /* FALLTHROUGH */
    case DB_GET_BOTH:
    case DB_GET_BOTH_RANGE:
        if ((ret = __dbt_usercopy(env, data)) != 0)
            goto err;
        /* FALLTHROUGH */
    case DB_SET:
    case DB_SET_RANGE:
        if ((ret = __dbt_usercopy(env, key)) != 0)
            goto err;
        break;
    case DB_GET_RECNO:
        /*
         * The one situation in which this might be legal with a
         * non-RECNUM dbp is if dbp is a secondary and its primary is
         * DB_AM_RECNUM.
         */
        if (!f_isset(dbp->flags, DB_AM_RECNUM) &&
            (!f_isset(dbp->flags, DB_AM_SECONDARY) || !f_isset((dbp->s_primary)->flags, DB_AM_RECNUM)))
            goto err;
        break;
    case DB_SET_RECNO:
        if (!f_isset(dbp->flags, DB_AM_RECNUM))
            goto err;
        ret = __dbt_usercopy(env, key);
        if (ret != 0)
            goto err;
        break;
    default:
err:
        __dbt_userfree(key, NULL, data);
        return (__db_ferr(env, "DBcursor->get", 0));
    }

    /* Check for invalid key/data flags. */
    ret = __dbt_ferr(dbp, "key", key, 0);
    if (ret != 0)
        return ret;
    if (f_isset(data->flags, DB_DBT_READONLY)) {
        __db_errx(env, DB_STR("0620", "DB_DBT_READONLY should not be set on data struct db_dbt."));
        return EINVAL;
    }
    ret = __dbt_ferr(dbp, "data", data, 0);
    if (ret != 0)
        return ret;

    if (multi) {
        if (!f_isset(data->flags, DB_DBT_USERMEM)) {
            __db_errx(env,
                      DB_STR("0621", "DB_MULTIPLE/DB_MULTIPLE_KEY require DB_DBT_USERMEM be set"));
            return EINVAL;
        }
        if (f_isset(key->flags, DB_DBT_PARTIAL) || f_isset(data->flags, DB_DBT_PARTIAL)) {
            __db_errx(env,
                      DB_STR("0622", "DB_MULTIPLE/DB_MULTIPLE_KEY do not support DB_DBT_PARTIAL"));
            return EINVAL;
        }
        if (data->ulen < 1024 || data->ulen < dbp->pgsize || data->ulen % 1024 != 0) {
            __db_errx(env, DB_STR("0623", "DB_MULTIPLE/DB_MULTIPLE_KEY buffers must be "
                                          "aligned, at least page size and multiples of 1KB"));
            return EINVAL;
        }
    }

    /* Check compatible flags for partial key. */
    if (f_isset(key->flags, DB_DBT_PARTIAL) &&
        (flags == DB_GET_BOTH || flags == DB_GET_BOTH_RANGE || flags == DB_SET)) {
        __db_errx(env, DB_STR("0710", "Invalid positioning flag combined with DB_DBT_PARTIAL"));
        return EINVAL;
    }

    /*
     * The cursor must be initialized for DB_CURRENT, DB_GET_RECNO,
     * DB_PREV_DUP and DB_NEXT_DUP.  Return EINVAL for an invalid
     * cursor, otherwise 0.
     */
    if (!IS_INITIALIZED(dbc) && (flags == DB_CURRENT || flags == DB_GET_RECNO ||
                                 flags == DB_NEXT_DUP || flags == DB_PREV_DUP))
        return (__db_curinval(env));

    /* Check for consistent transaction usage. */
    if (flags_isset(flags, DB_RMW) && (ret = __db_check_txn(dbp, dbc->txn, dbc->locker, 0)) != 0)
        return ret;

    return 0;
}

/*
 *	struct db->close for secondaries
 */
int __db_secondary_close_pp(struct db *dbp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct __env *env = dbp->env;
    ret = 0;

    /*
     * As a struct db handle destructor, we can't fail.
     *
     * !!!
     * The actual argument checking is simple, do it inline, outside of
     * the replication block.
     */
    if (flags != 0 && flags != DB_NOSYNC)
        ret = __db_ferr(env, "struct db->close", 0);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (t_ret = __db_rep_enter(dbp, 0, 0, 0)) != 0) {
        handle_check = 0;
        if (ret == 0)
            ret = t_ret;
    }

    if ((t_ret = __db_secondary_close(dbp, flags)) != 0 && ret == 0)
        ret = t_ret;

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    return ret;
}

/*
 *	DBC->pget pre/post processing.
 */
int __dbc_pget_pp(DBC *dbc, struct db_dbt *skey, struct db_dbt *pkey, struct db_dbt *data, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ignore_lease, ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    ignore_lease = flags_isset(flags, DB_IGNORE_LEASE) ? 1 : 0;
    flags_clear(&flags, DB_IGNORE_LEASE);
    if ((ret = __dbc_pget_arg(dbc, pkey, flags)) != 0 ||
        (ret = __dbc_get_arg(dbc, skey, data, flags)) != 0) {
        __dbt_userfree(skey, pkey, data);
        return ret;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    DEBUG_LREAD(dbc, dbc->txn, "DBcursor->pget",
                flags == DB_SET || flags == DB_SET_RANGE ? skey : NULL, NULL, flags);
    ret = __dbc_pget(dbc, skey, pkey, data, flags);
    /*
     * Check for master leases.
     */
    if (ret == 0 && IS_REP_MASTER(env) && IS_USING_LEASES(env) && !ignore_lease)
        ret = __rep_lease_check(env, 1);

    env_leave(env, ip);

    __dbt_userfree(skey, pkey, data);
    return ret;
}

/*
 *	Check DBC->pget arguments.
 */
static int __dbc_pget_arg(DBC *dbc, struct db_dbt *pkey, uint32_t flags)
{
    int ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    if (!f_isset(dbp->flags, DB_AM_SECONDARY)) {
        __db_errx(env, DB_STR("0624", "DBcursor->pget may only be used on secondary indices"));
        return EINVAL;
    }

    if (flags_isset(flags, DB_MULTIPLE | DB_MULTIPLE_KEY)) {
        __db_errx(
            env,
            DB_STR("0625", "DB_MULTIPLE and DB_MULTIPLE_KEY may not be used on secondary indices"));
        return EINVAL;
    }

    switch (flags_isset(flags, DB_OPFLAGS_MASK)) {
    case DB_CONSUME:
    case DB_CONSUME_WAIT:
        /* These flags make no sense on a secondary index. */
        return (__db_ferr(env, "DBcursor->pget", 0));
    case DB_GET_BOTH:
    case DB_GET_BOTH_RANGE:
        /* BOTH is "get both the primary and the secondary". */
        if (pkey == NULL) {
            __db_errx(env, DB_STR_A("0626", "%s requires both a secondary and a primary key", "%s"),
                      flags_isset(flags, DB_GET_BOTH) ? "DB_GET_BOTH" : "DB_GET_BOTH_RANGE");
            return EINVAL;
        }
        ret = __dbt_usercopy(env, pkey);
        if (ret != 0)
            return ret;
        break;
    default:
        /* __dbc_get_arg will catch the rest. */
        break;
    }

    /*
     * We allow the pkey field to be NULL, so that we can make the
     * two-struct db_dbt get calls into wrappers for the three-struct db_dbt ones.
     */
    if (pkey != NULL && (ret = __dbt_ferr(dbp, "primary key", pkey, 0)) != 0)
        return ret;

    /* Check invalid partial pkey. */
    if (pkey != NULL && f_isset(pkey->flags, DB_DBT_PARTIAL)) {
        __db_errx(env, DB_STR("0711", "The primary key returned by pget can't be partial."));
        return EINVAL;
    }

    /* But the pkey field can't be NULL if we're doing a DB_GET_BOTH. */
    if (pkey == NULL && (flags & DB_OPFLAGS_MASK) == DB_GET_BOTH) {
        __db_errx(env, DB_STR("0627", "DB_GET_BOTH on a secondary index requires a primary key"));
        return EINVAL;
    }

    return 0;
}

/*
 *	DBC->put pre/post processing.
 */
int __dbc_put_pp(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    ret = __dbc_put_arg(dbc, key, data, flags);
    if (ret != 0) {
        __dbt_userfree(key, NULL, data);
        return ret;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for consistent transaction usage. */
    ret = __db_check_txn(dbp, dbc->txn, dbc->locker, 0);
    if (ret != 0)
        goto err;

    DEBUG_LWRITE(dbc, dbc->txn, "DBcursor->put",
                 flags == DB_KEYFIRST || flags == DB_KEYLAST || flags == DB_NODUPDATA ||
                         flags == DB_UPDATE_SECONDARY
                     ? key
                     : NULL,
                 data, flags);
    ret = __dbc_put(dbc, key, data, flags);

err:
    env_leave(env, ip);
    __dbt_userfree(key, NULL, data);
    return ret;
}

/*
 *	Check DBC->put arguments.
 */
static int __dbc_put_arg(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    int key_flags, ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;
    key_flags = 0;

    /* Check for changes to a read-only tree. */
    if (DB_IS_READONLY(dbp))
        return (__db_rdonly(env, "DBcursor->put"));

    /* Check for puts on a secondary. */
    if (f_isset(dbp->flags, DB_AM_SECONDARY)) {
        if (flags == DB_UPDATE_SECONDARY)
            flags = 0;
        else {
            __db_errx(env, DB_STR("0628", "DBcursor->put forbidden on secondary indices"));
            return EINVAL;
        }
    }

    ret = __dbt_usercopy(env, data);
    if (ret != 0)
        return ret;

    /* Check for invalid function flags. */
    switch (flags) {
    case DB_AFTER:
    case DB_BEFORE:
        switch (dbp->type) {
        case DB_BTREE:
        case DB_HASH: /* Only with unsorted duplicates. */
            if (!f_isset(dbp->flags, DB_AM_DUP))
                goto err;
            if (dbp->dup_compare != NULL)
                goto err;
            break;
        case DB_QUEUE: /* Not permitted. */
            goto err;
        case DB_RECNO: /* Only with mutable record numbers. */
            if (!f_isset(dbp->flags, DB_AM_RENUMBER))
                goto err;
            key_flags = key == NULL ? 0 : 1;
            break;
        case DB_UNKNOWN:
        default:
            goto err;
        }
        break;
    case DB_CURRENT:
        /*
         * If there is a comparison function, doing a DB_CURRENT
         * must not change the part of the data item that is used
         * for the comparison.
         */
        break;
    case DB_NODUPDATA:
        if (!f_isset(dbp->flags, DB_AM_DUPSORT))
            goto err;
        /* FALLTHROUGH */
    case DB_KEYFIRST:
    case DB_KEYLAST:
    case DB_OVERWRITE_DUP:
        key_flags = 1;
        ret = __dbt_usercopy(env, key);
        if (ret != 0)
            return ret;
        break;
    default:
err:
        return (__db_ferr(env, "DBcursor->put", 0));
    }

    /*
     * Check for invalid key/data flags.  The key may reasonably be NULL
     * if DB_AFTER or DB_BEFORE is set and the application doesn't care
     * about the returned key, or if the DB_CURRENT flag is set.
     */
    if (key_flags && (ret = __dbt_ferr(dbp, "key", key, 0)) != 0)
        return ret;
    ret = __dbt_ferr(dbp, "data", data, 0);
    if (ret != 0)
        return ret;

    /*
     * The key parameter should not be NULL or have the "partial" flag set
     * in a put call unless the user doesn't care about a key value we'd
     * return.  The user tells us they don't care about the returned key by
     * setting the key parameter to NULL or configuring the key struct db_dbt to not
     * return any information.  (Returned keys from a put are always record
     * numbers, and returning part of a record number  doesn't make sense:
     * only accept a partial return if the length returned is 0.)
     */
    if (key_flags && f_isset(key->flags, DB_DBT_PARTIAL) && key->dlen != 0)
        return (__db_ferr(env, "key struct db_dbt", 0));

    /*
     * The cursor must be initialized for anything other than DB_KEYFIRST,
     * DB_KEYLAST or zero: return EINVAL for an invalid cursor, otherwise 0.
     */
    if (!IS_INITIALIZED(dbc) && flags != 0 && flags != DB_KEYFIRST && flags != DB_KEYLAST &&
        flags != DB_NODUPDATA && flags != DB_OVERWRITE_DUP)
        return (__db_curinval(env));

    return 0;
}

/*
 *	Check a struct db_dbt for flag errors.
 */
static int __dbt_ferr(const struct db *dbp, const char *name, const struct db_dbt *dbt, int check_thread)
{
    int ret;

    struct __env *env = dbp->env;

    /*
     * Check for invalid struct db_dbt flags.  We allow any of the flags to be
     * specified to any struct db or DBcursor call so that applications can
     * set DB_DBT_MALLOC when retrieving a data item from a secondary
     * database and then specify that same struct db_dbt as a key to a primary
     * database, without having to clear flags.
     */
    if ((ret = __db_fchk(env, name, dbt->flags,
                         DB_DBT_APPMALLOC | DB_DBT_BULK | DB_DBT_DUPOK | DB_DBT_MALLOC |
                             DB_DBT_REALLOC | DB_DBT_USERCOPY | DB_DBT_USERMEM | DB_DBT_PARTIAL |
                             DB_DBT_READONLY)) != 0)
        return ret;
    switch (f_isset(dbt->flags, DB_DBT_MALLOC | DB_DBT_REALLOC | DB_DBT_USERCOPY | DB_DBT_USERMEM)) {
    case 0:
    case DB_DBT_MALLOC:
    case DB_DBT_REALLOC:
    case DB_DBT_USERCOPY:
    case DB_DBT_USERMEM:
        break;
    default:
        return (__db_ferr(env, name, 1));
    }

    if (f_isset(dbt->flags, DB_DBT_BULK) && f_isset(dbt->flags, DB_DBT_PARTIAL)) {
        __db_errx(
            env, DB_STR_A("0629", "Bulk and partial operations cannot be combined on %s struct db_dbt", "%s"),
            name);
        return EINVAL;
    }

    if (check_thread && DB_IS_THREADED(dbp) &&
        !f_isset(dbt->flags, DB_DBT_MALLOC | DB_DBT_REALLOC | DB_DBT_USERCOPY | DB_DBT_USERMEM |
                          DB_DBT_READONLY)) {
        __db_errx(env,
                  DB_STR_A("0630", "DB_THREAD mandates memory allocation flag on %s struct db_dbt", "%s"),
                  name);
        return EINVAL;
    }
    return 0;
}

/*
 *	Report that a cursor is in an invalid state.
 */
static int __db_curinval(const struct __env *env)
{
    __db_errx(env, DB_STR("0631", "Cursor position must be set before performing this operation"));
    return EINVAL;
}

/*
 *	Handle DB_AUTO_COMMIT initialization.
 */
int __db_txn_auto_init(struct __env *env, DB_THREAD_INFO *ip, DB_TXN **txnidp)
{
    /*
     * Method calls where applications explicitly specify DB_AUTO_COMMIT
     * require additional validation: the DB_AUTO_COMMIT flag cannot be
     * specified if a transaction cookie is also specified, nor can the
     * flag be specified in a non-transactional environment.
     */
    if (*txnidp != NULL && !f_isset((*txnidp)->flags, TXN_FAMILY)) {
        __db_errx(
            env,
            DB_STR("0632", "DB_AUTO_COMMIT may not be specified along with a transaction handle"));
        return EINVAL;
    }

    if (!env_txn_on(env)) {
        __db_errx(
            env,
            DB_STR("0633", "DB_AUTO_COMMIT may not be specified in non-transactional environment"));
        return EINVAL;
    }

    /*
     * Our caller checked to see if replication is making a state change.
     * Don't call the user-level API (which would repeat that check).
     */
    return (__txn_begin(env, ip, *txnidp, txnidp, 0));
}

/*
 *	Resolve local transactions.
 */
int __db_txn_auto_resolve(struct __env *env, DB_TXN *txn, int nosync, int ret)
{
    int t_ret;

    if (ret == 0)
        return (__txn_commit(txn, nosync ? DB_TXN_NOSYNC : 0));

    t_ret = __txn_abort(txn);
    if (t_ret != 0)
        return (__env_panic(env, t_ret));

    return ret;
}
