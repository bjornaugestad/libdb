#include <stddef.h>
#include <stdint.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_stat_print.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/hash.h"
#include "dbinc/heap.h"
#include "dbinc/qam.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/db_am.h"

#ifdef HAVE_STATISTICS

/*
 *	Check struct db->stat arguments.
 */
static int __db_stat_arg(struct db *dbp, uint32_t flags)
{

    ENV *env = dbp->env;

    /* Check for invalid function flags. */
    flags_clear(&flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED);
    switch (flags) {
    case 0:
    case DB_FAST_STAT:
        break;
    default:
        return (__db_ferr(env, "struct db->stat", 0));
    }

    return 0;
}

/*
 *	struct db->stat.
 */
static int __db_stat(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, void *spp, uint32_t flags)
{
    DBC *dbc;
    int ret, t_ret;

    ENV *env = dbp->env;

    /* Acquire a cursor. */
    if ((ret = __db_cursor(dbp, ip, txn, &dbc,
                           flags_isset(flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED))) != 0)
        return ret;

    DEBUG_LWRITE(dbc, NULL, "struct db->stat", NULL, NULL, flags);
    flags_clear(&flags, DB_READ_COMMITTED | DB_READ_UNCOMMITTED);
#ifdef HAVE_PARTITION
    if (DB_IS_PARTITIONED(dbp))
        ret = __partition_stat(dbc, spp, flags);
    else
#endif
        switch (dbp->type) {
        case DB_BTREE:
        case DB_RECNO:
            ret = __bam_stat(dbc, spp, flags);
            break;
        case DB_HASH:
            ret = __ham_stat(dbc, spp, flags);
            break;
        case DB_HEAP:
            ret = __heap_stat(dbc, spp, flags);
            break;
        case DB_QUEUE:
            ret = __qam_stat(dbc, spp, flags);
            break;
        case DB_UNKNOWN:
        default:
            ret = (__db_unknown_type(env, "struct db->stat", dbp->type));
            break;
        }

    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	struct db->stat pre/post processing.
 */
int __db_stat_pp(struct db *dbp, DB_TXN *txn, void *spp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    ENV *env = dbp->env;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->stat");

    ret = __db_stat_arg(dbp, flags);
    if (ret != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, txn_is_real(txn))) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __db_stat(dbp, ip, txn, spp, flags);

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

err:
    env_leave(env, ip);
    return ret;
}



/*
 *	struct db->stat_print pre/post processing.
 */
int __db_stat_print_pp(struct db *dbp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    ENV *env = dbp->env;

    DB_ILLEGAL_BEFORE_OPEN(dbp, "struct db->stat_print");

    /*
     * !!!
     * The actual argument checking is simple, do it inline.
     */
    if ((ret = __db_fchk(env, "struct db->stat_print", flags, DB_FAST_STAT | DB_STAT_ALL)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, 0)) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __db_stat_print(dbp, ip, flags);

    /* Release replication block. */
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

err:
    env_leave(env, ip);
    return ret;
}

static int __db_print_citem(DBC *dbc)
{
    static const FN fn[] = {{DBC_ACTIVE, "DBC_ACTIVE"},
                            {DBC_DONTLOCK, "DBC_DONTLOCK"},
                            {DBC_MULTIPLE, "DBC_MULTIPLE"},
                            {DBC_MULTIPLE_KEY, "DBC_MULTIPLE_KEY"},
                            {DBC_OPD, "DBC_OPD"},
                            {DBC_OWN_LID, "DBC_OWN_LID"},
                            {DBC_READ_COMMITTED, "DBC_READ_COMMITTED"},
                            {DBC_READ_UNCOMMITTED, "DBC_READ_UNCOMMITTED"},
                            {DBC_RECOVER, "DBC_RECOVER"},
                            {DBC_RMW, "DBC_RMW"},
                            {DBC_TRANSIENT, "DBC_TRANSIENT"},
                            {DBC_WAS_READ_COMMITTED, "DBC_WAS_READ_COMMITTED"},
                            {DBC_WRITECURSOR, "DBC_WRITECURSOR"},
                            {DBC_WRITER, "DBC_WRITER"},
                            {0, NULL}};

    struct db *dbp = dbc->dbp;
    ENV *env = dbp->env;
    DBC_INTERNAL *cp = dbc->internal;

    stat_print_pointer(env, "DBC", dbc);
    stat_print_pointer(env, "Associated dbp", dbc->dbp);
    stat_print_pointer(env, "Associated txn", dbc->txn);
    stat_print_pointer(env, "Internal", cp);
    stat_print_hex(env, "Default locker ID", (unsigned long)(dbc->lref == NULL ? 0 : dbc->lref->id));
    stat_print_hex(env, "Locker", (unsigned long)(dbc->locker == NULL ? 0 : dbc->locker->id));
    stat_print_string(env, "Type", __db_dbtype_to_string(dbc->dbtype));

    stat_print_pointer(env, "Off-page duplicate cursor", cp->opd);
    stat_print_pointer(env, "Referenced page", cp->page);
    stat_print_ulong(env, "Root", (unsigned long)cp->root);
    stat_print_ulong(env, "Page number", (unsigned long)cp->pgno);
    stat_print_ulong(env, "Page index", (unsigned long)cp->indx);
    stat_print_string(env, "Lock mode", __db_lockmode_to_string(cp->lock_mode));
    __db_prflags(env, NULL, dbc->flags, fn, NULL, "\tFlags");

    switch (dbc->dbtype) {
    case DB_BTREE:
    case DB_RECNO:
        __bam_print_cursor(dbc);
        break;
    case DB_HASH:
        __ham_print_cursor(dbc);
        break;
    case DB_HEAP:
        __heap_print_cursor(dbc);
        break;
    case DB_UNKNOWN:
        DB_ASSERT(env, dbp->type != DB_UNKNOWN);
        /* FALLTHROUGH */
    case DB_QUEUE:
    default:
        break;
    }
    return 0;
}


