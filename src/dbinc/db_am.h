#include "dbinc/db_dbt.h"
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
#ifndef _DB_AM_H_
#define _DB_AM_H_

#if defined(__cplusplus)
extern "C" {
#endif

/*
 * Cursor-queue partition selection.
 *
 * Choose a partition for a cursor from the allocating thread so that threads
 * sharing a struct db handle spread their cursor alloc/free across the per-handle
 * partitions instead of serializing on one mutex.
 *
 * The partition must be derived from the THREAD identity, not the process
 * identity, and must not depend on the optional thread-info block:
 *
 *   - DB_THREAD_INFO.dbth_pid is the *process* id (dbenv->thread_id defaults
 *     to __os_id, which returns env->pid_cache), so every thread in a process
 *     hashes alike -- the sharding would degenerate to a single partition,
 *     which is exactly the mutex this code exists to relieve.
 *   - ip is NULL entirely unless the application called set_thread_count()
 *     (env_enter yields NULL when env->thr_hashtab == NULL), so ip cannot be
 *     the source of the identity either.
 *
 * So call dbenv->thread_id for the thread id directly.  DB_CURSOR_NPART is a
 * power of two; the id is mixed by a Knuth multiplicative hash and the HIGH
 * bits are taken, because the low/middle bits of a db_threadid_t are poorly
 * distributed (a pthread_t is typically a stack address, so bits below the
 * per-thread stack stride are constant).
 *
 * DB_CURSOR_PART_PICK  -- partition index for the calling thread.
 * DB_CURSOR_PART(dbc)  -- the partition struct a cursor belongs to.
 * CQ_LOCK/CQ_UNLOCK    -- lock/unlock a partition's mutex (no-op when the
 *                         handle is not threaded, i.e. the mutex is INVALID,
 *                         exactly as the old single dbp->mutex behaved).
 */
#define DB_CURSOR_PART_HASH(v)                                                                     \
    ((uint32_t)(((uint32_t)(uintptr_t)(v) * 2654435761U) >> 29) & (DB_CURSOR_NPART - 1))

#define DB_CURSOR_PART_PICK(dbp, ip) __db_cursor_part(dbp)

#define DB_CURSOR_PART(dbc) (&(dbc)->dbp->cq_parts[(dbc)->part])

#define CQ_LOCK(env, part) do { if (((part)->mutex) != MUTEX_INVALID && mutex_lock(env, (part)->mutex, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0)
#define CQ_UNLOCK(env, part) do { if (((part)->mutex) != MUTEX_INVALID && mutex_unlock(env, (part)->mutex) != 0) return DB_RUNRECOVERY; } while (0)

static inline void cq_free_init(struct __cq_fq *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DBC *cq_free_first(const struct __cq_fq *head)
{
    return head->tqh_first;
}

static inline void cq_free_insert_tail(struct __cq_fq *head, DBC *elem)
{
    elem->links.tqe_next = NULL;
    elem->links.tqe_prev = head->tqh_last;
    *head->tqh_last = elem;
    head->tqh_last = &elem->links.tqe_next;
}

static inline void cq_free_remove(struct __cq_fq *head, DBC *elem)
{
    if (elem->links.tqe_next != NULL)
        elem->links.tqe_next->links.tqe_prev = elem->links.tqe_prev;
    else
        head->tqh_last = elem->links.tqe_prev;
    *elem->links.tqe_prev = elem->links.tqe_next;
}

static inline void cq_active_init(struct __cq_aq *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DBC *cq_active_first(const struct __cq_aq *head)
{
    return head->tqh_first;
}

static inline void cq_active_insert_tail(struct __cq_aq *head, DBC *elem)
{
    elem->links.tqe_next = NULL;
    elem->links.tqe_prev = head->tqh_last;
    *head->tqh_last = elem;
    head->tqh_last = &elem->links.tqe_next;
}

static inline void cq_active_remove(struct __cq_aq *head, DBC *elem)
{
    if (elem->links.tqe_next != NULL)
        elem->links.tqe_next->links.tqe_prev = elem->links.tqe_prev;
    else
        head->tqh_last = elem->links.tqe_prev;
    *elem->links.tqe_prev = elem->links.tqe_next;
}

static inline void cq_join_init(struct __cq_jq *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DBC *cq_join_first(const struct __cq_jq *head)
{
    return head->tqh_first;
}

static inline void cq_join_insert_tail(struct __cq_jq *head, DBC *elem)
{
    elem->links.tqe_next = NULL;
    elem->links.tqe_prev = head->tqh_last;
    *head->tqh_last = elem;
    head->tqh_last = &elem->links.tqe_next;
}

static inline void cq_join_remove(struct __cq_jq *head, DBC *elem)
{
    if (elem->links.tqe_next != NULL)
        elem->links.tqe_next->links.tqe_prev = elem->links.tqe_prev;
    else
        head->tqh_last = elem->links.tqe_prev;
    *elem->links.tqe_prev = elem->links.tqe_next;
}

static inline DBC *cursorq_next(const DBC *elem)
{
    return elem->links.tqe_next;
}

struct __db_foreign_info;
typedef struct __db_foreign_info DB_FOREIGN_INFO;

/*
 * Keep track of information for foreign keys.  Used to maintain a linked list
 * of 'primary' DBs which reference this 'foreign' struct db.
 */
struct __db_foreign_info {
    struct db *dbp;
    uint32_t flags;
    int (*callback)(struct db *, const struct db_dbt *, struct db_dbt *, const struct db_dbt *, int *);

    /*
     * List entries for foreign key.
     *
     * !!!
     * Explicit representations of structures from queue.h.
     * LIST_ENTRY(__db) s_links;
     */
    struct {
        struct __db_foreign_info *le_next;
        struct __db_foreign_info **le_prev;
    } f_links;
};

/*
 * IS_ENV_AUTO_COMMIT --
 *	Auto-commit test for enviroment operations: DbEnv::{open,remove,rename}
 */
#define IS_ENV_AUTO_COMMIT(env, txn, flags)                                                        \
    (flags_isset(flags, DB_AUTO_COMMIT) ||                                                                   \
     (((txn) == NULL || f_isset(((txn))->flags, TXN_FAMILY)) &&                                             \
      f_isset(((env)->env_dbenv)->flags, DB_ENV_AUTO_COMMIT) && !flags_isset(flags, DB_NO_AUTO_COMMIT)))

/*
 * IS_DB_AUTO_COMMIT --
 *	Auto-commit test for database operations.
 */
#define IS_DB_AUTO_COMMIT(dbp, txn)                                                                \
    (((txn) == NULL || f_isset(((txn))->flags, TXN_FAMILY)) && f_isset(((dbp))->flags, DB_AM_TXN))

/*
 * STRIP_AUTO_COMMIT --
 *	Releases after 4.3 no longer requires struct db operations to specify the
 *	AUTO_COMMIT flag, but the API continues to allow it to be specified.
 */
#define STRIP_AUTO_COMMIT(f) fld_clear(&((f)), DB_AUTO_COMMIT)

/* struct db recovery operation codes. */
#define DB_ADD_DUP 1
#define DB_REM_DUP 2
#define DB_ADD_BIG 3
#define DB_REM_BIG 4
#define DB_ADD_PAGE_COMPAT 5 /* Compatibility for 4.2 db_relink */
#define DB_REM_PAGE_COMPAT 6 /* Compatibility for 4.2 db_relink */
#define DB_APPEND_BIG 7
#define DB_ADD_HEAP 8
#define DB_REM_HEAP 9

#define OP_MODE_SHIFT 8
#define OP_PAGE_MASK 0xff

#define OP_SET(mode, page) (((mode) << OP_MODE_SHIFT) | (page_get_type(page)))
#define OP_MODE_GET(mode) ((mode) >> OP_MODE_SHIFT)
#define OP_PAGE_GET(mode) ((mode) & OP_PAGE_MASK)

/*
 * Standard initialization and shutdown macros for all recovery functions.
 */


/*
 * No-op versions of the same macros.
 */

/*
 * Macro for reading pages during recovery.  In most cases we
 * want to avoid an error if the page is not found during rollback.
 */
#define REC_FGET(mpf, ip, pgno, pagep, cont)                                                       \
    if ((ret = __memp_fget(mpf, &(pgno), ip, NULL, 0, pagep)) != 0) {                              \
        if (ret != DB_PAGE_NOTFOUND) {                                                             \
            ret = __db_pgerr(file_dbp, pgno, ret);                                                 \
            goto out;                                                                              \
        } else                                                                                     \
            goto cont;                                                                             \
    }
#define REC_DIRTY(mpf, ip, priority, pagep)                                                        \
    if ((ret = __memp_dirty(mpf, pagep, ip, NULL, priority, DB_MPOOL_EDIT)) != 0) {                \
        ret = __db_pgerr(file_dbp, page_get_pgno(*(pagep)), ret);                                           \
        goto out;                                                                                  \
    }

/*
 * Standard debugging macro for all recovery functions.
 */
#ifdef DEBUG_RECOVER
#define REC_PRINT(func) (void)func(env, dbtp, lsnp, op, info);
#else
#define REC_PRINT(func)
#endif

/*
 * Actions to __db_lget
 */
#define LCK_ALWAYS 1        /* Lock even for off page dup cursors */
#define LCK_COUPLE 2        /* Lock Couple */
#define LCK_COUPLE_ALWAYS 3 /* Lock Couple even in txn. */
#define LCK_DOWNGRADE 4     /* Downgrade the lock. (internal) */
#define LCK_ROLLBACK 5      /* Lock even if in rollback */

/*
 * If doing transactions we have to hold the locks associated with a data item
 * from a page for the entire transaction.  However, we don't have to hold the
 * locks associated with walking the tree.  Distinguish between the two so that
 * we don't tie up the internal pages of the tree longer than necessary.
 */
#define __LPUT(dbc, lock) __ENV_LPUT((dbc)->env, lock)

#define __ENV_LPUT(env, lock) (lock_isset(&lock) ? __lock_put(env, &(lock)) : 0)

/*
 * __TLPUT -- transactional lock put
 *	If the lock is valid then
 *	   If we are not in a transaction put the lock.
 *	   Else if the cursor is doing dirty reads and this was a read then
 *		put the lock.
 *	   Else if the db is supporting dirty reads and this is a write then
 *		downgrade it.
 *	Else do nothing.
 */
#define __TLPUT(dbc, lock) (lock_isset(&lock) ? __db_lput(dbc, &(lock)) : 0)

/*
 * Check whether a database is a primary (that is, has associated secondaries).
 */
#define DB_IS_PRIMARY(dbp) (LIST_FIRST(&dbp->s_secondaries) != NULL)
/*
 * A database should be required to be readonly if it's been explicitly
 * specified as such or if we're a client in a replicated environment
 * and the user did not specify DB_TXN_NOT_DURABLE.
 */
#define DB_IS_READONLY(dbp)                                                                        \
    (f_isset((dbp)->flags, DB_AM_RDONLY) ||                                                                 \
     (IS_REP_CLIENT((dbp)->env) && !f_isset(((dbp))->flags, DB_AM_NOT_DURABLE)))

#ifdef HAVE_COMPRESSION
/*
 * Check whether a database is compressed (btree only)
 */
#define DB_IS_COMPRESSED(dbp) (((BTREE *)(dbp)->bt_internal)->bt_compress != NULL)
#endif

/*
 * We copy the key out if there's any chance the key in the database is not
 * the same as the user-specified key.  If there is a custom comparator we
 * return a key, as the user-specified key might be a partial key, containing
 * only the unique identifier.  [#13572] [#15770]
 *
 * The test for (flags != 0) is necessary for Db.{get,pget}, but it's not
 * legal to pass a non-zero flags value to Dbc.{get,pget}.
 *
 * We need to split out the hash component, since it is possible to build
 * without hash support enabled. Which would result in a null pointer access.
 */
#ifdef HAVE_HASH
#define DB_RETURNS_A_KEY_HASH(dbp) ((HASH *)(dbp)->h_internal)->h_compare != NULL
#else
#define DB_RETURNS_A_KEY_HASH(dbp) 0
#endif
#define DB_RETURNS_A_KEY(dbp, flags)                                                               \
    (((flags) != 0 && (flags) != DB_GET_BOTH && (flags) != DB_GET_BOTH_RANGE &&                    \
      (flags) != DB_SET) ||                                                                        \
     ((BTREE *)(dbp)->bt_internal)->bt_compare != __bam_defcmp || DB_RETURNS_A_KEY_HASH(dbp))

/*
 * For portability, primary keys that are record numbers are stored in
 * secondaries in the same byte order as the secondary database.  As a
 * consequence, we need to swap the byte order of these keys before attempting
 * to use them for lookups in the primary.  We also need to swap user-supplied
 * primary keys that are used in secondary lookups (for example, with the
 * DB_GET_BOTH flag on a secondary get).
 */
#include "dbinc/db_swap.h"

#define SWAP_IF_NEEDED(sdbp, pkey)                                                                 \
    do {                                                                                           \
        if (((sdbp)->s_primary->type == DB_QUEUE || (sdbp)->s_primary->type == DB_RECNO) &&        \
            f_isset(((sdbp))->flags, DB_AM_SWAP))                                                           \
            P_32_SWAP((pkey)->data);                                                               \
    } while (0)

/*
 * Macros used to implement a binary search algorithm. Shared between the
 * btree and hash implementations.
 */
#define DB_BINARY_SEARCH_FOR(base, limit, nument, adjust)                                          \
    for (base = 0, limit = (nument) / (db_indx_t)(adjust); (limit) != 0; (limit) >>= 1)

#define DB_BINARY_SEARCH_INCR(index, base, limit, adjust)                                          \
    index = (base) + (((limit) >> 1) * (adjust))

#define DB_BINARY_SEARCH_SHIFT_BASE(index, base, limit, adjust)                                    \
    do {                                                                                           \
        base = (index) + (adjust);                                                                 \
        --(limit);                                                                                 \
    } while (0)

/*
 * Sequence macros, shared between sequence.c and seq_stat.c
 */
#define SEQ_IS_OPEN(seq) ((seq)->seq_key.data != NULL)

#define SEQ_ILLEGAL_AFTER_OPEN(seq, name)                                                          \
    if (SEQ_IS_OPEN(seq))                                                                          \
        return (__db_mi_open((seq)->seq_dbp->env, name, 1));

#define SEQ_ILLEGAL_BEFORE_OPEN(seq, name)                                                         \
    if (!SEQ_IS_OPEN(seq))                                                                         \
        return (__db_mi_open((seq)->seq_dbp->env, name, 0));

/*
 * Flags to __db_chk_meta.
 */
#define DB_CHK_META 0x01  /* Checksum the meta page. */
#define DB_CHK_NOLSN 0x02 /* Don't check the LSN. */
#define DB_CHK_ONLY 0x04  /* Only do the checksum. */
#define DB_SKIP_CHK 0x08  /* Don't checksum or decrypt the meta page. */

/*
 * Flags to __db_truncate_page.
 */
#define DB_EXCH_FREE 0x01   /* Free the old page. */
#define DB_EXCH_PARENT 0x02 /* There is a parent to update. */

/* We usually want to do these operations. */
#define DB_EXCH_DEFAULT (DB_EXCH_FREE | DB_EXCH_PARENT)

#if defined(__cplusplus)
}
#endif

#include "dbinc/db_dispatch.h"
#include "dbinc_auto/db_auto.h"
#include "dbinc_auto/crdel_auto.h"
#include "dbinc_auto/db_ext.h"

struct rec_state {
    struct db *dbp;
    DBC *dbc;
    DB_MPOOLFILE *mpf;
    void *args;
};

static inline int rec_read(ENV *env, struct rec_state *s,
    void *td, void *data, DB_LOG_RECSPEC *spec, uint32_t size)
{
    s->dbp = NULL;
    s->dbc = NULL;
    s->mpf = NULL;
    s->args = NULL;

    int ret = __log_read_record(env, &s->dbp, td, data,
        spec, size, &s->args);
    if (ret == 0)
        s->mpf = s->dbp->mpf;

    return ret;
}

static inline int rec_open_cursor(struct rec_state *s,
    DB_THREAD_INFO *ip)
{
    return __db_cursor(s->dbp, ip, NULL, &s->dbc, DB_RECOVER);
}

static inline int rec_close(void *argp, DBC *dbc, int ret)
{
    free(argp);

    if (dbc != NULL) {
        int rc = __dbc_close(dbc);
        if (ret == 0)
            ret = rc;
    }

    return ret;
}
#endif /* !_DB_AM_H_ */
