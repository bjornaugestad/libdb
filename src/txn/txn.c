#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */
/*
 * Copyright (c) 1995, 1996
 *	The President and Fellows of Harvard University.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * Margo Seltzer.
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

#include <signal.h>
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_log_cursor.h"
#include "dbinc/db_lockreq.h"
#include "dbinc/db_txn_token.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/hmac.h"
#include "dbinc/db_page.h"
#include "dbinc/hash.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

#ifdef HAVE_DST
#include "sim_inject.h" /* DST planted-bug harness. */
#endif

#ifndef NDEBUG
/*
 *	DIAGNOSTIC-ONLY crash hook for the SSI commit-window durability test
 *	(test/isolation/test_ssi_crash_pivot.c).  Cahill's SSI has no crash
 *	model: the pivot check is a live-execution argument, so the question "can
 *	a pivot become DURABLE because the crash landed inside its commit
 *	window?" is not answered by the algorithm, and it cannot be asked from
 *	userspace -- the interesting points (pivot decided but TXN_DTL_SICHECKED
 *	not yet published; check done, commit record not yet written; commit
 *	record written and flushed) are all INSIDE one library call.
 *
 *	When SSI_CRASH_AT names a point and this transaction is the marked victim
 *	(DB_TXN->set_name("ssi-pivot")), the process dies right there with
 *	SIGKILL: no atexit, no unwinding, no flush, exactly as a power loss.
 *
 *	Compiles to NOTHING outside --enable-diagnostic, and even in a diagnostic
 *	build it is inert unless BOTH the env var is set AND the transaction was
 *	explicitly named.  Production builds are unaffected.
 */
static void __txn_ssi_crash(DB_TXN *txn, int point)
{
    char *v;

    if (txn->name == NULL || strcmp(txn->name, "ssi-pivot") != 0)
        return;
    if ((v = getenv("SSI_CRASH_AT")) == NULL || atoi(v) != point)
        return;
    (void)fprintf(stderr, "[child] SSI_CRASH_AT=%d reached, SIGKILL\n", point);
    (void)fflush(stderr);
    (void)raise(SIGKILL);
}
#define SSI_CRASH_POINT(txn, n) __txn_ssi_crash(txn, n)
#else
#define SSI_CRASH_POINT(txn, n) NOP_STATEMENT
#endif

#define LOG_FLAGS(txn)                                                                             \
    (DB_LOG_COMMIT |                                                                               \
     (f_isset((txn)->flags, TXN_SYNC) ? DB_FLUSH : (f_isset((txn)->flags, TXN_WRITE_NOSYNC) ? DB_LOG_WRNOSYNC : 0)))

/*
 * SI_CLEANUP_TRIGGER_DIV lives in dbinc/lock.h: it bounds a lock-region
 * population, and DB_ENV->lock_stat_print reports the ceiling it implies.
 */

/*
 * __txn_isvalid enumerated types.  We cannot simply use the transaction
 * statuses, because different statuses need to be handled differently
 * depending on the caller.
 */
typedef enum { TXN_OP_ABORT, TXN_OP_COMMIT, TXN_OP_DISCARD, TXN_OP_PREPARE } txnop_t;

static int __txn_abort_pp(DB_TXN *);
static int __txn_applied __P((struct __env *, DB_THREAD_INFO *, DB_COMMIT_INFO *, db_timeout_t));
static void __txn_build_token(DB_TXN *, struct db_lsn *);
static int __txn_begin_int(DB_TXN *);
static int __txn_close_cursors(DB_TXN *);
static int __txn_commit_pp(DB_TXN *, uint32_t);
static int __txn_discard(DB_TXN *, uint32_t);
static int __txn_end(DB_TXN *, int);
static int __txn_isvalid(const DB_TXN *, txnop_t);
static int __txn_undo(DB_TXN *);
static int __txn_set_commit_token(DB_TXN *txn, struct db_txn_token *);
static void __txn_set_txn_lsnp(DB_TXN *, struct db_lsn **, struct db_lsn **);

#define TxnAlloc "Unable to allocate a transaction handle"

/*
 *	struct __env->txn_begin pre/post processing.
 */
int __txn_begin_pp(DB_ENV *dbenv, DB_TXN *parent, DB_TXN **txnpp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int rep_check, ret;

    struct __env *env = dbenv->env;

    if (!env_txn_on(env))
        return __env_not_config(env, "txn_begin", DB_INIT_TXN);

    if ((ret = __db_fchk(env, "txn_begin", flags,
                         DB_IGNORE_LEASE | DB_READ_COMMITTED | DB_READ_UNCOMMITTED | DB_TXN_FAMILY |
                             DB_TXN_NOSYNC | DB_TXN_SERIALIZABLE | DB_TXN_SNAPSHOT | DB_TXN_SYNC |
                             DB_TXN_WAIT | DB_TXN_WRITE_NOSYNC | DB_TXN_NOWAIT | DB_TXN_BULK)) != 0)
        return ret;
    if ((ret = __db_fcchk(env, "txn_begin", flags, DB_TXN_WRITE_NOSYNC | DB_TXN_NOSYNC,
                          DB_TXN_SYNC)) != 0)
        return ret;
    if ((ret = __db_fcchk(env, "txn_begin", flags, DB_TXN_WRITE_NOSYNC, DB_TXN_NOSYNC)) != 0)
        return ret;
    if (parent != NULL && flags_isset(flags, DB_TXN_FAMILY)) {
        __db_errx(env, DB_STR("4521", "Family transactions cannot have parents"));
        return EINVAL;
    } else if (txn_is_real(parent) &&
               ((!f_isset(parent->flags, TXN_SNAPSHOT) && flags_isset(flags, DB_TXN_SNAPSHOT)) ||
                (!f_isset(parent->flags, TXN_SNAPSHOT_SAFE) && flags_isset(flags, DB_TXN_SERIALIZABLE)))) {
        __db_errx(env, DB_STR("4522", "Child transaction snapshot setting must match parent"));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Replication accounts for top-level transactions. */
    rep_check = IS_ENV_REPLICATED(env) && !txn_is_real(parent) && !flags_isset(flags, DB_TXN_FAMILY);

    if (rep_check && (ret = __op_rep_enter(env, 0, 1)) != 0)
        goto err;

    ret = __txn_begin(env, ip, parent, txnpp, flags);

    /*
     * We only decrement the count if the operation fails.
     * Otherwise the count will be decremented when the
     * txn is resolved by txn_commit, txn_abort, etc.
     */
    if (ret != 0 && rep_check)
        (void)__op_rep_exit(env);

err:
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->txn_begin.
 *
 * This is a wrapper to the actual begin process.  We allocate a DB_TXN
 * structure for the caller and then call into __txn_begin_int code.
 *
 * Internally, we use TXN_DETAIL structures, but the DB_TXN structure
 * provides access to the transaction ID and the offset in the transaction
 * region of the TXN_DETAIL structure.
 */
int __txn_begin(struct __env *env, DB_THREAD_INFO *ip, DB_TXN *parent, DB_TXN **txnpp, uint32_t flags)
{
    DB_LOCKREGION *region;
    DB_TXN *txn;
    TXN_DETAIL *ptd, *td;
    int ret;

    if (env_isset_flags(env, ENV_FORCE_TXN_BULK))
        flags |= DB_TXN_BULK;

    *txnpp = NULL;
    txn = calloc(1, sizeof(DB_TXN));
    ret = 0;
    if (txn == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(DB_TXN)));
        __db_errx(env, TxnAlloc);
        return ret;
    }

    DB_ENV *dbenv = env->env_dbenv;
    txn->mgrp = env->env_tx_handle;
    txn->parent = parent;
    if (parent != NULL && f_isset(parent->flags, TXN_FAMILY))
        parent = NULL;
    txn_kids_init(&txn->kids);
    txn_events_init(txn);
    txn_logs_init(txn);
    txn_cursors_init(&txn->my_cursors);
    txn_femfs_init(&txn->femfs);
    txn->flags = TXN_MALLOC;
    txn->thread_info = ip != NULL ? ip : (parent != NULL ? parent->thread_info : NULL);

    /*
     * Set the sync mode for commit.  Any local bits override those
     * in the environment.  SYNC is the default.
     */
    if (flags_isset(flags, DB_TXN_SYNC))
        f_set(&txn->flags, TXN_SYNC);
    else if (flags_isset(flags, DB_TXN_NOSYNC))
        f_set(&txn->flags, TXN_NOSYNC);
    else if (flags_isset(flags, DB_TXN_WRITE_NOSYNC))
        f_set(&txn->flags, TXN_WRITE_NOSYNC);
    else if (f_isset(dbenv->flags, DB_ENV_TXN_NOSYNC))
        f_set(&txn->flags, TXN_NOSYNC);
    else if (f_isset(dbenv->flags, DB_ENV_TXN_WRITE_NOSYNC))
        f_set(&txn->flags, TXN_WRITE_NOSYNC);
    else
        f_set(&txn->flags, TXN_SYNC);

    if (flags_isset(flags, DB_TXN_NOWAIT) || (f_isset(dbenv->flags, DB_ENV_TXN_NOWAIT) && !flags_isset(flags, DB_TXN_WAIT)))
        f_set(&txn->flags, TXN_NOWAIT);
    if (flags_isset(flags, DB_READ_COMMITTED))
        f_set(&txn->flags, TXN_READ_COMMITTED);
    if (flags_isset(flags, DB_READ_UNCOMMITTED))
        f_set(&txn->flags, TXN_READ_UNCOMMITTED);
    if (flags_isset(flags, DB_TXN_FAMILY))
        f_set(&txn->flags, TXN_FAMILY | TXN_INFAMILY | TXN_READONLY);
    /*
     * Establish the isolation level:
     *
     *   DB_TXN_SNAPSHOT     => plain snapshot isolation (MVCC substrate
     *                          only, TXN_SNAPSHOT).  May exhibit the
     *                          classic SI anomalies (write skew, the
     *                          read-only-transaction anomaly), exactly as
     *                          legacy Berkeley struct db behaved.
     *
     *   DB_TXN_SERIALIZABLE => serializable snapshot isolation (SSI): the
     *                          snapshot substrate PLUS Cahill rw-conflict
     *                          detection (TXN_SNAPSHOT | TXN_SNAPSHOT_SAFE).
     *
     * A child inherits its parent's level; the env-wide defaults
     * DB_ENV_TXN_SNAPSHOT / DB_ENV_TXN_SERIALIZABLE supply it when neither
     * a flag nor a parent does.  DB_TXN_SERIALIZABLE implies the snapshot
     * substrate, so it also triggers the rep-client guard below.
     */
    if (flags_isset(flags, DB_TXN_SNAPSHOT | DB_TXN_SERIALIZABLE) ||
        f_isset(dbenv->flags, DB_ENV_TXN_SNAPSHOT | DB_ENV_TXN_SERIALIZABLE) ||
        (parent != NULL && f_isset(parent->flags, TXN_SNAPSHOT))) {
        if (IS_REP_CLIENT(env)) {
            __db_errx(env,
                      DB_STR("4572", "DB_TXN_SNAPSHOT may not be used on a replication client"));
            return EINVAL;
        } else
            f_set(&txn->flags, TXN_SNAPSHOT);
    }
    /*
     * SSI (serializable snapshot isolation) layers rw-antidependency
     * tracking on top of the snapshot substrate.  Turn it on only when the
     * caller explicitly asked for serializability -- via DB_TXN_SERIALIZABLE,
     * the DB_ENV_TXN_SERIALIZABLE env default, or a SERIALIZABLE parent.
     * Plain DB_TXN_SNAPSHOT gets none of it.  (TXN_SNAPSHOT is already set
     * above for these transactions, and a replication client has already
     * returned EINVAL.)
     */
    if (flags_isset(flags, DB_TXN_SERIALIZABLE) || f_isset(dbenv->flags, DB_ENV_TXN_SERIALIZABLE) ||
        (parent != NULL && f_isset(parent->flags, TXN_SNAPSHOT_SAFE))) {
        f_set(&txn->flags, TXN_SNAPSHOT_SAFE);
        /*
         * SSI: committed readers' SIREAD markers persist until GC, which
         * otherwise runs only at checkpoint -- so between checkpoints the
         * marker count (and the committed-reader locker/detail structs it
         * pins) can grow until the next sweep, exhausting the statically
         * sized lock region in a long-lived process with no checkpoint
         * (a pure read-only SSI workload writes nothing, so checkpoint
         * never runs).  Bound it with a pressure trigger at txn_begin:
         * when the live-marker count crosses a fraction of the currently
         * allocated lock objects, run the best-effort sweep now, before we
         * begin (and allocate more).  No region lock is held here, so
         * __lock_sicleanup's txn-system-lock-first ordering is respected.
         */
        if (parent == NULL && env_locking_on(env)) {
            DB_LOCKREGION *lkreg = env->env_lk_handle->reginfo.primary;
            /*
             * The sweep fires when live SIREAD markers pass
             * st_objects / SI_CLEANUP_TRIGGER_DIV, so the
             * committed-reader footprint is a bounded sawtooth whose
             * ceiling is that fraction of the lock-object table --
             * independent of transaction count.  The sweep also
             * reclaims the committed-reader locker and detail structs
             * the markers were pinning (__lock_sireap_lockers /
             * __txn_reap_si_details), so those do not accumulate
             * either.  st_objects is always non-zero, so the bound
             * holds whether or not a max is configured.
             *
             * Divisor 8 (rather than 2) keeps the steady state low:
             * measured on a read-only SSI soak it lowers the ceiling
             * ~4x AND runs the common path faster, because a shorter
             * sireaders list is cheaper to walk per lock_get and a
             * smaller marker population is cheaper to sweep -- the
             * more-frequent sweep more than pays for itself.
             */
            uint32_t nobj = lkreg->stat.st_objects;
            if (nobj != 0 &&
                atomic_read_relaxed(&lkreg->nsireaders) > (int64_t)nobj / SI_CLEANUP_TRIGGER_DIV)
                (void)__lock_sicleanup(env);
        }
    }
    if (flags_isset(flags, DB_IGNORE_LEASE))
        f_set(&txn->flags, TXN_IGNORE_LEASE);

    /*
     * We set TXN_BULK only for the outermost transaction.  This
     * is a temporary limitation; in the future we will allow it
     * for nested transactions as well.  See #17669 for details.
     *
     * Also, ignore requests for DB_TXN_BULK if replication is enabled.
     */
    if (flags_isset(flags, DB_TXN_BULK) && parent == NULL && !env_rep_on(txn->mgrp->env))
        f_set(&txn->flags, TXN_BULK);

    ret = __txn_begin_int(txn);
    if (ret != 0)
        goto err;
    td = txn->td;

    if (parent != NULL) {
        ptd = parent->td;
        txn_kids_insert_head(&parent->kids, txn);
        SH_TAILQ_INSERT_HEAD(&ptd->kids, td, klinks, __txn_detail);
    }

    if (env_locking_on(env)) {
        region = env->env_lk_handle->reginfo.primary;
        if (parent != NULL) {
            ret = __lock_inherit_timeout(env, parent->locker, txn->locker);
            /* No parent locker set yet. */
            if (ret == EINVAL) {
                parent = NULL;
                ret = 0;
            }
            if (ret != 0)
                goto err;
        }

        /*
         * Parent is NULL if we have no parent
         * or it has no timeouts set.
         */
        if (parent == NULL && region->tx_timeout != 0)
            if ((ret = __lock_set_timeout(env, txn->locker, region->tx_timeout,
                                          DB_SET_TXN_TIMEOUT)) != 0)
                goto err;
    }

    *txnpp = txn;
    return 0;

err:
    free(txn);
    return ret;
}