/*
 *	Display the cursor active and free queues.
 */
static int __db_print_cursor(struct db *dbp)
{
    DBC *dbc;
    uint32_t cq_i;
    int ret, t_ret;

    ENV *env = dbp->env;

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "struct db handle cursors:");

    ret = 0;
    __db_msg(env, "Active queue:");
    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++) {
        struct __cq_part *cqp = &dbp->cq_parts[cq_i];

        CQ_LOCK(dbp->env, cqp);
        for (dbc = cq_active_first(&cqp->active_queue); dbc != NULL;
             dbc = cursorq_next(dbc)) {
            if ((t_ret = __db_print_citem(dbc)) != 0 && ret == 0)
                ret = t_ret;
        }
        CQ_UNLOCK(dbp->env, cqp);
    }
    if ((dbp->mutex) != MUTEX_INVALID && mutex_lock(dbp->env, dbp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    __db_msg(env, "Join queue:");
    for (dbc = cq_join_first(&dbp->join_queue); dbc != NULL;
         dbc = cursorq_next(dbc)) {
        if ((t_ret = __db_print_citem(dbc)) != 0 && ret == 0)
            ret = t_ret;
    }
    if ((dbp->mutex) != MUTEX_INVALID && mutex_unlock(dbp->env, dbp->mutex) != 0)
        return DB_RUNRECOVERY;
    __db_msg(env, "Free queue:");
    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++) {
        struct __cq_part *cqp = &dbp->cq_parts[cq_i];

        CQ_LOCK(dbp->env, cqp);
        for (dbc = cq_free_first(&cqp->free_queue); dbc != NULL;
             dbc = cursorq_next(dbc)) {
            if ((t_ret = __db_print_citem(dbc)) != 0 && ret == 0)
                ret = t_ret;
        }
        CQ_UNLOCK(dbp->env, cqp);
    }

    return ret;
}


/*
 *	Display debugging struct db handle statistics.
 */
