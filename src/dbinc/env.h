#include <stddef.h>
#include <stdint.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef _DB_ENV_H_
#define _DB_ENV_H_

/* Internal environment definitions; included by db_int.h. */

typedef struct __db_backup_handle {
    int	(*dbb_open) (DB_ENV *, const char *, const char *, void **);
    int	(*dbb_write) (DB_ENV *, uint32_t, uint32_t, uint32_t, uint8_t *, void *);
    int	(*dbb_close) (DB_ENV *, const char *, void *);
    uint32_t	dbb_size;
    uint32_t	dbb_read_count;
    uint32_t	dbb_read_sleep;
#define	BACKUP_WRITE_DIRECT	0x0001
    uint32_t dbb_flags;
} DB_BACKUP;

static inline uint32_t backup_isset_flags(const DB_BACKUP *backup, uint32_t mask)
{
    return backup->dbb_flags & mask;
}

static inline void backup_set_flags(DB_BACKUP *backup, uint32_t mask)
{
    backup->dbb_flags |= mask;
}

static inline void backup_clear_flags(DB_BACKUP *backup, uint32_t mask)
{
    backup->dbb_flags &= ~mask;
}

/*
 * Internal database environment structure.
 *
 * This is the private database environment handle.  The public environment
 * handle is the DB_ENV structure.   The library owns this structure, the user
 * owns the DB_ENV structure.  The reason there are two structures is because
 * the user's configuration outlives any particular DB_ENV->open call, and
 * separate structures allows us to easily discard internal information without
 * discarding the user's configuration.
 */
struct __env {
    DB_ENV *env_dbenv;			/* Linked DB_ENV structure */

    /*
     * The ENV structure can be used concurrently, so field access is
     * protected.
     */
    db_mutex_t env_mtx_env;		/* ENV structure mutex */

    /*
     * Some fields are included in the ENV structure rather than in the
     * DB_ENV structure because they are only set as arguments to the
     * DB_ENV->open method.  In other words, because of the historic API,
     * not for any rational reason.
     *
     * Arguments to DB_ENV->open.
     */
    char	 *env_db_home;		/* Database home */
    uint32_t env_open_flags;		/* Flags */
    int	  env_db_mode;		/* Default open permissions */

    pid_t	env_pid_cache;		/* Cached process ID */

    DB_FH	*env_lockfhp;		/* fcntl(2) locking file handle */

    DB_LOCKER *env_lref;		/* Locker in non-threaded handles */

    DB_DISTAB   env_recover_dtab;	/* Dispatch table for recover funcs */

    int env_dir_mode;			/* Intermediate directory perms. */

#define ENV_DEF_DATA_LEN		100
    uint32_t env_data_len;		/* Data length in __db_prbytes. */

    /* Thread tracking */
    uint32_t	 env_thr_nbucket;	/* Number of hash buckets */
    DB_HASHTAB	*env_thr_hashtab;	/* Hash table of DB_THREAD_INFO */

    /*
     * List of open DB handles for this ENV, used for cursor
     * adjustment.  Must be protected for multi-threaded support.
     */
    db_mutex_t env_mtx_dblist;
    int	   env_db_ref;		/* DB handle reference count */
    struct __dblist {
        struct __db *tqh_first;
        struct __db **tqh_last;
    } env_dblist;

    /*
     * List of open file handles for this ENV.  Must be protected
     * for multi-threaded support.
     */
    struct __fdlist {
        struct __fh_t *tqh_first;
        struct __fh_t **tqh_last;
    } env_fdlist;

    db_mutex_t	 env_mtx_mt;	/* Mersenne Twister mutex */
    int		 env_mti;		/* Mersenne Twister index */
    unsigned long		*env_mt;		/* Mersenne Twister state vector */

    DB_CIPHER	*env_crypto_handle;	/* Crypto handle */
    DB_LOCKTAB	*env_lk_handle;	/* Lock handle */
    DB_LOG		*env_lg_handle;	/* Log handle */
    DB_MPOOL	*env_mp_handle;	/* Mpool handle */
    DB_MUTEXMGR	*env_mutex_handle;	/* Mutex handle */
    DB_REP		*env_rep_handle;	/* Replication handle */
    DB_TXNMGR	*env_tx_handle;	/* Txn handle */

    DB_BACKUP	*env_backup_handle;	/* database copy configuration. */

    /*
     * XA support.
     */
    int		 env_xa_rmid;	/* XA Resource Manager ID */
    int		 env_xa_ref;	/* XA Reference count */
    // note boa@20261216: Macro requires name 'links'
    struct {
        struct __env *tqe_next;
        struct __env **tqe_prev;
    } links;	/* XA environments */

    /* Application callback to copy data to/from a custom data source */
#define	DB_USERCOPY_GETDATA	0x0001
#define	DB_USERCOPY_SETDATA	0x0002
    int (*dbt_usercopy)
        __P((DBT *, uint32_t, void *, uint32_t, uint32_t));