/*
 *	Find a range of useable transaction ids.
 */
int __txn_recycle_id(struct __env *env, int locked)
{
    struct db_lsn null_lsn;
    TXN_DETAIL *td;
    uint32_t *ids;
    int nids, ret;

    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_TXNREGION *region = mgr->reginfo.primary;

    ret = __os_malloc(env, sizeof(uint32_t) * region->curtxns, &ids);
    if (ret != 0) {
        __db_errx(env, DB_STR("4523", "Unable to allocate transaction recycle buffer"));
        return ret;
    }
    nids = 0;
    SH_TAILQ_FOREACH(td, &region->active_txn, links, __txn_detail)
    ids[nids++] = td->txnid;
    region->last_txnid = TXN_MINIMUM - 1;
    region->cur_maxid = TXN_MAXIMUM;
    if (nids != 0)
        __db_idspace(ids, nids, &region->last_txnid, &region->cur_maxid);
    free(ids);

    /*
     * Check env_logging_on rather than DBENV_LOGGING as we want to emit this
     * record at the end of recovery.
     */
    if (env_logging_on(env)) {
        if (locked)
            TXN_SYSTEM_UNLOCK(env);
        ret = __txn_recycle_log(env, NULL, &null_lsn, 0, region->last_txnid + 1, region->cur_maxid);
        /* Make it simple on the caller, if error we hold the lock. */
        if (locked && ret != 0)
            TXN_SYSTEM_LOCK(env);
    }

    return ret;
}

/*
 *	RFC 0015 S4: may a committed MVCC-writer txn's td->mvcc_mtx be retained
 *	in the region cache for the next writer, instead of __mutex_free'd (and
 *	__mutex_alloc'd on the next first dirty fget)?  Each of those takes the
 *	single global mutex region latch, twice per MVCC writer txn -- the P13
 *	shape, and on FreeBSD each __mutex_free also pays libthr's O(N)
 *	pshared_gc (the F4 mechanism).
 *
 *	On by default.  DB_NO_MVCC_MTX_REUSE restores the alloc/free-per-writer
 *	behaviour so the A/B runs on ONE binary with only a runtime switch
 *	varying, following the DB_NO_LOCKER_MUTEX_REUSE (lock_id.c) and
 *	DB_NO_OPTREAD precedents.  Cached in a process-local static: it is a
 *	pure performance choice, so attachers need not agree -- the cache is in
 *	the shared region and any attacher may pop from or push to it.
 */
static int __txn_mvcc_mtx_reuse(void)
{
    static int cached = -1;

    if (cached == -1)
        cached = getenv("DB_NO_MVCC_MTX_REUSE") != NULL ? 0 : 1;
    return cached;
}

/*
 *	Normal struct db version of txn_begin.
 */
