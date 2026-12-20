#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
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
#include "dbinc/db_txn_active.h"
#include "dbinc/db_txn_stat.h"
#include "dbinc/db_stat_print.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/txn.h"

#ifdef HAVE_STATISTICS
static int __txn_compare(const void *, const void *);
static int __txn_print_all(ENV *, uint32_t);
static int __txn_print_stats(ENV *, uint32_t);
static int __txn_stat(ENV *, struct db_txn_stat **, uint32_t);
static char *__txn_status(struct db_txn_active *);
static char *__txn_xa_status(struct db_txn_active *);
static void __txn_gid(ENV *, struct db_msgbuf *, struct db_txn_active *);

/*
 *	DB_ENV->txn_stat pre/post processing.
 */
int __txn_stat_pp(DB_ENV *dbenv, struct db_txn_stat **statp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_txn_on(env))
        return __env_not_config(env, "DB_ENV->txn_stat", DB_INIT_TXN);

    if ((ret = __db_fchk(env, "DB_ENV->txn_stat", flags, DB_STAT_CLEAR)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__txn_stat(env, statp, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	ENV->txn_stat.
 */
static int __txn_stat(ENV *env, struct db_txn_stat **statp, uint32_t flags)
{
    struct db_txn_stat *stats;
    TXN_DETAIL *td;
    uint32_t maxtxn, ndx;
    int ret;

    *statp = NULL;
    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_TXNREGION *region = mgr->reginfo.primary;

    TXN_SYSTEM_LOCK(env);
    maxtxn = region->curtxns;
    size_t nbytes = sizeof(struct db_txn_stat) + sizeof(struct db_txn_active) * maxtxn;
    ret = __os_umalloc(env, nbytes, &stats);
    if (ret != 0) {
        TXN_SYSTEM_UNLOCK(env);
        return ret;
    }

    memcpy(stats, &region->stat, sizeof(region->stat));
    stats->st_last_txnid = region->last_txnid;
    stats->st_last_ckp = region->last_ckp;
    stats->st_time_ckp = region->time_ckp;
    stats->st_txnarray = (struct db_txn_active *)&stats[1];

    for (ndx = 0, td = SH_TAILQ_FIRST(&region->active_txn, __txn_detail);
         td != NULL && ndx < maxtxn; td = SH_TAILQ_NEXT(td, links, __txn_detail), ++ndx) {
        stats->st_txnarray[ndx].txnid = td->txnid;
        if (td->parent == INVALID_ROFF)
            stats->st_txnarray[ndx].parentid = TXN_INVALID;
        else
            stats->st_txnarray[ndx].parentid =
                ((TXN_DETAIL *)R_ADDR(&mgr->reginfo, td->parent))->txnid;
        stats->st_txnarray[ndx].pid = td->pid;
        stats->st_txnarray[ndx].tid = td->tid;
        stats->st_txnarray[ndx].lsn = td->begin_lsn;
        stats->st_txnarray[ndx].read_lsn = td->read_lsn;
        stats->st_txnarray[ndx].mvcc_ref = td->mvcc_ref;
        stats->st_txnarray[ndx].status = td->status;
        stats->st_txnarray[ndx].xa_status = td->xa_br_status;
        stats->st_txnarray[ndx].priority = td->priority;

        if (td->status == TXN_PREPARED)
            memcpy(stats->st_txnarray[ndx].gid, td->gid, sizeof(td->gid));
        if (td->name != INVALID_ROFF) {
            (void)strncpy(stats->st_txnarray[ndx].name, R_ADDR(&mgr->reginfo, td->name),
                          sizeof(stats->st_txnarray[ndx].name) - 1);
            stats->st_txnarray[ndx].name[sizeof(stats->st_txnarray[ndx].name) - 1] = '\0';
        } else
            stats->st_txnarray[ndx].name[0] = '\0';
    }

    __mutex_set_wait_info(env, region->mtx_region, &stats->st_region_wait,
                          &stats->st_region_nowait);
    stats->st_regsize = (roff_t)mgr->reginfo.rp->size;
    if (flags_isset(flags, DB_STAT_CLEAR)) {
        if (!flags_isset(flags, DB_STAT_SUBSYSTEM))
            __mutex_clear(env, region->mtx_region);
        memset(&region->stat, 0, sizeof(region->stat));
        region->stat.st_maxtxns = region->maxtxns;
        region->stat.st_inittxns = region->inittxns;
        region->stat.st_maxnactive = region->stat.st_nactive = stats->st_nactive;
        region->stat.st_maxnsnapshot = region->stat.st_nsnapshot = stats->st_nsnapshot;
    }

    TXN_SYSTEM_UNLOCK(env);

    *statp = stats;
    return 0;
}

/*
 *	DB_ENV->txn_stat_print pre/post processing.
 */
int __txn_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_txn_on(env))
        return __env_not_config(env, "DB_ENV->txn_stat_print", DB_INIT_TXN);

    if ((ret = __db_fchk(env, "DB_ENV->txn_stat_print", flags,
                         DB_STAT_ALL | DB_STAT_ALLOC | DB_STAT_CLEAR)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__txn_stat_print(env, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	ENV->txn_stat_print method.
 */
int __txn_stat_print(ENV *env, uint32_t flags)
{
    int ret;

    uint32_t orig_flags = flags;
    flags_clear(&flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM);
    if (flags == 0 || flags_isset(flags, DB_STAT_ALL)) {
        ret = __txn_print_stats(env, orig_flags);
        if (flags == 0 || ret != 0)
            return ret;
    }

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __txn_print_all(env, orig_flags)) != 0)
        return ret;

    return 0;
}

/*
 *	Display default transaction region statistics.
 */
static int __txn_print_stats(ENV *env, uint32_t flags)
{
    DB_ENV *dbenv;
    struct db_msgbuf mb;
    struct db_txn_active *txn;
    struct db_txn_stat *sp;
    uint32_t i;
    int ret;
    char buf[DB_THREADID_STRLEN], tagbuf[80], time_buf[CTIME_BUFLEN];

    dbenv = env->env_dbenv;

    ret = __txn_stat(env, &sp, flags);
    if (ret != 0)
        return ret;

    if (flags_isset(flags, DB_STAT_ALL))
        __db_msg(env, "Default transaction region information:");
    __db_msg(env, "%lu/%lu\t%s", (unsigned long)sp->st_last_ckp.file, (unsigned long)sp->st_last_ckp.offset,
             sp->st_last_ckp.file == 0 ? "No checkpoint LSN"
                                       : "File/offset for last checkpoint LSN");
    if (sp->st_time_ckp == 0)
        __db_msg(env, "0\tNo checkpoint timestamp");
    else
        __db_msg(env, "%.24s\tCheckpoint timestamp", __os_ctime(&sp->st_time_ckp, time_buf));
    __db_msg(env, "%#lx\tLast transaction ID allocated", (unsigned long)sp->st_last_txnid);
    __db_dl(env, "Maximum number of active transactions configured", (unsigned long)sp->st_maxtxns);
    __db_dl(env, "Initial number of transactions configured", (unsigned long)sp->st_inittxns);
    __db_dl(env, "Active transactions", (unsigned long)sp->st_nactive);
    __db_dl(env, "Maximum active transactions", (unsigned long)sp->st_maxnactive);
    __db_dl(env, "Number of transactions begun", (unsigned long)sp->st_nbegins);
    __db_dl(env, "Number of transactions aborted", (unsigned long)sp->st_naborts);
    __db_dl(env, "Number of transactions committed", (unsigned long)sp->st_ncommits);
    __db_dl(env, "Snapshot transactions", (unsigned long)sp->st_nsnapshot);
    __db_dl(env, "Maximum snapshot transactions", (unsigned long)sp->st_maxnsnapshot);
    __db_dl(env, "Number of transactions restored", (unsigned long)sp->st_nrestores);

    __db_dlbytes(env, "Region size", (unsigned long)0, (unsigned long)0, (unsigned long)sp->st_regsize);
    __db_dl_pct(env, "The number of region locks that required waiting", (unsigned long)sp->st_region_wait,
                DB_PCT(sp->st_region_wait, sp->st_region_wait + sp->st_region_nowait),
                __env_regenv_tag(env, ((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->mtx_region,
                                 tagbuf, sizeof(tagbuf)));

    /*
     * Deployment health: utilization of the statically-sized transaction
     * region resources, and the MVCC/SSI retention counter behind issue
     * #138.  Alarm on these; see the "Deployment health" section of the
     * Programmer's Reference for thresholds and remedies.
     */
    __db_msg(env, "%s", "Deployment health (alarm on these):");
    __db_util_pct(env, "Active transaction slots in use", (unsigned long)sp->st_nactive,
                  (unsigned long)sp->st_maxtxns);
    /*
     * Committed snapshot transactions whose TXN_DETAIL (and its mvcc_mtx
     * slot) is still parked on region->mvcc_txn -- retained either by MVCC
     * versions still in cache (#138) or by SIREAD markers of a committed SSI
     * reader (#137).  This is the direct retention signal: it is what grows
     * if reclamation stops, and it consumes the very same txn-region and
     * mutex-region slots st_nactive competes for, which is why it is
     * reported against st_maxtxns as well.  Bounded, not zero, in steady
     * state: reclamation is driven by checkpoint (__memp_purge_obsolete) and
     * by the SIREAD sweep, so the healthy shape is a sawtooth.
     */
    __db_util_pct(env, "Snapshot txn details retained (MVCC/SSI)", (unsigned long)sp->st_nsnapshot,
                  (unsigned long)sp->st_maxtxns);

    qsort(sp->st_txnarray, sp->st_nactive, sizeof(sp->st_txnarray[0]), __txn_compare);
    __db_msg(env, "Active transactions:");
    db_msgbuf_init(&mb);
    for (i = 0; i < sp->st_nactive; ++i) {
        txn = &sp->st_txnarray[i];
        __db_msgadd(env, &mb,
                    "\t%lx: %s; xa_status %s;"
                    " pid/thread %s; begin LSN: file/offset %lu/%lu",
                    (unsigned long)txn->txnid, __txn_status(txn), __txn_xa_status(txn),
                    dbenv->thread_id_string(dbenv, txn->pid, txn->tid, buf), (unsigned long)txn->lsn.file,
                    (unsigned long)txn->lsn.offset);
        if (txn->parentid != 0)
            __db_msgadd(env, &mb, "; parent: %lx", (unsigned long)txn->parentid);
        if (!lsn_is_max(txn->read_lsn))
            __db_msgadd(env, &mb, "; read LSN: %lu/%lu", (unsigned long)txn->read_lsn.file,
                        (unsigned long)txn->read_lsn.offset);
        if (txn->mvcc_ref != 0)
            __db_msgadd(env, &mb, "; mvcc refcount: %lu", (unsigned long)txn->mvcc_ref);
        if (env_locking_on(env))
            __db_msgadd(env, &mb, "; priority: %lu", (unsigned long)txn->priority);
        if (txn->name[0] != '\0')
            __db_msgadd(env, &mb, "; \"%s\"", txn->name);
        if (txn->status == TXN_PREPARE)
            __txn_gid(env, &mb, txn);
        db_msgbuf_flush(env, &mb);
    }

    free(sp);

    return 0;
}

/*
 *	Display debugging transaction region statistics.
 */
static int __txn_print_all(ENV *env, uint32_t flags)
{
    static const FN fn[] = {{TXN_IN_RECOVERY, "TXN_IN_RECOVERY"}, {0, NULL}};
    DB_TXNMGR *mgr;
    DB_TXNREGION *region;
    char time_buf[CTIME_BUFLEN];

    mgr = env->env_tx_handle;
    region = mgr->reginfo.primary;

    TXN_SYSTEM_LOCK(env);

    __db_print_reginfo(env, &mgr->reginfo, "Transaction", flags);

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "DB_TXNMGR handle information:");
    __mutex_print_debug_single(env, "DB_TXNMGR mutex", mgr->mutex, flags);
    __db_dl(env, "Number of transactions discarded", (unsigned long)mgr->n_discards);

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "DB_TXNREGION handle information:");
    __mutex_print_debug_single(env, "DB_TXNREGION region mutex", region->mtx_region, flags);
    stat_print_ulong(env, "Maximum number of active txns", (unsigned long)region->maxtxns);
    stat_print_hex(env, "Last transaction ID allocated", (unsigned long)region->last_txnid);
    stat_print_hex(env, "Current maximum unused ID", (unsigned long)region->cur_maxid);

    __mutex_print_debug_single(env, "checkpoint mutex", region->mtx_ckp, flags);
    stat_print_lsn(env, "Last checkpoint LSN", &region->last_ckp);
    __db_msg(env, "%.24s\tLast checkpoint timestamp",
             region->time_ckp == 0 ? "0" : __os_ctime(&region->time_ckp, time_buf));

    __db_prflags(env, NULL, region->flags, fn, NULL, "\tFlags");

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    TXN_SYSTEM_UNLOCK(env);

    return 0;
}

static char *__txn_status(struct db_txn_active *txn)
{
    switch (txn->status) {
    case TXN_ABORTED:
        return "aborted";
    case TXN_COMMITTED:
        return "committed";
    case TXN_NEED_ABORT:
        return "need abort";
    case TXN_PREPARED:
        return "prepared";
    case TXN_RUNNING:
        return "running";
    default:
        break;
    }
    return "unknown state";
}

static char *__txn_xa_status(struct db_txn_active *txn)
{
    switch (txn->xa_status) {
    case TXN_XA_ACTIVE:
        return "xa active";
    case TXN_XA_DEADLOCKED:
        return "xa deadlock";
    case TXN_XA_IDLE:
        return "xa idle";
    case TXN_XA_PREPARED:
        return "xa prepared";
    case TXN_XA_ROLLEDBACK:
        return "xa rollback";
    default:
        break;
    }
    return "no xa state";
}

static void __txn_gid(ENV *env, struct db_msgbuf *mbp, struct db_txn_active *txn)
{
    uint32_t v, *xp;
    unsigned int i;
    int cnt;

    __db_msgadd(env, mbp, "\n\tGID:");
    for (cnt = 0, xp = (uint32_t *)txn->gid, i = 0;;) {
        memcpy(&v, xp++, sizeof(uint32_t));
        __db_msgadd(env, mbp, "%#lx ", (unsigned long)v);
        if ((i += sizeof(uint32_t)) >= DB_GID_SIZE)
            break;
        if (++cnt == 4) {
            db_msgbuf_flush(env, mbp);
            __db_msgadd(env, mbp, "\t\t");
            cnt = 0;
        }
    }
}

static int __txn_compare(const void *a1, const void *b1)
{

    const struct db_txn_active *a = a1;
    const struct db_txn_active *b = b1;

    if (a->txnid > b->txnid)
        return 1;
    if (a->txnid < b->txnid)
        return -1;
    return 0;
}

#else /* !HAVE_STATISTICS */

int __txn_stat_pp(DB_ENV *dbenv, struct db_txn_stat **statp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}

int __txn_stat_print_pp(DB_ENV *dbenv, uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}
#endif