static int __db_print_all(struct db *dbp, uint32_t flags)
{
    static const FN fn[] = {{DB_AM_CHKSUM, "DB_AM_CHKSUM"},
                            {DB_AM_COMPENSATE, "DB_AM_COMPENSATE"},
                            {DB_AM_CREATED, "DB_AM_CREATED"},
                            {DB_AM_CREATED_MSTR, "DB_AM_CREATED_MSTR"},
                            {DB_AM_DBM_ERROR, "DB_AM_DBM_ERROR"},
                            {DB_AM_DELIMITER, "DB_AM_DELIMITER"},
                            {DB_AM_DISCARD, "DB_AM_DISCARD"},
                            {DB_AM_DUP, "DB_AM_DUP"},
                            {DB_AM_DUPSORT, "DB_AM_DUPSORT"},
                            {DB_AM_ENCRYPT, "DB_AM_ENCRYPT"},
                            {DB_AM_FIXEDLEN, "DB_AM_FIXEDLEN"},
                            {DB_AM_INMEM, "DB_AM_INMEM"},
                            {DB_AM_IN_RENAME, "DB_AM_IN_RENAME"},
                            {DB_AM_NOT_DURABLE, "DB_AM_NOT_DURABLE"},
                            {DB_AM_OPEN_CALLED, "DB_AM_OPEN_CALLED"},
                            {DB_AM_PAD, "DB_AM_PAD"},
                            {DB_AM_PGDEF, "DB_AM_PGDEF"},
                            {DB_AM_RDONLY, "DB_AM_RDONLY"},
                            {DB_AM_READ_UNCOMMITTED, "DB_AM_READ_UNCOMMITTED"},
                            {DB_AM_RECNUM, "DB_AM_RECNUM"},
                            {DB_AM_RECOVER, "DB_AM_RECOVER"},
                            {DB_AM_RENUMBER, "DB_AM_RENUMBER"},
                            {DB_AM_REVSPLITOFF, "DB_AM_REVSPLITOFF"},
                            {DB_AM_SECONDARY, "DB_AM_SECONDARY"},
                            {DB_AM_SNAPSHOT, "DB_AM_SNAPSHOT"},
                            {DB_AM_SUBDB, "DB_AM_SUBDB"},
                            {DB_AM_SWAP, "DB_AM_SWAP"},
                            {DB_AM_TXN, "DB_AM_TXN"},
                            {DB_AM_VERIFYING, "DB_AM_VERIFYING"},
                            {0, NULL}};
    ENV *env;
    char time_buf[CTIME_BUFLEN];

    env = dbp->env;

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "struct db handle information:");
    stat_print_ulong(env, "Page size", (unsigned long)dbp->pgsize);
    stat_print_isset(env, "Append recno", dbp->db_append_recno != NULL);
    stat_print_isset(env, "Feedback", dbp->db_feedback != NULL);
    stat_print_isset(env, "Dup compare", dbp->dup_compare != NULL);
    stat_print_isset(env, "App private", dbp->app_private != NULL);
    stat_print_isset(env, "DbEnv", dbp->env != NULL);
    stat_print_string(env, "Type", __db_dbtype_to_string(dbp->type));

    __mutex_print_debug_single(env, "Thread mutex", dbp->mutex, flags);

    stat_print_string(env, "File", dbp->fname);
    stat_print_string(env, "Database", dbp->dname);
    stat_print_hex(env, "Open flags", (unsigned long)dbp->open_flags);

    __db_print_fileid(env, dbp->fileid, "\tFile ID");

    stat_print_ulong(env, "Cursor adjust ID", (unsigned long)dbp->adj_fileid);
    stat_print_ulong(env, "Meta pgno", (unsigned long)dbp->meta_pgno);
    if (dbp->locker != NULL)
        stat_print_ulong(env, "Locker ID", (unsigned long)dbp->locker->id);
    if (dbp->cur_locker != NULL)
        stat_print_ulong(env, "Handle lock", (unsigned long)dbp->cur_locker->id);
    if (dbp->associate_locker != NULL)
        stat_print_ulong(env, "Associate lock", (unsigned long)dbp->associate_locker->id);

    __db_msg(env, "%.24s\tReplication handle timestamp",
             dbp->timestamp == 0 ? "0" : __os_ctime(&dbp->timestamp, time_buf));

    stat_print_isset(env, "Secondary callback", dbp->s_callback != NULL);
    stat_print_isset(env, "Primary handle", dbp->s_primary != NULL);

    stat_print_isset(env, "api internal", dbp->api_internal != NULL);
    stat_print_isset(env, "Btree/Recno internal", dbp->bt_internal != NULL);
    stat_print_isset(env, "Hash internal", dbp->h_internal != NULL);
    stat_print_isset(env, "Queue internal", dbp->q_internal != NULL);

    __db_prflags(env, NULL, dbp->flags, fn, NULL, "\tFlags");

    if (dbp->log_filename == NULL)
        stat_print_isset(env, "File naming information", dbp->log_filename != NULL);
    else
        __dbreg_print_fname(env, dbp->log_filename);

    (void)__db_print_cursor(dbp);

    return 0;
}


/*
 *	Display default struct db handle statistics.
 */
static int __db_print_stats(struct db *dbp, DB_THREAD_INFO *ip, uint32_t flags)
{
    DBC *dbc;
    int ret, t_ret;

    ENV *env = dbp->env;

    /* Acquire a cursor. */
    if ((ret = __db_cursor(dbp, ip, NULL, &dbc, 0)) != 0)
        return ret;

    DEBUG_LWRITE(dbc, NULL, "struct db->stat_print", NULL, NULL, 0);

    switch (dbp->type) {
    case DB_BTREE:
    case DB_RECNO:
        ret = __bam_stat_print(dbc, flags);
        break;
    case DB_HASH:
        ret = __ham_stat_print(dbc, flags);
        break;
    case DB_HEAP:
        ret = __heap_stat_print(dbc, flags);
        break;
    case DB_QUEUE:
        ret = __qam_stat_print(dbc, flags);
        break;
    case DB_UNKNOWN:
    default:
        ret = (__db_unknown_type(env, "struct db->stat_print", dbp->type));
        break;
    }

    if ((t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}


/*
 *	struct db->stat_print.
 */
int __db_stat_print(struct db *dbp, DB_THREAD_INFO *ip, uint32_t flags)
{
    time_t now;
    int ret;
    char time_buf[CTIME_BUFLEN];

    (void)time(&now);
    __db_msg(dbp->env, "%.24s\tLocal time", __os_ctime(&now, time_buf));

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __db_print_all(dbp, flags)) != 0)
        return ret;

    ret = __db_print_stats(dbp, ip, flags);
    if (ret != 0)
        return ret;

    return 0;
}





#else /* !HAVE_STATISTICS */

int __db_stat_pp( struct db *dbp, DB_TXN *txn __attribute__((unused)), void *spp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbp->env));
}

int __db_stat_print_pp( struct db *dbp, uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbp->env));
}
#endif