static int __txn_begin_int(DB_TXN *txn)
{
    uint32_t id;
    int inserted, ret;

    DB_TXNMGR *mgr = txn->mgrp;
    struct __env *env = mgr->env;
    DB_ENV *dbenv = env->env_dbenv;
    DB_TXNREGION *region = mgr->reginfo.primary;
    TXN_DETAIL *td = NULL;
    inserted = 0;

    TXN_SYSTEM_LOCK(env);
    if (!f_isset(txn->flags, TXN_COMPENSATE) && f_isset(region->flags, TXN_IN_RECOVERY)) {
        __db_errx(env, DB_STR("4524", "operation not permitted during recovery"));
        ret = EINVAL;
        goto err;
    }

    /*
     * Allocate a new transaction id. Our current valid range can span
     * the maximum valid value, so check for it and wrap manually.
     */
    if (region->last_txnid == TXN_MAXIMUM && region->cur_maxid != TXN_MAXIMUM)
        region->last_txnid = TXN_MINIMUM - 1;

    /*
     * Allocate a new transaction detail structure.  S5: when the region
     * free list is enabled, pop a recycled detail (same fixed size) rather
     * than searching the allocator's size queues under TXN_SYSTEM_LOCK --
     * which we already hold.  __txn_end pushes details here.  Every field a
     * detail is read through is reset below (begin already assumes
     * __env_alloc does not zero -- see the si_ref comment), so a recycled
     * detail is no staler than a freshly-allocated one.  The list refills
     * from __env_alloc only when empty.
     */
    if (f_isset(region->flags, TXN_REGION_FREELIST) &&
        (td = SH_TAILQ_FIRST(&region->free_txn, __txn_detail)) != NULL) {
        SH_TAILQ_REMOVE(&region->free_txn, td, links, __txn_detail);
    } else if ((ret = __env_alloc(&mgr->reginfo, sizeof(TXN_DETAIL), &td)) != 0) {
        __db_errx(env, DB_STR("4525", "Unable to allocate memory for transaction detail"));
        goto err;
    }

    id = ++region->last_txnid;

#ifdef HAVE_STATISTICS
    STAT_INC(env, txn, nbegins, region->stat.st_nbegins, id);
    STAT_INC(env, txn, nactive, region->stat.st_nactive, id);
    if (region->stat.st_nactive > region->stat.st_maxnactive)
        STAT_SET(env, txn, maxnactive, region->stat.st_maxnactive, region->stat.st_nactive, id);
#endif

    td->txnid = id;
    dbenv->thread_id(dbenv, &td->pid, &td->tid);

    lsn_set_zero(&td->last_lsn);
    lsn_set_zero(&td->begin_lsn);
    SH_TAILQ_INIT(&td->kids);
    if (txn->parent != NULL && !f_isset((txn->parent)->flags, TXN_FAMILY))
        td->parent = R_OFFSET(&mgr->reginfo, txn->parent->td);
    else
        td->parent = INVALID_ROFF;
    td->name = INVALID_ROFF;
    lsn_set_max(&td->read_lsn);
    lsn_set_max(&td->visible_lsn);
    td->mvcc_ref = 0;
    td->mvcc_mtx = MUTEX_INVALID;
    /*
     * RFC 0015 S4: hand this detail a retained MTX_TXN_MVCC mutex from the
     * region cache if one is stashed, so the first dirty fget
     * (mp_fget.c:268) finds mvcc_mtx != MUTEX_INVALID and skips
     * __mutex_alloc (and __txn_end skips the matching __mutex_free).  We
     * hold TXN_SYSTEM_LOCK across this whole section, which is the same
     * latch __txn_end pushes under, so the stack needs no separate mutex.
     * A non-MVCC txn simply never touches the mutex; it is pushed back
     * unused at end.  Skipped under DB_ENV_FAILCHK (F6): a retained,
     * never-locked mutex has no owner for failchk to key on, so match
     * P13's rule and keep allocating/freeing per txn when failchk is on.
     */
    if (__txn_mvcc_mtx_reuse() && !f_isset(dbenv->flags, DB_ENV_FAILCHK) &&
        region->free_mvcc_mtx != INVALID_ROFF && region->free_mvcc_n != 0) {
        db_mutex_t *mv = R_ADDR(&mgr->reginfo, region->free_mvcc_mtx);
        td->mvcc_mtx = mv[--region->free_mvcc_n];
    }
    td->status = TXN_RUNNING;
    td->flags = f_isset(txn->flags, TXN_NOWAIT) ? TXN_DTL_NOWAIT : 0;
    td->nlog_dbs = 0;
    td->nlog_slots = TXN_NSLOTS;
    td->log_dbs = R_OFFSET(&mgr->reginfo, td->slots);

    /* XA specific fields. */
    td->xa_ref = 1;
    td->xa_br_status = TXN_XA_IDLE;

    /*
     * SSI: no SIREAD markers reference this detail yet.  This must be
     * initialized under TXN_SYSTEM_LOCK and *before* the detail is placed
     * on the active-transaction list below: TXN_DETAIL is allocated from
     * region memory without guaranteed zeroing, and concurrent walkers of
     * the active list (lock-manager conflict flagging, checkpoint marker
     * reclaim, stats) read si_ref.  Publishing the detail before setting
     * this field lets them observe garbage.
     */
    atomic_store_explicit(&td->si_ref, 0, memory_order_relaxed);

    /* Place transaction on active transaction list. */
    SH_TAILQ_INSERT_HEAD(&region->active_txn, td, links, __txn_detail);
    region->curtxns++;

    /* Increment bulk transaction counter while holding transaction lock. */
    if (f_isset(txn->flags, TXN_BULK))
        ((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->n_bulk_txn++;

    inserted = 1;

    if (region->last_txnid == region->cur_maxid) {
        ret = __txn_recycle_id(env, 1);
        if (ret != 0)
            goto err;
    } else
        TXN_SYSTEM_UNLOCK(env);

    txn->txnid = id;
    txn->td = td;

    /* Allocate a locker for this txn. */
    if (env_locking_on(env) && (ret = __lock_getlocker(env->env_lk_handle, id, 1, &txn->locker)) != 0)
        goto err;

    /* SSI: link the locker to its transaction detail. */
    if (txn->locker != NULL)
        txn->locker->td_off = R_OFFSET(&mgr->reginfo, td);

    txn->abort = __txn_abort_pp;
    txn->commit = __txn_commit_pp;
    txn->discard = __txn_discard;
    txn->get_name = __txn_get_name;
    txn->get_priority = __txn_get_priority;
    txn->id = __txn_id;
    txn->prepare = __txn_prepare;
    txn->set_commit_token = __txn_set_commit_token;
    txn->set_txn_lsnp = __txn_set_txn_lsnp;
    txn->set_name = __txn_set_name;
    txn->set_priority = __txn_set_priority;
    txn->set_timeout = __txn_set_timeout;

    /* We can't call __txn_set_priority until txn->td is set. */
    if (env_locking_on(env) &&
        (ret = __txn_set_priority(txn, txn->parent == NULL ? TXN_PRIORITY_DEFAULT
                                                           : txn->parent->locker->priority)) != 0)
        goto err;
    else
        td->priority = 0;

    /*
     * If this is a transaction family, we must link the child to the
     * maximal grandparent in the lock table for deadlock detection.
     */
    if (txn->parent != NULL) {
        if (env_locking_on(env) &&
            (ret = __lock_addfamilylocker(env, txn->parent->txnid, txn->txnid,
                                          f_isset((txn->parent)->flags, TXN_FAMILY))) != 0)
            goto err;

        /*
         * If the parent is only used to establish compatability, do
         * not reference it again.
         */
        if (f_isset((txn->parent)->flags, TXN_FAMILY)) {
            txn->parent = NULL;
            f_set(&txn->flags, TXN_INFAMILY);
        }
    }

    if (f_isset(txn->flags, TXN_MALLOC)) {
        if ((mgr->mutex) != MUTEX_INVALID && mutex_lock(env, mgr->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        txn_chain_insert_tail(&mgr->txn_chain, txn);
        if ((mgr->mutex) != MUTEX_INVALID && mutex_unlock(env, mgr->mutex) != 0)
            return DB_RUNRECOVERY;
    }

    return 0;

err:
    if (inserted) {
        TXN_SYSTEM_LOCK(env);
        SH_TAILQ_REMOVE(&region->active_txn, td, links, __txn_detail);
        region->curtxns--;
        if (f_isset(txn->flags, TXN_BULK))
            ((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->n_bulk_txn--;
    }
    if (td != NULL)
        __env_alloc_free(&mgr->reginfo, td);
    TXN_SYSTEM_UNLOCK(env);
    return ret;
}

/*
 *	Fill in the fields of the local transaction structure given
 *	the detail transaction structure.  Optionally link transactions
 *	to transaction manager list.
 */
int __txn_continue(struct __env *env, DB_TXN *txn, TXN_DETAIL *td, DB_THREAD_INFO *ip, int add_to_list)
{
    DB_LOCKREGION *region;

    int ret = 0;

    /*
     * This code follows the order of the structure definition so it
     * is relatively easy to make sure that we are setting everything.
     */
    DB_TXNMGR *mgr = txn->mgrp = env->env_tx_handle;
    txn->parent = NULL;
    txn->thread_info = ip;
    txn->txnid = td->txnid;
    txn->name = NULL;
    txn->td = td;
    td->xa_ref++;

    /* This never seems to be used: txn->expire */
    txn->txn_list = NULL;

    txn_kids_init(&txn->kids);
    txn_events_init(txn);
    txn_logs_init(txn);

    /*
     * These fields should never persist across different processes as we
     * require that cursors be opened/closed within the same service routine
     * and we disallow file level operations in XA transactions.
     */
    txn_cursors_init(&txn->my_cursors);
    txn_femfs_init(&txn->femfs);

    /* Put the transaction onto the transaction manager's list. */
    if (add_to_list) {
        if ((mgr->mutex) != MUTEX_INVALID && mutex_lock(env, mgr->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        txn_chain_insert_tail(&mgr->txn_chain, txn);
        if ((mgr->mutex) != MUTEX_INVALID && mutex_unlock(env, mgr->mutex) != 0)
            return DB_RUNRECOVERY;
    }

    txn->token_buffer = 0;
    txn->cursors = 0;

    txn->abort = __txn_abort_pp;
    txn->commit = __txn_commit_pp;
    txn->discard = __txn_discard;
    txn->get_name = __txn_get_name;
    txn->get_priority = __txn_get_priority;
    txn->id = __txn_id;
    txn->prepare = __txn_prepare;
    txn->set_commit_token = __txn_set_commit_token;
    txn->set_name = __txn_set_name;
    txn->set_priority = __txn_set_priority;
    txn->set_timeout = __txn_set_timeout;
    txn->set_txn_lsnp = __txn_set_txn_lsnp;

    /* XXX Do we need to explicitly set a SYNC flag here? */
    txn->flags = TXN_MALLOC | (f_isset(td->flags, TXN_DTL_NOWAIT) ? TXN_NOWAIT : 0);
    txn->xa_thr_status = TXN_XA_THREAD_NOTA;

    /*
     * If this is a restored transaction, we need to propagate that fact
     * to the process-local structure.  However, if it's not a restored
     * transaction, we need to make sure that we have a locker associated
     * with this transaction.
     */
    if (f_isset(td->flags, TXN_DTL_RESTORED))
        f_set(&txn->flags, TXN_RESTORED);
    else if ((ret = __lock_getlocker(env->env_lk_handle, txn->txnid, 0, &txn->locker)) == 0)
        ret = __txn_set_priority(txn, td->priority);

    if (env_locking_on(env)) {
        region = env->env_lk_handle->reginfo.primary;
        if (region->tx_timeout != 0 &&
            (ret = __lock_set_timeout(env, txn->locker, region->tx_timeout, DB_SET_TXN_TIMEOUT)) !=
                0)
            return ret;
        txn->lock_timeout = region->tx_timeout;
    }

    return ret;
}

/*
 *	Interface routine to TXN->commit.
 */
static int __txn_commit_pp(DB_TXN *txn, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int rep_check, ret, t_ret;

    struct __env *env = txn->mgrp->env;
    rep_check = IS_ENV_REPLICATED(env) && txn->parent == NULL && txn_is_real(txn);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __txn_commit(txn, flags);
    if (rep_check && (t_ret = __op_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;
    env_leave(env, ip);
    return ret;
}

/*
 *	Commit a transaction.
 */
int __txn_commit(DB_TXN *txn, uint32_t flags)
{
    struct db_dbt list_dbt;
    struct db_lockreq request;
    DB_TXN *kid;
    struct db_lsn token_lsn;
    int ret, t_ret;

    struct __env *env = txn->mgrp->env;
    TXN_DETAIL *td = txn->td;

    DB_ASSERT(env, txn->xa_thr_status == TXN_XA_THREAD_NOTA || td->xa_ref == 1);
    /*
     * A common mistake in Berkeley struct db programs is to mis-handle deadlock
     * return.  If the transaction deadlocked, they want abort, not commit.
     */
    if (f_isset(txn->flags, TXN_DEADLOCK)) {
        ret = __db_txn_deadlock_err(env, txn);
        goto err;
    }

    /*
     * SSI: a snapshot-safe transaction that became the pivot of a dangerous
     * structure (both the read end and the write end of rw-conflicts, i.e.
     * has both TXN_DTL_RCONF and TXN_DTL_WCONF) cannot commit -- doing so
     * could produce a non-serializable schedule.
     *
     * The pivot flags are set on td by concurrent writers in the lock
     * manager and in mpool, which serialize their flag writes on the
     * txn-region mutex (see __lock_get_internal, __memp_si_rwconflict).
     * Read both flags under that mutex so the two-flag test is atomic with
     * respect to a writer recording our second conflict edge.
     *
     * This is our ONLY pivot check: everything below (cursor close, lease
     * check, log write) is past the point where aborting on a late edge
     * would be correct, and __txn_end does not publish TXN_COMMITTED until
     * much later.  So, in the same critical section, publish
     * TXN_DTL_SICHECKED: it tells a writer that arrives during that whole
     * span that this transaction will not look at its pivot flags again, so
     * the writer must resolve the edge itself (abort with
     * DB_SNAPSHOT_UNSAFE) rather than defer to a check that has already
     * happened.  Without it a writer treats us as "still running, already
     * flagged, it will abort at its check" and both transactions commit a
     * write skew (issue #136).
     *
     * Only a snapshot-safe txn is examined by those writers, so nothing is
     * published for the ordinary path.
     */
    if (f_isset(txn->flags, TXN_SNAPSHOT_SAFE)) {
        if (env_txn_on(env))
            TXN_SYSTEM_LOCK(env);
        int is_pivot = f_isset(td->flags, TXN_DTL_WCONF) && f_isset(td->flags, TXN_DTL_RCONF);
        /* Crash point 1: pivot decided, SICHECKED not yet published. */
        SSI_CRASH_POINT(txn, 1);
        if (!is_pivot)
            f_set(&td->flags, TXN_DTL_SICHECKED);
        if (env_txn_on(env))
            TXN_SYSTEM_UNLOCK(env);
        /* Crash point 2: check done, SICHECKED published. */
        SSI_CRASH_POINT(txn, 2);
        if (is_pivot) {
            ret = DB_SNAPSHOT_CONFLICT;
            goto err;
        }
    }

    /* Close registered cursors before committing. */
    ret = __txn_close_cursors(txn);
    if (ret != 0)
        goto err;

    ret = __txn_isvalid(txn, TXN_OP_COMMIT);
    if (ret != 0)
        return ret;

    /*
     * Check for master leases at the beginning.  If we are a master and
     * cannot have valid leases now, we error and abort this txn.  There
     * should always be a perm record in the log because the master updates
     * the LSN history system database in rep_start() (with IGNORE_LEASE
     * set).
     *
     * Only check leases if this txn writes to the log file
     * (i.e. td->last_lsn).
     */
    if (txn->parent == NULL && IS_REP_MASTER(env) && IS_USING_LEASES(env) &&
        !f_isset(txn->flags, TXN_IGNORE_LEASE) && !lsn_is_zero(td->last_lsn) &&
        (ret = __rep_lease_check(env, 1)) != 0) {
        DB_ASSERT(env, ret != DB_NOTFOUND);
        goto err;
    }

    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    /*
     * No mutex is needed as envid is read-only once it is set.
     */
    uint32_t id = renv->envid;

    /*
     * We clear flags that are incorrect, ignoring any flag errors, and
     * default to synchronous operations.  By definition, transaction
     * handles are dead when we return, and this error should never
     * happen, but we don't want to fail in the field 'cause the app is
     * specifying the wrong flag for some reason.
     */
    if (__db_fchk(env, "DB_TXN->commit", flags,
                  DB_TXN_NOSYNC | DB_TXN_SYNC | DB_TXN_WRITE_NOSYNC) != 0)
        flags = DB_TXN_SYNC;
    if (__db_fcchk(env, "DB_TXN->commit", flags, DB_TXN_SYNC,
                   DB_TXN_NOSYNC | DB_TXN_WRITE_NOSYNC) != 0)
        flags = DB_TXN_SYNC;

    if (flags_isset(flags, DB_TXN_WRITE_NOSYNC)) {
        f_clear(&txn->flags, TXN_SYNC_FLAGS);
        f_set(&txn->flags, TXN_WRITE_NOSYNC);
    }
    if (flags_isset(flags, DB_TXN_NOSYNC)) {
        f_clear(&txn->flags, TXN_SYNC_FLAGS);
        f_set(&txn->flags, TXN_NOSYNC);
    }
    if (flags_isset(flags, DB_TXN_SYNC)) {
        f_clear(&txn->flags, TXN_SYNC_FLAGS);
        f_set(&txn->flags, TXN_SYNC);
    }

    DB_ASSERT(env, f_isset(txn->flags, TXN_SYNC_FLAGS));

    /*
     * Commit any unresolved children.  If anyone fails to commit,
     * then try to abort the rest of the kids and then abort the parent.
     * Abort should never fail; if it does, we bail out immediately.
     */
    while ((kid = txn_kids_first(&txn->kids)) != NULL)
        if ((ret = __txn_commit(kid, flags)) != 0)
            while ((kid = txn_kids_first(&txn->kids)) != NULL)
                if ((t_ret = __txn_abort(kid)) != 0)
                    return (__env_panic(env, t_ret));

    /*
     * If there are any log records, write a log record and sync the log,
     * else do no log writes.  If the commit is for a child transaction,
     * we do not need to commit the child synchronously since it may still
     * abort (if its parent aborts), and otherwise its parent or ultimate
     * ancestor will write synchronously.
     */
    lsn_set_zero(&token_lsn);
    if (DBENV_LOGGING(env) && (!lsn_is_zero(td->last_lsn) || txn_logs_first(txn) != NULL)) {
        if (txn->parent == NULL) {
            /*
             * We are about to free all the read locks for this
             * transaction below.  Some of those locks might be
             * handle locks which should not be freed, because
             * they will be freed when the handle is closed. Check
             * the events and preprocess any trades now so we don't
             * release the locks below.
             */
            if ((ret = __txn_doevents(env, txn, TXN_COMMIT, 1)) != 0)
                goto err;

            memset(&request, 0, sizeof(request));
            if (env_locking_on(env)) {
                request.op = DB_LOCK_PUT_READ;
                if (IS_REP_MASTER(env) && !lsn_is_zero(td->last_lsn)) {
                    memset(&list_dbt, 0, sizeof(list_dbt));
                    request.obj = &list_dbt;
                }
                ret = __lock_vec(env, txn->locker, 0, &request, 1, NULL);
            }

            if (ret == 0 && !lsn_is_zero(td->last_lsn)) {
                ret = __txn_flush_fe_files(txn);
                /*
                 * Crash point 3: read locks released, commit
                 * record not yet written -- nothing durable.
                 */
                SSI_CRASH_POINT(txn, 3);
                if (ret == 0)
                    ret = __txn_regop_log(env, txn, &td->visible_lsn, LOG_FLAGS(txn), TXN_COMMIT,
                                          (int32_t)time(NULL), id, request.obj);
                /*
                 * Crash point 4: the commit record is written and
                 * (under DB_TXN_SYNC) flushed.  A transaction that
                 * reaches here IS durable and recovery WILL redo
                 * it -- which is precisely why a pivot must never
                 * be allowed to get this far.
                 */
                SSI_CRASH_POINT(txn, 4);
                if (ret == 0)
                    token_lsn = td->last_lsn = td->visible_lsn;
#ifndef NDEBUG
                if (ret == 0) {
                    struct db_lsn s_lsn;

                    DB_ASSERT(env, __log_current_lsn_int(env, &s_lsn, NULL, NULL) == 0);
                    DB_ASSERT(env, log_compare(&td->visible_lsn, &s_lsn) <= 0);
                }
#endif
            }

            if (request.obj != NULL && request.obj->data != NULL)
                free(request.obj->data);
            if (ret != 0)
                goto err;
        } else {
            /* Log the commit in the parent! */
            if (!lsn_is_zero(td->last_lsn) &&
                (ret = __txn_child_log(env, txn->parent, &((TXN_DETAIL *)txn->parent->td)->last_lsn,
                                       0, txn->txnid, &td->last_lsn)) != 0) {
                goto err;
            }
            if (txn_logs_first(txn) != NULL) {
                /*
                 * Put the child first so we back it out first.
                 * All records are undone in reverse order.
                 */
                txn_logs_concat(txn, txn->parent);
                txn->parent->logs = txn->logs;
                txn_logs_init(txn);
            }

            f_set(&(txn->parent)->flags, TXN_CHILDCOMMIT);
        }
    }
    if (txn->token_buffer != NULL && ret == 0 && DBENV_LOGGING(env))
        __txn_build_token(txn, &token_lsn);

    if (txn->txn_list != NULL) {
        __db_txnlist_end(env, txn->txn_list);
        txn->txn_list = NULL;
    }

    if (ret != 0)
        goto err;

    /*
     * Check for master leases at the end of only a normal commit.
     * If we're a child, that is not a perm record.  If we are a
     * master and cannot get valid leases now, something happened
     * during the commit.  The only thing to do is panic.
     *
     * Only check leases if this txn writes to the log file
     * (i.e. td->last_lsn).
     */
    if (txn->parent == NULL && IS_REP_MASTER(env) && IS_USING_LEASES(env) &&
        !f_isset(txn->flags, TXN_IGNORE_LEASE) && !lsn_is_zero(td->last_lsn) &&
        (ret = __rep_lease_check(env, 1)) != 0)
        return (__env_panic(env, ret));

    /*
     * This is here rather than in __txn_end because __txn_end is
     * called too late during abort.  So commit and abort each
     * call it independently.
     */
    __txn_reset_fe_watermarks(txn);

    /* This is OK because __txn_end can only fail with a panic. */
    return (__txn_end(txn, 1));

err: /*
     * If we are prepared, then we "must" be able to commit.  We panic here
     * because even though the coordinator might be able to retry it is not
     * clear it would know to do that.  Otherwise  we'll try to abort.  If
     * that is successful, then we return whatever was in ret (that is, the
     * reason we failed).  If the abort was unsuccessful, abort probably
     * returned DB_RUNRECOVERY and we need to propagate that up.
     */
    if (td->status == TXN_PREPARED)
        return (__env_panic(env, ret));

    t_ret = __txn_abort(txn);
    if (t_ret != 0)
        ret = t_ret;
    return ret;
}

/*
 *	Close a transaction's registered cursors, all its cursors are
 *	guaranteed to be closed.
 */
static int __txn_close_cursors(DB_TXN *txn)
{
    int ret, tret;

    ret = tret = 0;
    DBC *dbc = NULL;

    if (txn == NULL)
        return 0;

    while ((dbc = txn_cursors_first(&txn->my_cursors)) != NULL) {

        DB_ASSERT(dbc->env, txn == dbc->txn);

        /*
         * Unregister the cursor from its transaction, regardless
         * of return.
         */
        txn_cursors_remove(&(txn->my_cursors), dbc);
        dbc->txn_cursors.tqe_next = NULL;
        dbc->txn_cursors.tqe_prev = NULL;

        /* Removed from the active queue here. */
        if (f_isset(dbc->flags, DBC_ACTIVE))
            ret = __dbc_close(dbc);

        dbc->txn = NULL;

        /* We have to close all cursors anyway, so continue on error. */
        if (ret != 0) {
            __db_err(dbc->env, ret, "__dbc_close");
            if (tret == 0)
                tret = ret;
        }
    }
    txn->my_cursors.tqh_first = NULL;
    txn->my_cursors.tqh_last = NULL;

    return tret; /* Return the first error if any. */
}

/*
 *	Store a pointer to user's commit token buffer, for later use.
 */
static int __txn_set_commit_token(DB_TXN *txn, struct db_txn_token *tokenp)
{

    struct __env *env = txn->mgrp->env;
    if (!env_logging_on(env))
        return __env_not_config(env, "DB_TXN->set_commit_token", DB_INIT_LOG);
    if (txn->parent != NULL) {
        __db_errx(env, DB_STR("4526", "commit token unavailable for nested txn"));
        return EINVAL;
    }
    if (IS_REP_CLIENT(env)) {
        __db_errx(env, DB_STR("4527", "may not be called on a replication client"));
        return EINVAL;
    }

    txn->token_buffer = tokenp;

#ifndef NDEBUG
    /*
     * Applications may rely on the contents of the token buffer becoming
     * valid only after a successful commit().  So it is not strictly
     * necessary to initialize the buffer here.  But in case they get
     * confused we initialize it here to a recognizably invalid value.
     */
    memset(tokenp, 0, DB_TXN_TOKEN_SIZE);
#endif

    return 0;
}

/*
 *	Stash a token describing the committing transaction into the buffer
 * previously designated by the user.  Called only in the case where the user
 * has indeed supplied a buffer address.
 */
static void __txn_build_token(DB_TXN *txn, struct db_lsn *lsnp)
{

    uint8_t *bp = txn->token_buffer->buf;
    struct __env *env = txn->mgrp->env;
    REGENV *renv = env->env_reginfo->primary;

    /* Marshal the information into external form. */
    uint32_t version = REP_COMMIT_TOKEN_FMT_VERSION;
    uint32_t gen = env_rep_on(env) ? env->env_rep_handle->region->rep_gen : 0;
    DB_HTONL_COPYOUT(env, bp, version);
    DB_HTONL_COPYOUT(env, bp, gen);
    DB_HTONL_COPYOUT(env, bp, renv->envid);
    DB_HTONL_COPYOUT(env, bp, lsnp->file);
    DB_HTONL_COPYOUT(env, bp, lsnp->offset);
}

/*
 *	Interface routine to TXN->abort.
 */
static int __txn_abort_pp(DB_TXN *txn)
{
    DB_THREAD_INFO *ip;
    int rep_check, ret, t_ret;

    struct __env *env = txn->mgrp->env;
    rep_check = IS_ENV_REPLICATED(env) && txn->parent == NULL && txn_is_real(txn);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __txn_abort(txn);
    if (rep_check && (t_ret = __op_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;
    env_leave(env, ip);
    return ret;
}

/*
 *	Abort a transaction.
 */
int __txn_abort(DB_TXN *txn)
{
    struct db_lockreq request;
    DB_TXN *kid;
    int ret;

    struct __env *env = txn->mgrp->env;
    TXN_DETAIL *td = txn->td;
    /*
     * Do not abort an XA transaction if another process is still using
     * it, however make sure that it is aborted when the last process
     * tries to abort it.
     */
    if (txn->xa_thr_status != TXN_XA_THREAD_NOTA && td->xa_ref > 1) {
        td->status = TXN_NEED_ABORT;
        return 0;
    }

    /*
     * Close registered cursors before the abort. Even if the call fails,
     * all cursors are closed.
     */
    ret = __txn_close_cursors(txn);
    if (ret != 0)
        return (__env_panic(env, ret));

    /* Ensure that abort always fails fatally. */
    ret = __txn_isvalid(txn, TXN_OP_ABORT);
    if (ret != 0)
        return (__env_panic(env, ret));

    /*
     * Clear the watermarks now.  Can't do this in __txn_end because
     * __db_refresh, called from undo, will free the DB_MPOOLFILEs.
     */
    __txn_reset_fe_watermarks(txn);

    /*
     * Try to abort any unresolved children.
     *
     * Abort either succeeds or panics the region.  As soon as we
     * see any failure, we just get out of here and return the panic
     * up.
     */
    while ((kid = txn_kids_first(&txn->kids)) != NULL)
        if ((ret = __txn_abort(kid)) != 0)
            return ret;

    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    /*
     * No mutex is needed as envid is read-only once it is set.
     */
    uint32_t id = renv->envid;

    /*
     * Fast path -- no need to do anything fancy if there were no
     * modifications (e.g., log records) for this transaction.
     * We still call txn_undo to cleanup the txn_list from our
     * children.
     */
    if (lsn_is_zero(td->last_lsn) && txn_logs_first(txn) == NULL) {
        if (txn->txn_list == NULL)
            goto done;
        else
            goto undo;
    }

    if (env_locking_on(env)) {
        /* Allocate a locker for this restored txn if necessary. */
        if (txn->locker == NULL &&
            (ret = __lock_getlocker(env->env_lk_handle, txn->txnid, 1, &txn->locker)) != 0)
            return (__env_panic(env, ret));
        /*
         * We are about to free all the read locks for this transaction
         * below.  Some of those locks might be handle locks which
         * should not be freed, because they will be freed when the
         * handle is closed.  Check the events and preprocess any
         * trades now so that we don't release the locks below.
         */
        if ((ret = __txn_doevents(env, txn, TXN_ABORT, 1)) != 0)
            return (__env_panic(env, ret));

        /* Turn off timeouts. */
        if ((ret = __lock_set_timeout(env, txn->locker, 0, DB_SET_TXN_TIMEOUT)) != 0)
            return (__env_panic(env, ret));

        if ((ret = __lock_set_timeout(env, txn->locker, 0, DB_SET_LOCK_TIMEOUT)) != 0)
            return (__env_panic(env, ret));

        request.op = DB_LOCK_UPGRADE_WRITE;
        request.obj = NULL;
        if ((ret = __lock_vec(env, txn->locker, 0, &request, 1, NULL)) != 0)
            return (__env_panic(env, ret));
    }
undo:
#if defined(HAVE_DST)
#if DB_DST_BUG(4)
    /*
     * PLANTED BUG ABORTNOUNDO (DB_DST_INJECT_BUG=4): skip the abort's
     * undo pass, so the aborting txn's dirty page changes are left in
     * place (never rolled back) yet the txn still reports aborted.  The
     * aborted records then survive; test_sim_abort_atomic's "aborted
     * txns leave no trace" invariant fires.  Compiled out of every
     * normal build.
     */
    ret = 0;
#else
    if ((ret = __txn_undo(txn)) != 0)
        return (__env_panic(env, ret));
#endif
#else
    if ((ret = __txn_undo(txn)) != 0)
        return (__env_panic(env, ret));
#endif

    /*
     * Normally, we do not need to log aborts.  However, if we
     * are a distributed transaction (i.e., we have a prepare),
     * then we log the abort so we know that this transaction
     * was actually completed.
     */
done:
    if (DBENV_LOGGING(env) && td->status == TXN_PREPARED &&
        (ret = __txn_regop_log(env, txn, &td->last_lsn, LOG_FLAGS(txn), TXN_ABORT,
                               (int32_t)time(NULL), id, NULL)) != 0)
        return (__env_panic(env, ret));

    /* __txn_end always panics if it errors, so pass the return along. */
    return (__txn_end(txn, 0));
}

/*
 *	Interface routine to TXN->discard.
 */
static int __txn_discard(DB_TXN *txn, uint32_t flags __attribute__((unused)))
{
    DB_THREAD_INFO *ip;
    int rep_check, ret, t_ret;

    struct __env *env = txn->mgrp->env;
    rep_check = IS_ENV_REPLICATED(env) && txn->parent == NULL && txn_is_real(txn);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __txn_discard_int(txn);
    if (rep_check && (t_ret = __op_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;
    env_leave(env, ip);
    return ret;
}

/*
 *	Free the per-process resources associated with this txn handle.
 */
int __txn_discard_int(DB_TXN *txn)
{
    int ret;


    DB_TXNMGR *mgr = txn->mgrp;
    struct __env *env = mgr->env;

    /* Close registered cursors. */
    ret = __txn_close_cursors(txn);
    if (ret != 0)
        return ret;

    ret = __txn_isvalid(txn, TXN_OP_DISCARD);
    if (ret != 0)
        return ret;

    /* Should be no children. */
    DB_ASSERT(env, txn_kids_first(&txn->kids) == NULL);

    /* Free the space. */
    if ((mgr->mutex) != MUTEX_INVALID && mutex_lock(env, mgr->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    mgr->n_discards++;
    if (f_isset(txn->flags, TXN_MALLOC)) {
        txn_chain_remove(&mgr->txn_chain, txn);
    }
    if ((mgr->mutex) != MUTEX_INVALID && mutex_unlock(env, mgr->mutex) != 0)
        return DB_RUNRECOVERY;
    if (f_isset(txn->flags, TXN_MALLOC) && txn->xa_thr_status != TXN_XA_THREAD_ASSOCIATED)
        free(txn);

    return 0;
}

/*
 *	Flush the log so a future commit is guaranteed to succeed.
 */
int __txn_prepare(DB_TXN *txn, uint8_t *gid)
{
    struct db_dbt list_dbt, gid_dbt;
    struct db_lockreq request;
    DB_THREAD_INFO *ip;
    DB_TXN *kid;
    uint32_t lflags;
    int ret;

    struct __env *env = txn->mgrp->env;
    TXN_DETAIL *td = txn->td;
    DB_ASSERT(env, txn->xa_thr_status == TXN_XA_THREAD_NOTA || td->xa_ref == 1);
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Close registered cursors. */
    ret = __txn_close_cursors(txn);
    if (ret != 0)
        goto err;

    ret = __txn_isvalid(txn, TXN_OP_PREPARE);
    if (ret != 0)
        goto err;
    if (f_isset(txn->flags, TXN_DEADLOCK)) {
        ret = __db_txn_deadlock_err(env, txn);
        goto err;
    }

    /*
     * SSI: serializable snapshot isolation is not yet compatible with
     * two-phase commit.  The pivot check that can abort an SSI transaction
     * runs at commit time, but a prepared transaction must be guaranteed
     * committable -- upstream panics the environment if a prepared txn
     * cannot commit (see __txn_commit's err: path).  An SSI txn can still
     * acquire a second rw-conflict edge (becoming a pivot) after prepare
     * and before the commit decision, which would turn that panic into a
     * reachable, environment-wide crash for any XA user.  Until SSI's
     * conflict status is frozen at prepare time, refuse the combination.
     */
    if (f_isset(txn->flags, TXN_SNAPSHOT_SAFE)) {
        __db_errx(env, DB_STR("4575", "DB_TXN->prepare: DB_TXN_SERIALIZABLE (SSI) transactions "
                                      "cannot be prepared for two-phase commit"));
        ret = EINVAL;
        goto err;
    }

    /* Commit any unresolved children. */
    while ((kid = txn_kids_first(&txn->kids)) != NULL)
        if ((ret = __txn_commit(kid, DB_TXN_NOSYNC)) != 0)
            goto err;

    /* We must set the global transaction ID here.  */
    memcpy(td->gid, gid, DB_GID_SIZE);
    if ((ret = __txn_doevents(env, txn, TXN_PREPARE, 1)) != 0)
        goto err;
    memset(&request, 0, sizeof(request));
    if (env_locking_on(env)) {
        request.op = DB_LOCK_PUT_READ;
        if (!lsn_is_zero(td->last_lsn)) {
            memset(&list_dbt, 0, sizeof(list_dbt));
            request.obj = &list_dbt;
        }
        if ((ret = __lock_vec(env, txn->locker, 0, &request, 1, NULL)) != 0)
            goto err;
    }
    if (DBENV_LOGGING(env)) {
        memset(&gid_dbt, 0, sizeof(gid));
        gid_dbt.data = gid;
        gid_dbt.size = DB_GID_SIZE;
        lflags = DB_LOG_COMMIT | DB_FLUSH;
        if ((ret = __txn_prepare_log(env, txn, &td->last_lsn, lflags, TXN_PREPARE, &gid_dbt,
                                     &td->begin_lsn, request.obj)) != 0)
            __db_err(env, ret, DB_STR("4528", "DB_TXN->prepare: log_write failed"));

        if (request.obj != NULL && request.obj->data != NULL)
            free(request.obj->data);
        if (ret != 0)
            goto err;
    }

    if ((txn->mgrp->mutex) != MUTEX_INVALID && mutex_lock(env, txn->mgrp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    td->status = TXN_PREPARED;
    if ((txn->mgrp->mutex) != MUTEX_INVALID && mutex_unlock(env, txn->mgrp->mutex) != 0)
        return DB_RUNRECOVERY;
err:
    env_leave(env, ip);
    return ret;
}

/*
 *	Return the transaction ID.
 */
uint32_t __txn_id(DB_TXN *txn)
{
    return txn->txnid;
}

/*
 *	Get a descriptive string from a transaction.
 */
int __txn_get_name(DB_TXN *txn, const char **namep)
{
    *namep = txn->name;

    return 0;
}

/*
 *	Set a descriptive string for a transaction.
 */
int __txn_set_name(DB_TXN *txn, const char *name)
{
    DB_THREAD_INFO *ip;
    int ret;
    char *p;

    DB_TXNMGR *mgr = txn->mgrp;
    struct __env *env = mgr->env;
    TXN_DETAIL *td = txn->td;
    size_t len = strlen(name) + 1;

    ret = __os_realloc(env, len, &txn->name);
    if (ret != 0)
        return ret;
    memcpy(txn->name, name, len);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    TXN_SYSTEM_LOCK(env);
    if (td->name != INVALID_ROFF) {
        __env_alloc_free(&mgr->reginfo, R_ADDR(&mgr->reginfo, td->name));
        td->name = INVALID_ROFF;
    }
    ret = __env_alloc(&mgr->reginfo, len, &p);
    if (ret != 0) {
        TXN_SYSTEM_UNLOCK(env);
        __db_errx(env, DB_STR("4529", "Unable to allocate memory for transaction name"));

        free(txn->name);
        txn->name = NULL;

        env_leave(env, ip);
        return ret;
    }
    TXN_SYSTEM_UNLOCK(env);
    td->name = R_OFFSET(&mgr->reginfo, p);
    memcpy(p, name, len);

#ifndef NDEBUG
    /*
     * If DIAGNOSTIC is set, map the name into the log so users can track
     * operations through the log.
     */
    if (DBENV_LOGGING(env))
        (void)__log_printf(env, txn, "transaction %#lx named %s", (unsigned long)txn->txnid, name);
#endif

    env_leave(env, ip);
    return 0;
}

/*
 *	Get a transaction's priority level
 */
int __txn_get_priority(DB_TXN *txn, uint32_t *priorityp)
{
    if (txn->locker == NULL)
        return EINVAL;

    *priorityp = txn->locker->priority;
    return 0;
}

/*
 *	Assign a transaction a priority level
 */
int __txn_set_priority(DB_TXN *txn, uint32_t priority)
{
    if (txn->locker == NULL)
        return EINVAL;

    txn->locker->priority = priority;
    ((TXN_DETAIL *)txn->td)->priority = priority;

    return 0;
}

/*
 *	struct __env->set_txn_timeout.
 */
int __txn_set_timeout(DB_TXN *txn, db_timeout_t timeout, uint32_t op)
{
    DB_THREAD_INFO *ip;

    struct __env *env = txn->mgrp->env;

    if (op != DB_SET_TXN_TIMEOUT && op != DB_SET_LOCK_TIMEOUT)
        return (__db_ferr(env, "DB_TXN->set_timeout", 0));

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    int ret = __lock_set_timeout(env, txn->locker, timeout, op);
    env_leave(env, ip);
    return ret;
}

/*
 *	Return 0 if the DB_TXN is reasonable, otherwise panic.
 */
static int __txn_isvalid(const DB_TXN *txn, txnop_t op)
{

    DB_TXNMGR *mgr = txn->mgrp;
    struct __env *env = mgr->env;
    DB_TXNREGION *region = mgr->reginfo.primary;

    /* Check for recovery. */
    if (!f_isset(txn->flags, TXN_COMPENSATE) && f_isset(region->flags, TXN_IN_RECOVERY)) {
        __db_errx(env, DB_STR("4530", "operation not permitted during recovery"));
        goto err;
    }

    /* Check for live cursors. */
    if (txn->cursors != 0) {
        __db_errx(env, DB_STR("4531", "transaction has active cursors"));
        goto err;
    }

    /* Check transaction's state. */
    TXN_DETAIL *td = txn->td;

    /* Handle any operation specific checks. */
    switch (op) {
    case TXN_OP_DISCARD:
        /*
         * Since we're just tossing the per-process space; there are
         * a lot of problems with the transaction that we can tolerate.
         */

        /* Transaction is already been reused. */
        if (txn->txnid != td->txnid)
            return 0;

        /*
         * What we've got had better be either a prepared or
         * restored transaction.
         */
        if (td->status != TXN_PREPARED && !f_isset(td->flags, TXN_DTL_RESTORED)) {
            __db_errx(env, DB_STR("4532", "not a restored transaction"));
            return (__env_panic(env, EINVAL));
        }

        return 0;
    case TXN_OP_PREPARE:
        if (txn->parent != NULL) {
            /*
             * This is not fatal, because you could imagine an
             * application that simply prepares everybody because
             * it doesn't distinguish between children and parents.
             * I'm not arguing this is good, but I could imagine
             * someone doing it.
             */
            __db_errx(env, DB_STR("4533", "Prepare disallowed on child transactions"));
            return EINVAL;
        }
        break;
    case TXN_OP_ABORT:
    case TXN_OP_COMMIT:
    default:
        break;
    }

    switch (td->status) {
    case TXN_PREPARED:
        if (op == TXN_OP_PREPARE) {
            __db_errx(env, DB_STR("4534", "transaction already prepared"));
            /*
             * Txn_prepare doesn't blow away the user handle, so
             * in this case, give the user the opportunity to
             * abort or commit.
             */
            return EINVAL;
        }
        break;
    case TXN_RUNNING:
    case TXN_NEED_ABORT:
        break;
    case TXN_ABORTED:
    case TXN_COMMITTED:
    default:
        __db_errx(env, DB_STR_A("4535", "transaction already %s", "%s"),
                  td->status == TXN_COMMITTED ? DB_STR_P("committed") : DB_STR_P("aborted"));
        goto err;
    }

    return 0;

err: /*
     * If there's a serious problem with the transaction, panic.  TXN
     * handles are dead by definition when we return, and if you use
     * a cursor you forgot to close, we have no idea what will happen.
     */
    return (__env_panic(env, EINVAL));
}

/*
 *	Internal transaction end routine.
 */
static int __txn_end(DB_TXN *txn, int is_commit)
{
    struct db_lockreq request;
    DB_TXNLOGREC *lr;
    TXN_DETAIL *ptd, *td;
    db_mutex_t mvcc_mtx;
    int do_closefiles, ret;

    DB_TXNMGR *mgr = txn->mgrp;
    struct __env *env = mgr->env;
    DB_TXNREGION *region = mgr->reginfo.primary;
    do_closefiles = 0;

    /* Process commit events. */
    if ((ret = __txn_doevents(env, txn, is_commit ? TXN_COMMIT : TXN_ABORT, 0)) != 0)
        return (__env_panic(env, ret));

    /* End the transaction. */
    td = txn->td;
    if (td->nlog_dbs != 0 && (ret = __txn_dref_fname(env, txn)) != 0 && ret != EIO)
        return (__env_panic(env, ret));

    if (td->mvcc_ref != 0 && lsn_is_max(td->visible_lsn)) {
        /*
         * Some pages were dirtied but nothing was logged.  This can
         * happen easily if we are aborting, but there are also cases
         * in the compact code where pages are dirtied unconditionally
         * and then we find out that there is no work to do.
         *
         * We need to make sure that the versions become visible to
         * future transactions.  We need to set visible_lsn before
         * setting td->status to ensure safe reads of visible_lsn in
         * __memp_fget.
         */
        if ((ret = __log_current_lsn_int(env, &td->visible_lsn, NULL, NULL)) != 0)
            return (__env_panic(env, ret));
    }

    /*
     * Release the locks.
     *
     * __txn_end cannot return an simple error, we MUST return
     * success/failure from commit or abort, ignoring any internal
     * errors.  So, we panic if something goes wrong.  We can't
     * deadlock here because we're not acquiring any new locks,
     * so DB_LOCK_DEADLOCK is just as fatal as any other error.
     */
    if (env_locking_on(env)) {
        /* Allocate a locker for this restored txn if necessary. */
        if (txn->locker == NULL &&
            (ret = __lock_getlocker(env->env_lk_handle, txn->txnid, 1, &txn->locker)) != 0)
            return (__env_panic(env, ret));
        /*
         * SSI: handle this txn's SIREAD markers before normal lock
         * release -- persist them on commit, drop them on abort.
         */
        if (f_isset(txn->flags, TXN_SNAPSHOT_SAFE) &&
            (ret = __lock_sicommit(env, txn->locker, is_commit)) != 0)
            return (__env_panic(env, ret));
        request.op = txn->parent == NULL || is_commit == 0 ? DB_LOCK_PUT_ALL : DB_LOCK_INHERIT;
        request.obj = NULL;
        if ((ret = __lock_vec(env, txn->locker, 0, &request, 1, NULL)) != 0)
            return (__env_panic(env, ret));
    }

    /*
     * Free the locker BEFORE the transaction detail (td): __lock_freelocker
     * reads td->si_ref (via the locker's td_off) to decide whether committed
     * SIREAD markers still reference the locker.  The detail is freed below
     * under TXN_SYSTEM_LOCK, so the locker must be released here, while td is
     * still alive -- otherwise __lock_freelocker_int dereferences a freed td
     * (a use-after-free on the OOM/abort cleanup path).  The locker lives in
     * its own lock domain (LOCK_LOCKERS), independent of TXN_SYSTEM_LOCK, so
     * releasing it here does not change lock ordering.
     */
    if (env_locking_on(env) && (ret = __lock_freelocker(env->env_lk_handle, txn->locker)) != 0)
        return (__env_panic(env, ret));

    TXN_SYSTEM_LOCK(env);
    td->status = is_commit ? TXN_COMMITTED : TXN_ABORTED;
    SH_TAILQ_REMOVE(&region->active_txn, td, links, __txn_detail);
    region->curtxns--;
    if (f_isset(td->flags, TXN_DTL_RESTORED)) {
        region->stat.st_nrestores--;
        do_closefiles = region->stat.st_nrestores == 0;
    }

    if (td->name != INVALID_ROFF) {
        __env_alloc_free(&mgr->reginfo, R_ADDR(&mgr->reginfo, td->name));
        td->name = INVALID_ROFF;
    }
    if (td->nlog_slots != TXN_NSLOTS)
        __env_alloc_free(&mgr->reginfo, R_ADDR(&mgr->reginfo, td->log_dbs));

    if (txn->parent != NULL) {
        ptd = txn->parent->td;
        SH_TAILQ_REMOVE(&ptd->kids, td, klinks, __txn_detail);
    } else if ((mvcc_mtx = td->mvcc_mtx) != MUTEX_INVALID) {
        if ((mvcc_mtx) != MUTEX_INVALID && mutex_lock(env, mvcc_mtx, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        if (td->mvcc_ref != 0) {
            SH_TAILQ_INSERT_HEAD(&region->mvcc_txn, td, links, __txn_detail);

            /*
             * The transaction has been added to the list of
             * committed snapshot transactions with active pages.
             * It needs to be freed when the last page is evicted.
             */
            f_set(&td->flags, TXN_DTL_SNAPSHOT);
#ifdef HAVE_STATISTICS
            STAT_INC(env, txn, nsnapshot, region->stat.st_nsnapshot, txn->txnid);
            if (region->stat.st_nsnapshot > region->stat.st_maxnsnapshot)
                STAT_SET(env, txn, maxnsnapshot, region->stat.st_maxnsnapshot,
                         region->stat.st_nsnapshot, txn->txnid);
#endif
            td = NULL;
        }
        if ((mvcc_mtx) != MUTEX_INVALID && mutex_unlock(env, mvcc_mtx) != 0)
            return DB_RUNRECOVERY;
        if (td != NULL) {
            /*
             * RFC 0015 S4: this committed writer kept no surviving
             * versions (mvcc_ref == 0), so its mutex is unreferenced.
             * Retain it in the region cache for the next writer
             * instead of __mutex_free (which, with the matching
             * __mutex_alloc on the next first dirty fget, takes the
             * global mutex region latch twice per writer txn -- plus
             * FreeBSD pshared_gc on the destroy).  We hold
             * TXN_SYSTEM_LOCK, as __txn_mvcc_mtx_free requires.
             */
            ret = __txn_mvcc_mtx_free(env, region, &td->mvcc_mtx);
            if (ret != 0)
                return (__env_panic(env, ret));
        }
    }

    if (td != NULL) {
        if (atomic_read(&td->si_ref) == 0) {
            /*
             * S5: return the detail to the region free list for
             * __txn_begin_int to pop, instead of coalescing it back
             * into the allocator (__env_alloc_free walks the address
             * queue).  Both ends run under TXN_SYSTEM_LOCK, which we
             * hold.  Only the common, non-SSI path recycles; the SSI
             * parking path below is unchanged.  The name/log_dbs
             * sub-allocations were already freed above; only the
             * fixed-size detail struct is recycled.
             */
            if (f_isset(region->flags, TXN_REGION_FREELIST))
                SH_TAILQ_INSERT_HEAD(&region->free_txn, td, links, __txn_detail);
            else
                __env_alloc_free(&mgr->reginfo, td);
        } else {
            /*
             * SSI: a committed snapshot-safe reader whose SIREAD
             * markers still reference this detail cannot be freed yet
             * (a marker's LOCK_OWNER dereferences it).  Keep it on the
             * mvcc_txn reclaim list, flagged TXN_DTL_SNAPSHOT, so the
             * marker GC (__lock_sicleanup) frees it when the last
             * marker goes -- rather than orphaning it off every list
             * (a leak) or freeing it early (a use-after-free).
             */
            SH_TAILQ_INSERT_HEAD(&region->mvcc_txn, td, links, __txn_detail);
            f_set(&td->flags, TXN_DTL_SNAPSHOT);
#ifdef HAVE_STATISTICS
            /*
             * st_nsnapshot counts details parked on mvcc_txn, so it
             * must be incremented here too -- this is the second of
             * the two park sites (the mvcc_ref one above is the
             * first), and BOTH reap paths (__txn_reap_si_details,
             * __txn_remove_buffer) decrement it unconditionally.
             * Without this increment every committed SSI reader
             * decremented a count it never contributed to, and
             * st_nsnapshot underflowed past zero and wrapped (it is
             * uint32_t), which made the one statistic an operator
             * would alarm on for issues #137/#138 read ~4.29e9.
             */
            STAT_INC(env, txn, nsnapshot, region->stat.st_nsnapshot, txn->txnid);
            if (region->stat.st_nsnapshot > region->stat.st_maxnsnapshot)
                STAT_SET(env, txn, maxnsnapshot, region->stat.st_maxnsnapshot,
                         region->stat.st_nsnapshot, txn->txnid);
#endif
        }
    }

#ifdef HAVE_STATISTICS
    if (is_commit)
        STAT_INC(env, txn, ncommits, region->stat.st_ncommits, txn->txnid);
    else
        STAT_INC(env, txn, naborts, region->stat.st_naborts, txn->txnid);
    STAT_DEC(env, txn, nactive, region->stat.st_nactive, txn->txnid);
#endif

    /* Increment bulk transaction counter while holding transaction lock. */
    if (f_isset(txn->flags, TXN_BULK))
        ((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->n_bulk_txn--;

    TXN_SYSTEM_UNLOCK(env);

    if (txn->parent != NULL)
        txn_kids_remove(&txn->parent->kids, txn);

    /* Free the space. */
    while ((lr = txn_logs_first(txn)) != NULL) {
        txn_logs_remove_head(txn);
        free(lr);
    }
    if (txn->name != NULL) {
        free(txn->name);
        txn->name = NULL;
    }

    /*
     * Free the transaction structure if we allocated it and if we are
     * not in an XA transaction that will be freed when we exit the XA
     * wrapper routines.
     */
    if (f_isset(txn->flags, TXN_MALLOC) && txn->xa_thr_status != TXN_XA_THREAD_ASSOCIATED) {
        if ((mgr->mutex) != MUTEX_INVALID && mutex_lock(env, mgr->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        txn_chain_remove(&mgr->txn_chain, txn);
        if ((mgr->mutex) != MUTEX_INVALID && mutex_unlock(env, mgr->mutex) != 0)
            return DB_RUNRECOVERY;

        free(txn);
    }

    if (do_closefiles) {
        /*
         * Otherwise, we have resolved the last outstanding prepared
         * txn and need to invalidate the fileids that were left
         * open for those txns and then close them.
         */
        (void)__dbreg_invalidate_files(env, 1);
        (void)__dbreg_close_files(env, 1);
        if (IS_REP_MASTER(env))
            f_clear(&(env->env_rep_handle)->flags, DBREP_OPENFILES);
        f_clear(&(env->env_lg_handle)->flags, DBLOG_OPENFILES);
        mgr->n_discards = 0;
        (void)__txn_checkpoint(env, 0, 0, DB_CKP_INTERNAL | DB_FORCE);
    }

    return 0;
}

static int __txn_dispatch_undo(struct __env *env, DB_TXN *txn, struct db_dbt *rdbt, struct db_lsn *key_lsn,
    DB_TXNHEAD *txnlist)
{

    txnlist->td = txn->td;
    int ret = __db_dispatch(env, &env->env_recover_dtab, rdbt, key_lsn, DB_TXN_ABORT, txnlist);
    if (ret == DB_SURPRISE_KID) {
        f_set(&txn->flags, TXN_CHILDCOMMIT);
        ret = 0;
    }
    if (ret == 0 && f_isset(txn->flags, TXN_CHILDCOMMIT) && lsn_is_zero(*key_lsn))
        ret = __db_txnlist_lsnget(env, txnlist, key_lsn, 0);

    return ret;
}

/*
 *	Undo the transaction with id txnid.
 */
static int __txn_undo(DB_TXN *txn)
{
    struct db_dbt rdbt;
    struct db_lsn key_lsn;
    DB_TXN *ptxn;
    DB_TXNLOGREC *lr;
    int ret, t_ret;

    DB_TXNMGR *mgr = txn->mgrp;
    struct __env *env = mgr->env;
    struct db_log_cursor *logc = NULL;
    DB_TXNHEAD *txnlist = NULL;
    ret = 0;

    if (!env_logging_on(env))
        return 0;

    /*
     * This is the simplest way to code this, but if the mallocs during
     * recovery turn out to be a performance issue, we can do the
     * allocation here and use DB_DBT_USERMEM.
     */
    memset(&rdbt, 0, sizeof(rdbt));

    /*
     * Allocate a txnlist for children and aborted page allocs.
     * We need to associate the list with the maximal parent
     * so that aborted pages are recovered when that transaction
     * is committed or aborted.
     */
    for (ptxn = txn->parent; ptxn != NULL && ptxn->parent != NULL;)
        ptxn = ptxn->parent;

    if (ptxn != NULL && ptxn->txn_list != NULL)
        txnlist = ptxn->txn_list;
    else if (txn->txn_list != NULL)
        txnlist = txn->txn_list;
    else if ((ret = __db_txnlist_init(env, txn->thread_info, 0, 0, NULL, &txnlist)) != 0)
        return ret;
    else if (ptxn != NULL)
        ptxn->txn_list = txnlist;

    /*
     * Take log records from the linked list stored in the transaction,
     * then from the log.
     */
    for (lr = txn_logs_first(txn); lr != NULL;
         lr = txn_logs_next(lr)) {
        rdbt.data = lr->data;
        rdbt.size = 0;
        lsn_set_not_logged(&key_lsn);
        ret = __txn_dispatch_undo(env, txn, &rdbt, &key_lsn, txnlist);
        if (ret != 0) {
            __db_err(env, ret, DB_STR("4536", "DB_TXN->abort: in-memory log undo failed"));
            goto err;
        }
    }

    key_lsn = ((TXN_DETAIL *)txn->td)->last_lsn;

    if (!lsn_is_zero(key_lsn) && (ret = __log_cursor(env, &logc)) != 0)
        goto err;

    while (!lsn_is_zero(key_lsn)) {
        /*
         * The dispatch routine returns the lsn of the record
         * before the current one in the key_lsn argument.
         */
        if ((ret = __logc_get(logc, &key_lsn, &rdbt, DB_SET)) == 0) {
            ret = __txn_dispatch_undo(env, txn, &rdbt, &key_lsn, txnlist);
        }

        if (ret != 0) {
            __db_err(env, ret,
                     DB_STR_A("4537", "DB_TXN->abort: log undo failed for LSN: %lu %lu", "%lu %lu"),
                     (unsigned long)key_lsn.file, (unsigned long)key_lsn.offset);
            goto err;
        }
    }

err:
    if (logc != NULL && (t_ret = __logc_close(logc)) != 0 && ret == 0)
        ret = t_ret;

    if (ptxn == NULL && txnlist != NULL)
        __db_txnlist_end(env, txnlist);
    return ret;
}

/*
 *	Return if this transaction has any active children.
 */
int __txn_activekids(struct __env *env, uint32_t rectype, DB_TXN *txn)
{
    /*
     * On a child commit, we know that there are children (i.e., the
     * committing child at the least.  In that case, skip this check.
     */
    if (f_isset(txn->flags, TXN_COMPENSATE) || rectype == DB___txn_child)
        return 0;

    if (txn_kids_first(&txn->kids) != NULL) {
        __db_errx(env, DB_STR("4538", "Child transaction is active"));
        return EPERM;
    }
    return 0;
}

/*
 *	Force an abort record into the log if the commit record
 *	failed to get to disk.
 */
int __txn_force_abort(struct __env *env, uint8_t *buffer)
{
    HDR hdr, *hdrp;
    uint32_t offset, opcode, sum_len;
    uint8_t *bp, *key;
    int ret;

    DB_CIPHER *db_cipher = env->env_crypto_handle;

    /*
     * This routine depends on the layout of HDR and the __txn_regop
     * record in txn.src.  We are passed the beginning of the commit
     * record in the log buffer and overwrite the commit with an abort
     * and recalculate the checksum.
     */
    size_t hdrsize = env_crypto_on(env) ? HDR_CRYPTO_SZ : HDR_NORMAL_SZ;

    hdrp = (HDR *)buffer;
    memcpy(&hdr.prev, buffer + SSZ(HDR, prev), sizeof(hdr.prev));
    memcpy(&hdr.len, buffer + SSZ(HDR, len), sizeof(hdr.len));
    if (LOG_SWAPPED(env))
        __log_hdrswap(&hdr, env_crypto_on(env));
    size_t rec_len = hdr.len - hdrsize;

    offset = sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn);
    if (env_crypto_on(env)) {
        key = db_cipher->mac_key;
        sum_len = DB_MAC_KEY;
        ret = db_cipher->decrypt(env, db_cipher->data, &hdrp->iv[0], buffer + hdrsize,
                                      rec_len);
        if (ret != 0)
            return (__env_panic(env, ret));
    } else {
        key = NULL;
        sum_len = sizeof(uint32_t);
    }
    bp = buffer + hdrsize + offset;
    opcode = TXN_ABORT;
    LOGCOPY_32(env, bp, &opcode);

    if (env_crypto_on(env) && (ret = db_cipher->encrypt(env, db_cipher->data, &hdrp->iv[0],
                                                    buffer + hdrsize, rec_len)) != 0)
        return (__env_panic(env, ret));

#ifdef HAVE_LOG_CHECKSUM
    __db_chksum(&hdr, buffer + hdrsize, rec_len, key, NULL);
    if (LOG_SWAPPED(env))
        __log_hdrswap(&hdr, env_crypto_on(env));
    memcpy(buffer + SSZA(HDR, chksum), hdr.chksum, sum_len);
#endif

    return 0;
}

/*
 *	Before we can close an environment, we need to check if we were in the
 *	middle of taking care of restored transactions.  If so, close the files
 *	we opened.
 */
int __txn_preclose(struct __env *env)
{
    int do_closefiles, ret;

    DB_TXNMGR *mgr = env->env_tx_handle;
    DB_TXNREGION *region = mgr->reginfo.primary;
    do_closefiles = 0;

    TXN_SYSTEM_LOCK(env);
    if (region != NULL && region->stat.st_nrestores <= mgr->n_discards && mgr->n_discards != 0)
        do_closefiles = 1;
    TXN_SYSTEM_UNLOCK(env);

    if (do_closefiles) {
        /*
         * Set the DBLOG_RECOVER flag while closing these files so they
         * do not create additional log records that will confuse future
         * recoveries.
         */
        f_set(&(env->env_lg_handle)->flags, DBLOG_RECOVER);
        ret = __dbreg_close_files(env, 0);
        f_clear(&(env->env_lg_handle)->flags, DBLOG_RECOVER);
    } else
        ret = 0;

    return ret;
}

/*
 *	Reset the last txnid to its minimum value, and log the reset.
 */
int __txn_reset(struct __env *env)
{
    struct db_lsn scrap;

    DB_TXNREGION *region = env->env_tx_handle->reginfo.primary;
    region->last_txnid = TXN_MINIMUM;

    DB_ASSERT(env, env_logging_on(env));
    return (__txn_recycle_log(env, NULL, &scrap, 0, TXN_MINIMUM, TXN_MAXIMUM));
}

/*
 * txn_set_txn_lsnp --
 *	Set the pointer to the begin_lsn field if that field is zero.
 *	Set the pointer to the last_lsn field.
 */
static void __txn_set_txn_lsnp(DB_TXN *txn, struct db_lsn **blsnp, struct db_lsn **llsnp)
{

    TXN_DETAIL *td = txn->td;
    *llsnp = &td->last_lsn;

    while (txn->parent != NULL)
        txn = txn->parent;

    td = txn->td;
    if (lsn_is_zero(td->begin_lsn))
        *blsnp = &td->begin_lsn;
}

int __txn_applied_pp(DB_ENV *dbenv, struct db_txn_token *token, db_timeout_t timeout, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    DB_COMMIT_INFO commit_info;

    struct __env *env = dbenv->env;

    if (flags != 0)
        return (__db_ferr(env, "DB_ENV->txn_applied", 0));

    /* Unmarshal the token from its stored form. */
    uint8_t *bp = token->buf;
    DB_NTOHL_COPYIN(env, commit_info.version, bp);
    DB_ASSERT(env, commit_info.version == REP_COMMIT_TOKEN_FMT_VERSION);
    DB_NTOHL_COPYIN(env, commit_info.gen, bp);
    DB_NTOHL_COPYIN(env, commit_info.envid, bp);
    DB_NTOHL_COPYIN(env, commit_info.lsn.file, bp);
    DB_NTOHL_COPYIN(env, commit_info.lsn.offset, bp);

    /*
     * Check for a token representing a transaction that committed without
     * any log records having been written.  Ideally an application should
     * be smart enough to avoid trying to use a token from such an "empty"
     * transaction.  But in some cases it might be difficult for them to
     * keep track, so we don't really forbid it.
     */
    if (lsn_is_zero(commit_info.lsn))
        return DB_KEYEMPTY;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->txn_applied", DB_INIT_LOG);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    int ret = __txn_applied(env, ip, &commit_info, timeout);
    env_leave(env, ip);
    return ret;
}

static int __txn_applied(struct __env *env, DB_THREAD_INFO *ip, DB_COMMIT_INFO *commit_info,
    db_timeout_t timeout)
{

    /*
     * The lockout protection scope between __op_handle_enter and
     * __env_db_rep_exit is handled within __rep_txn_applied, and is not
     * needed here since the rest of this function only runs in a
     * non-replication env.
     */
    if (env_rep_on(env))
        return (__rep_txn_applied(env, ip, commit_info, timeout));

    if (commit_info->gen != 0) {
        __db_errx(env, DB_STR("4539", "replication commit token in non-replication env"));
        return EINVAL;
    }

    LOG *lp = env->env_lg_handle->reginfo.primary;
    LOG_SYSTEM_LOCK(env);
    struct db_lsn lsn = lp->lsn;
    LOG_SYSTEM_UNLOCK(env);

    REGENV *renv = env->env_reginfo->primary;

    if (renv->envid == commit_info->envid && log_compare(&commit_info->lsn, &lsn) <= 0)
        return 0;
    return DB_NOTFOUND;
}