    int (*log_verify_wrap) __P((ENV *, const char *, uint32_t,
        const char *, const char *, time_t, time_t, uint32_t,  uint32_t,
        uint32_t, uint32_t, int, int));

    REGINFO	*env_reginfo;		/* REGINFO structure reference */

#define	DB_TEST_ELECTINIT	 1	/* after __rep_elect_init */
#define	DB_TEST_ELECTVOTE1	 2	/* after sending VOTE1 */
#define	DB_TEST_NO_PAGES	 3	/* before sending PAGE */
#define	DB_TEST_POSTDESTROY	 4	/* after destroy op */
#define	DB_TEST_POSTLOG		 5	/* after logging all pages */
#define	DB_TEST_POSTLOGMETA	 6	/* after logging meta in btree */
#define	DB_TEST_POSTOPEN	 7	/* after __os_open */
#define	DB_TEST_POSTSYNC	 8	/* after syncing the log */
#define	DB_TEST_PREDESTROY	 9	/* before destroy op */
#define	DB_TEST_PREOPEN		 10	/* before __os_open */
#define	DB_TEST_REPMGR_PERM	 11	/* repmgr perm/archiving tests */
#define	DB_TEST_SUBDB_LOCKS	 12	/* subdb locking tests */
    int	test_abort;		/* Abort value for testing */
    int	test_check;		/* Checkpoint value for testing */
    int	test_copy;		/* Copy value for testing */

#define	ENV_CDB			0x00000001 /* DB_INIT_CDB */
#define	ENV_DBLOCAL		0x00000002 /* Environment for a private DB */
#define	ENV_LITTLEENDIAN	0x00000004 /* Little endian system. */
#define	ENV_LOCKDOWN		0x00000008 /* DB_LOCKDOWN set */
#define	ENV_NO_OUTPUT_SET	0x00000010 /* No output channel set */
#define	ENV_OPEN_CALLED		0x00000020 /* DB_ENV->open called */
#define	ENV_PRIVATE		0x00000040 /* DB_PRIVATE set */
#define	ENV_RECOVER_FATAL	0x00000080 /* Doing fatal recovery in env */
#define	ENV_REF_COUNTED		0x00000100 /* Region references this handle */
#define	ENV_SYSTEM_MEM		0x00000200 /* DB_SYSTEM_MEM set */
#define	ENV_THREAD		0x00000400 /* DB_THREAD set */
#define ENV_FORCE_TXN_BULK	0x00000800 /* Txns use bulk mode-for testing */
    uint32_t flags;
};

static inline uint32_t env_get_flags(const ENV *env)
{
    return env->flags;
}

static inline uint32_t env_isset_flags(const ENV *env, uint32_t mask)
{
    return env->flags & mask;
}

static inline void env_set_flags(ENV *env, uint32_t mask)
{
    env->flags |= mask;
}

static inline void env_clear_flags(ENV *env, uint32_t mask)
{
    env->flags &= ~mask;
}

static inline void fdlist_init(struct __fdlist *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DB_FH *fdlist_first(const struct __fdlist *head)
{
    return head->tqh_first;
}

static inline void dblist_init(struct __dblist *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

static inline DB *dblist_first(const struct __dblist *head)
{
    return head->tqh_first;
}

static inline DB *dblist_next(const DB *elem)
{
    return elem->dblistlinks.tqe_next;
}

static inline void dblist_insert_head(struct __dblist *head, DB *elem)
{
    elem->dblistlinks.tqe_next = head->tqh_first;
    if (elem->dblistlinks.tqe_next != NULL)
        head->tqh_first->dblistlinks.tqe_prev = &elem->dblistlinks.tqe_next;
    else
        head->tqh_last = &elem->dblistlinks.tqe_next;
    head->tqh_first = elem;
    elem->dblistlinks.tqe_prev = &head->tqh_first;
}

static inline void dblist_insert_after(struct __dblist *head, DB *after,
    DB *elem)
{
    elem->dblistlinks.tqe_next = after->dblistlinks.tqe_next;
    if (elem->dblistlinks.tqe_next != NULL)
        elem->dblistlinks.tqe_next->dblistlinks.tqe_prev = &elem->dblistlinks.tqe_next;
    else
        head->tqh_last = &elem->dblistlinks.tqe_next;
    after->dblistlinks.tqe_next = elem;
    elem->dblistlinks.tqe_prev = &after->dblistlinks.tqe_next;
}

static inline void dblist_remove(struct __dblist *head, DB *elem)
{
    if (elem->dblistlinks.tqe_next != NULL)
        elem->dblistlinks.tqe_next->dblistlinks.tqe_prev = elem->dblistlinks.tqe_prev;
    else
        head->tqh_last = elem->dblistlinks.tqe_prev;
    *elem->dblistlinks.tqe_prev = elem->dblistlinks.tqe_next;
}

#endif /* _DB_ENV_H_ */
