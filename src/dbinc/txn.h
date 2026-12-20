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

#ifndef _DB_TXN_H_
#define _DB_TXN_H_

#include "dbinc/db_lsn.h"

#include "dbinc/xa.h"

#if defined(__cplusplus)
extern "C" {
#endif

/* Operation parameters to the delayed commit processing code. */
typedef enum {
    TXN_CLOSE,  /* Close a struct db handle whose close had failed. */
    TXN_REMOVE, /* Remove a file. */
    TXN_TRADE,  /* Trade lockers. */
    TXN_TRADED, /* Already traded; downgrade lock. */
    TXN_XTRADE  /* Trade lockers on exclusive db handle. */
} TXN_EVENT_T;

struct __db_txnregion;
typedef struct __db_txnregion DB_TXNREGION;
struct __db_txn_stat_int;
typedef struct __db_txn_stat_int DB_TXN_STAT_INT;
struct __txn_logrec;
typedef struct __txn_logrec DB_TXNLOGREC;

/*
 * !!!
 * TXN_MINIMUM = (DB_LOCK_MAXID + 1) but this makes compilers complain.
 */
#define TXN_MINIMUM 0x80000000
#define TXN_MAXIMUM 0xffffffff /* Maximum number of txn ids. */
#define TXN_INVALID 0          /* Invalid transaction ID. */

#define DEF_MAX_TXNS 100 /* Default max transactions. */
#define TXN_NSLOTS 4     /* Initial slots to hold struct db refs */

#define TXN_PRIORITY_DEFAULT DB_LOCK_DEFPRIORITY

/*
 * This structure must contain the same fields as the db_txn_stat struct
 * except for any pointer fields that are filled in only when the struct is
 * being populated for output through the API.
 */
DB_ALIGN8 struct __db_txn_stat_int { /* SHARED */
    uint32_t st_nrestores;           /* number of restored transactions
                       after recovery. */
#ifndef __TEST_DB_NO_STATISTICS
    struct db_lsn st_last_ckp;         /* lsn of the last checkpoint */
    time_t st_time_ckp;         /* time of last checkpoint */
    uint32_t st_last_txnid;     /* last transaction id given out */
    uint32_t st_inittxns;       /* initial txns allocated */
    uint32_t st_maxtxns;        /* maximum txns possible */
    uintmax_t st_naborts;       /* number of aborted transactions */
    uintmax_t st_nbegins;       /* number of begun transactions */
    uintmax_t st_ncommits;      /* number of committed transactions */
    uint32_t st_nactive;        /* number of active transactions */
    uint32_t st_nsnapshot;      /* number of snapshot transactions */
    uint32_t st_maxnactive;     /* maximum active transactions */
    uint32_t st_maxnsnapshot;   /* maximum snapshot transactions */
    uintmax_t st_region_wait;   /* Region lock granted after wait. */
    uintmax_t st_region_nowait; /* Region lock granted without wait. */
    roff_t st_regsize;          /* Region size. */
#endif
};

/*
 * Internal data maintained in shared memory for each transaction.
 */
typedef struct __txn_detail {
    uint32_t txnid;    /* current transaction id
                       used to link free list also */
    pid_t pid;         /* Process owning txn */
    db_threadid_t tid; /* Thread owning txn */

    struct db_lsn last_lsn;  /* Last LSN written for this txn. */
    struct db_lsn begin_lsn; /* LSN of begin record. */
    roff_t parent;    /* Offset of transaction's parent. */
    roff_t name;      /* Offset of txn name. */

    uint32_t nlog_dbs;   /* Number of databases used. */
    uint32_t nlog_slots; /* Number of allocated slots. */
    roff_t log_dbs;      /* Databases used. */

    struct db_lsn read_lsn;     /* Read LSN for MVCC. */
    struct db_lsn visible_lsn;  /* LSN at which this transaction's
                       changes are visible. */
    db_mutex_t mvcc_mtx; /* Version mutex. */
    uint32_t mvcc_ref;   /* Number of buffers created by this
                       transaction still in cache.  */
    _Atomic int si_ref;  /* SSI: outstanding SIREAD markers that
                       reference this detail (keeps it alive
                       past commit, parallels mvcc_ref).
                       Atomic: inc/dec occur under different
                       lock-manager partition mutexes. */

    uint32_t priority; /* Deadlock resolution priority. */

    SH_TAILQ_HEAD(__tdkids) kids; /* Linked list of child txn detail. */
    SH_TAILQ_ENTRY klinks;

    /* TXN_{ABORTED, COMMITTED PREPARED, RUNNING} */
    uint32_t status; /* status of the transaction */

#define TXN_DTL_COLLECTED 0x01 /* collected during txn_recover */
#define TXN_DTL_RESTORED 0x02  /* prepared txn restored */
#define TXN_DTL_INMEMORY 0x04  /* uses in memory logs */
#define TXN_DTL_SNAPSHOT 0x08  /* On the list of snapshot txns. */
#define TXN_DTL_NOWAIT 0x10    /* Don't block on locks. */
#define TXN_DTL_WCONF 0x20     /* SSI: write end of an rw-conflict. */
#define TXN_DTL_RCONF 0x40     /* SSI: read end of an rw-conflict. */
#define TXN_DTL_SICHECKED 0x80 /* SSI: past its commit pivot check. */
    uint32_t flags;

    SH_TAILQ_ENTRY links; /* active/free/snapshot list */

    uint32_t xa_ref; /* XA: reference count; number
                       of DB_TXNs reffing this struct */
    /* TXN_XA_{ACTIVE, DEADLOCKED, IDLE, PREPARED, ROLLEDBACK} */
    uint32_t xa_br_status;     /* status of XA branch */
    uint8_t gid[DB_GID_SIZE]; /* global transaction id */
    uint32_t bqual;            /* bqual_length from XID */
    uint32_t gtrid;            /* gtrid_length from XID */
    int32_t format;            /* XA format */
    roff_t slots[TXN_NSLOTS];  /* Initial struct db slot allocation. */
} TXN_DETAIL;

/*
 * TXN_SI_PAST_CHECK --
 *	SSI: TRUE when this transaction will not consult its own pivot flags
 *	again, so a writer forming an rw-conflict edge into it now cannot defer
 *	the conflict to it and must resolve the edge itself.  That is the case
 *	once the transaction has committed and, crucially, also while it is
 *	inside DB_TXN->commit past its one and only pivot check: __txn_commit
 *	publishes TXN_DTL_SICHECKED under TXN_SYSTEM_LOCK, atomically with that
 *	check.
 *
 *	Without the flag the whole span from the pivot check to __txn_end's
 *	status store still reads TXN_RUNNING, so a writer deferred to a check
 *	that had already happened and both transactions committed a write skew
 *	(issue #136).  An aborted transaction is deliberately NOT "past check":
 *	its reads never committed, so an edge into it is not a conflict at all
 *	-- hence the status test rather than testing TXN_DTL_SICHECKED alone,
 *	which survives on the detail if the commit fails after publishing it.
 *	In that narrow error window (commit published the flag, then failed and
 *	his on its way to TXN_ABORTED) a writer may abort itself needlessly.
 *	That errs safe -- a spurious DB_SNAPSHOT_UNSAFE, never a missed one --
 *	and only on a path where the peer is already failing.
 *
 *	Callers hold TXN_SYSTEM_LOCK, which is where every writer of the pivot
 *	flags and of TXN_DTL_SICHECKED serializes.
 */
#define TXN_SI_PAST_CHECK(td)                                                                      \
    ((td)->status == TXN_COMMITTED ||                                                              \
     ((td)->status == TXN_RUNNING && f_isset((td)->flags, TXN_DTL_SICHECKED)))

/*
 * DB_TXNMGR --
 *	The transaction manager encapsulates the transaction system.
 */
struct __db_txnmgr {
    /*
     * These fields need to be protected for multi-threaded support.
     *
     * Lock list of active transactions (including the content of each
     * TXN_DETAIL structure on the list).
     */
    db_mutex_t mutex;
    /* List of active transactions. */
    struct _chain {
        struct __db_txn *tqh_first;
        struct __db_txn **tqh_last;
    } txn_chain;

    uint32_t n_discards; /* Number of txns discarded. */

    /* These fields are never updated after creation, so not protected. */
    struct __env *env;        /* Environment. */
    REGINFO reginfo; /* Region information. */
};

/*
 * NOTE ON THE ENVIRONMENT BUILD SIGNATURE
 *
 * src/env/env_sig.c hashes sizeof(struct __db_txnmgr) into the environment build
 * signature, and src/env/env_region.c refuses to ATTACH an existing environment
 * whose stored signature differs:
 *
 *	"BDB1539 Build signature doesn't match environment" -> DB_VERSION_MISMATCH
 *
 * So changing this struct's size makes every previously-created environment
 * unattachable, and abidiff CANNOT see it: this struct is not part of the public
 * ABI, so sizeof(struct db / DBC / DB_ENV / DB_TXN) do not move and the CI ABI gate
 * stays green.  Adding a field here is a THREE-gate question -- public ABI,
 * region layout (majver/minver), and this signature.
 *
 * There is deliberately NO compile-time size assertion here, unlike
 * struct __db_mpool in mp.h.  Two forms were tried and both were wrong:
 *   - "18 * sizeof(void *)" is true only on LP64.  This struct embeds REGINFO by
 *     value and has fixed-width members, so it is not a clean pointer multiple;
 *     that broke the 32-bit and Windows builds.  (mp.h gets away with the
 *     pointer-unit form only because struct __db_mpool's members happen to all be
 *     pointer-width -- correct by luck of composition, not by design.)
 *   - A sum of member sizeofs is worse still: naming TAILQ_HEAD(tag, __db_txn)
 *     inside sizeof declares a NEW struct tag instead of referring to the
 *     member's type, silently yielding a different size.
 *   - A literal byte count cannot be portable either, because db_mutex_t is
 *     size_t or uintptr_t depending on mutex support (db.h), so the size
 *     legitimately differs between platforms with the same word size.
 *
 * The signature is instead verified where it can be checked meaningfully: the
 * "region signature" CI gate compares dist/env_sig_print.sh across the merge
 * base, on one platform, where a like-for-like comparison is possible.  If you
 * change this struct, expect that gate to fail and say so explicitly in the
 * commit.
 */

/* Macros to lock/unlock the transaction region as a whole. */
#define TXN_SYSTEM_LOCK(env)                                                                       \
    do { if ((((DB_TXNREGION *)(env)->env_tx_handle->reginfo.primary)->mtx_region) != MUTEX_INVALID && mutex_lock(env, ((DB_TXNREGION *)(env)->env_tx_handle->reginfo.primary)->mtx_region, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0)
#define TXN_SYSTEM_UNLOCK(env)                                                                     \
    do { if ((((DB_TXNREGION *)(env)->env_tx_handle->reginfo.primary)->mtx_region) != MUTEX_INVALID && mutex_unlock(env, ((DB_TXNREGION *)(env)->env_tx_handle->reginfo.primary)->mtx_region) != 0) return DB_RUNRECOVERY; } while (0)

/*
 * DB_TXNREGION --
 *	The primary transaction data structure in the shared memory region.
 */
struct __db_txnregion {    /* SHARED */
    db_mutex_t mtx_region; /* Region mutex. */

    uint32_t inittxns;   /* initial number of active TXNs */
    uint32_t curtxns;    /* current number of active TXNs */
    uint32_t maxtxns;    /* maximum number of active TXNs */
    uint32_t last_txnid; /* last transaction id given out */
    uint32_t cur_maxid;  /* current max unused id. */

    db_mutex_t mtx_ckp; /* Single thread checkpoints. */
    struct db_lsn last_ckp;    /* lsn of the last checkpoint */
    time_t time_ckp;    /* time of last checkpoint */

    DB_TXN_STAT_INT stat; /* Statistics for txns. */

    uint32_t n_bulk_txn;  /* Num. bulk txns in progress. */
    uint32_t n_hotbackup; /* Num. of outstanding backup notices.*/

#define TXN_IN_RECOVERY 0x01 /* environment is being recovered */
#define TXN_REGION_FREELIST                                                                        \
    0x02 /* S5: recycle TXN_DETAILs via free_txn
                     * instead of __env_alloc/_free on every
                     * begin/end.  Latched by DB_TXN_FREELIST
                     * at region create, recorded here so all
                     * attaching processes agree. */
#define TXN_REGION_LATCHSPLIT                                                                      \
    0x04 /* M1: mtx_region is a dedicated txn
                     * latch, NOT aliased to mtx_regenv.
                     * Latched by DB_TXN_LATCH_SPLIT at
                     * region create (see txn_region.c). */
    uint32_t flags;
    /*
     * RFC 0015 S4: a bounded LIFO cache of initialised MTX_TXN_MVCC
     * mutexes retained from committed MVCC-writer details, so the next
     * writer reuses one instead of taking the mutex region latch for an
     * alloc + a free per writer txn (the P13 shape for the MVCC mutex).
     * free_mvcc_mtx points at an array of region->maxtxns db_mutex_t;
     * free_mvcc_n is how many are currently stashed.  A pure cache: a
     * full stack frees normally, an empty stack allocates normally, so
     * it never fails and never bounds concurrency.  It is NOT the S5
     * TXN_DETAIL free list (that is a separate change on another branch);
     * these fields are additive and independent.
     */
    roff_t free_mvcc_mtx;   /* Array of retained MTX_TXN_MVCC. */
    uint32_t free_mvcc_n;   /* Count currently stashed. */
    uint32_t free_mvcc_max; /* Capacity of the array. */
    /* active TXN list */
    SH_TAILQ_HEAD(__active) active_txn;
    SH_TAILQ_HEAD(__mvcc) mvcc_txn;
    /* S5: free list of recycled details. */
    SH_TAILQ_HEAD(__tdfree) free_txn;
};

/*
 * TXN_SI_CONCURRENT --
 *	SSI: TRUE when a committed reader R (detail rtd) is concurrent with a
 *	writer W (detail wtd) for an rw-antidependency R --rw--> W: R committed
 *	strictly after W took its snapshot, visible_lsn(R) > read_lsn(W).
 *
 *	Strict, on purpose.  read_lsn is assigned lazily at first page access
 *	and an aborting SSI txn writes no log record, so under retry pressure
 *	the log end stops moving and a committed reader's visible_lsn equals
 *	every new writer's read_lsn.  An inclusive test (">=") turned each such
 *	tie into an edge and livelocked SSI (#257: 22 commits vs 482k UNSAFE
 *	aborts).  The genuine concurrent pair that a strict test used to miss
 *	at equality -- R reads the page after W already write-locked and
 *	scanned it -- is caught from the other side by the reader-side scan
 *	__lock_si_rconflict, so no edge depends on the equality case.  The
 *	caller handles R still RUNNING separately.
 */
#define TXN_SI_CONCURRENT(rtd, wtd) (log_compare(&(rtd)->visible_lsn, &(wtd)->read_lsn) > 0)

/*
 * DB_COMMIT_INFO --
 *	Meta-data uniquely describing a transaction commit across a replication
 *	group.
 */
struct __db_commit_info {
    uint32_t version; /* Stored format version. */
    uint32_t gen;     /* Replication master generation. */
    uint32_t envid;   /* Unique env ID of master. */
    struct db_lsn lsn;       /* LSN of commit log record. */
};

/*
 * DB_TXNLOGREC --
 *	An in-memory, linked-list copy of a log record.
 */
struct __txn_logrec {
    struct {
        struct __txn_logrec *stqe_next;
    } links; /* Linked list. */

    uint8_t data[1]; /* Log record. */
};

/*
 * Log record types.  Note that these are *not* alphabetical.  This is
 * intentional so that we don't change the meaning of values between
 * software upgrades.
 *
 * EXPECTED, UNEXPECTED, IGNORE, and OK are used in the txnlist functions.
 * Here is an explanation of how the statuses are used.
 *
 * TXN_OK
 *	BEGIN records for transactions found on the txnlist during
 *	OPENFILES (BEGIN records are those with a prev_lsn of 0,0)
 *
 * TXN_COMMIT
 *	Transaction committed and should be rolled forward.
 *
 * TXN_ABORT
 *	This transaction's changes must be undone.  Either there was
 *	never a prepare or commit record for this transaction OR there
 *	was a commit, but we are recovering to a timestamp or particular
 *	LSN and that point is before this transaction's commit.
 *
 * TXN_PREPARE
 *	Prepare record, but no commit record is in the log.
 *
 * TXN_IGNORE
 *	Generic meaning is that this transaction should not be
 *	processed during later recovery passes.  We use it in a
 *	number of different manners:
 *
 *	1. We never saw its BEGIN record.  Therefore, the logs have
 *	   been reclaimed and we *know* that this transaction doesn't
 *	   need to be aborted, because in order for it to be
 *	   reclaimed, there must have been a subsequent checkpoint
 *	   (and any dirty pages for this transaction made it to
 *	   disk).
 *
 *	2. This is a child transaction that created a database.
 *	   For some reason, we don't want to recreate that database
 *	   (i.e., it already exists or some other database created
 *	   after it exists).
 *
 *	3. During recovery open of subdatabases, if the master check fails,
 *	   we use a TXN_IGNORE on the create of the subdb in the nested
 *	   transaction.
 *
 *	4. During a remove, the file with the name being removed isn't
 *	   the file for which we are recovering a remove.
 *
 * TXN_EXPECTED
 *	After a successful open during recovery, we update the
 *	transaction's status to TXN_EXPECTED.  The open was done
 *	in the parent, but in the open log record, we record the
 *	child transaction's ID if we also did a create.  When there
 *	is a valid ID in that field, we use it and mark the child's
 *	status as TXN_EXPECTED (indicating that we don't need to redo
 *	a create for this file).
 *
 *	When recovering a remove, if we don't find or can't open
 *	the file, the child (which does the remove) gets marked
 *	EXPECTED (indicating that we don't need to redo the remove).
 *
 * TXN_UNEXPECTED
 *	During recovery, we attempted an open that should have succeeded
 *	and we got ENOENT, so like with the EXPECTED case, we indicate
 *	in the child that we got the UNEXPECTED return so that we do redo
 *	the creating/deleting operation.
 *
 */
#define TXN_OK 0
#define TXN_COMMIT 1
#define TXN_PREPARE 2
#define TXN_ABORT 3
#define TXN_IGNORE 4
#define TXN_EXPECTED 5
#define TXN_UNEXPECTED 6

static inline void txn_logs_init(DB_TXN *txn)
{
    txn->logs.stqh_first = NULL;
    txn->logs.stqh_last = &txn->logs.stqh_first;
}

static inline DB_TXNLOGREC *txn_logs_first(const DB_TXN *txn)
{
    return txn->logs.stqh_first;
}

static inline DB_TXNLOGREC *txn_logs_next(const DB_TXNLOGREC *lr)
{
    return lr->links.stqe_next;
}

static inline void txn_logs_insert_head(DB_TXN *txn, DB_TXNLOGREC *lr)
{
    lr->links.stqe_next = txn->logs.stqh_first;
    if (lr->links.stqe_next == NULL)
        txn->logs.stqh_last = &lr->links.stqe_next;
    txn->logs.stqh_first = lr;
}

static inline void txn_logs_remove_head(DB_TXN *txn)
{
    txn->logs.stqh_first = txn->logs.stqh_first->links.stqe_next;
    if (txn->logs.stqh_first == NULL)
        txn->logs.stqh_last = &txn->logs.stqh_first;
}

static inline void txn_logs_concat(DB_TXN *dst, DB_TXN *src)
{
    if (src->logs.stqh_first != NULL) {
        *dst->logs.stqh_last = src->logs.stqh_first;
        dst->logs.stqh_last = src->logs.stqh_last;
        txn_logs_init(src);
    }
}

static inline void txn_chain_init(struct _chain *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DB_TXN *txn_chain_first(const struct _chain *head)
{
    return head->tqh_first;
}

static inline void txn_chain_insert_tail(struct _chain *head, DB_TXN *elem)
{
    elem->links.tqe_next = NULL;
    elem->links.tqe_prev = head->tqh_last;
    *head->tqh_last = elem;
    head->tqh_last = &elem->links.tqe_next;
}

static inline void txn_chain_remove(struct _chain *head, DB_TXN *elem)
{
    if (elem->links.tqe_next != NULL)
        elem->links.tqe_next->links.tqe_prev = elem->links.tqe_prev;
    else
        head->tqh_last = elem->links.tqe_prev;
    *elem->links.tqe_prev = elem->links.tqe_next;
}

static inline void txn_kids_init(struct __kids *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DB_TXN *txn_kids_first(const struct __kids *head)
{
    return head->tqh_first;
}

static inline void txn_kids_insert_head(struct __kids *head, DB_TXN *elem)
{
    elem->klinks.tqe_next = head->tqh_first;
    if (elem->klinks.tqe_next != NULL)
        head->tqh_first->klinks.tqe_prev = &elem->klinks.tqe_next;
    else
        head->tqh_last = &elem->klinks.tqe_next;
    head->tqh_first = elem;
    elem->klinks.tqe_prev = &head->tqh_first;
}

static inline void txn_kids_remove(struct __kids *head, DB_TXN *elem)
{
    if (elem->klinks.tqe_next != NULL)
        elem->klinks.tqe_next->klinks.tqe_prev = elem->klinks.tqe_prev;
    else
        head->tqh_last = elem->klinks.tqe_prev;
    *elem->klinks.tqe_prev = elem->klinks.tqe_next;
}

static inline void txn_cursors_init(struct __my_cursors *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DBC *txn_cursors_first(const struct __my_cursors *head)
{
    return head->tqh_first;
}

static inline void txn_cursors_insert_head(struct __my_cursors *head,
    DBC *elem)
{
    elem->txn_cursors.tqe_next = head->tqh_first;
    if (elem->txn_cursors.tqe_next != NULL)
        head->tqh_first->txn_cursors.tqe_prev = &elem->txn_cursors.tqe_next;
    else
        head->tqh_last = &elem->txn_cursors.tqe_next;
    head->tqh_first = elem;
    elem->txn_cursors.tqe_prev = &head->tqh_first;
}

static inline void txn_cursors_remove(struct __my_cursors *head, DBC *elem)
{
    if (elem->txn_cursors.tqe_next != NULL)
        elem->txn_cursors.tqe_next->txn_cursors.tqe_prev = elem->txn_cursors.tqe_prev;
    else
        head->tqh_last = elem->txn_cursors.tqe_prev;
    *elem->txn_cursors.tqe_prev = elem->txn_cursors.tqe_next;
}

static inline void txn_femfs_init(struct __femfs *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline void txn_events_init(DB_TXN *txn)
{
    txn->events.tqh_first = NULL;
    txn->events.tqh_last = &txn->events.tqh_first;
}

#if defined(__cplusplus)
}
#endif

#include "dbinc_auto/txn_auto.h"
#include "dbinc_auto/txn_ext.h"
#endif /* !_DB_TXN_H_ */
