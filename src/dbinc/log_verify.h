#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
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
#ifndef _DB_LOG_VERIFY_H_
#define _DB_LOG_VERIFY_H_

#include "db_config.h"
#include "db_int.h"

/*
 * Log verification handle, such a handle is shared among all verification
 * functions during one verification process.
 */
struct __db_log_verify_info {
    DB_ENV *dbenv; /* The database environment. */
    struct db *txninfo;   /* (txnid, __txn_verify_info) map. */
    struct db *ckps;      /* (ckp lrid, __ckpinfo) map. */
    struct db *fileregs;  /* (file-uid, __file_reg_info) map. */
    struct db *fnameuid;  /* (fname, fuid), secondary db of fileregs. */
    /* (dbreg-id, __file_reg_info) map, NOT the sec db for fileregs. */
    struct db *dbregids;
    struct db *pgtxn; /* (fileid-pageno, txnid) map. */
    struct db *txnpg; /* (txnid, fileid-pageno), sec db of pgtxn. */
    /* lsn, (time-stamp, logtype(txn_regop or txn_ckp)) map. */
    struct db *lsntime;
    /* Secondary db of lsntime, use timestamp as secindex. */
    struct db *timelsn;

    /* Time range database, (uint32_t, __lv_txnrange) db. */
    struct db *txnrngs;
    /* Store abort txn (lsn, txnid) map. */
    struct db *txnaborts;
    struct db_lsn last_lsn; /* Lsn of last log record we verified. */
    /* The number of active, abort, commit and prepared txns. */
    uint32_t ntxn_active, ntxn_abort, ntxn_commit, ntxn_prep;
    uint32_t nckp; /* The number of checkpoint log records. */
    /*
     * Target database file unique id. Set if only verify log records
     * of a database.
     */
    uint8_t target_dbid[DB_FILE_ID_LEN];
    uint32_t non_txnup_cnt;       /* Number of non-txnal log records. */
    uint32_t unknown_logrec_cnt;  /* Number of unknown log record. */
    uint32_t external_logrec_cnt; /* Number of external log record. */
    /*
     * (Log type, number of record) map. typeids are continuous
     * integers, 256 is a big enough number.
     */
    uint32_t lrtypes[256];
    uint32_t aborted_txnid;   /* The last aborted txnid. */
    struct db_lsn aborted_txnlsn;    /* Last aborted txn's last log. */
    struct db_lsn valid_lsn;         /* When reach this log,unset DB_LOG_VERIFY_PARTIAL. */
    char *logtype_names[256]; /* The type name string of each type of log.*/
    const DB_LOG_VERIFY_CONFIG *lv_config;
    DB_THREAD_INFO *ip;
    uint32_t flags; /* The result of the verification. */
};

/* Transaction information. */
struct __txn_verify_info {
#define TXN_VERIFY_INFO_FIXSIZE (4 * sizeof(struct db_lsn) + 9 * sizeof(uint32_t))
#define TXN_VERIFY_INFO_TOTSIZE(s)                                                                 \
    (TXN_VERIFY_INFO_FIXSIZE + (s).num_recycle * sizeof(struct db_lsn) +                                  \
     __lv_dbt_arrsz((s).fileups, (s).filenum) + sizeof(int32_t) * (s).filenum)

    uint32_t txnid;  /* The key, also stored in data here. */
    uint32_t ptxnid; /* The parent txn id. */

    struct db_lsn first_lsn; /* Lsn of the first log record of this txn. */
    struct db_lsn last_lsn;  /* Last lsn of the txn. */
    struct db_lsn prep_lsn;  /* txn_prepare's lsn.*/
    struct db_lsn cur_lsn;   /* The lsn of the latest db op of this txn. */

    uint32_t num_recycle; /* The number of recycle lsns. */
    uint32_t filenum;     /* The number of files updated. */

#define TXN_STAT_ACTIVE 0
#define TXN_STAT_ABORT 1
#define TXN_STAT_COMMIT 2
#define TXN_STAT_PREPARE 3
    uint32_t status; /* Txn status */

    /* The number of active, abort and commit children. */
    uint32_t nchild_active;
    uint32_t nchild_abort;
    uint32_t nchild_commit;

    uint32_t flags; /* Copied from the DB_TXN::flags member. */

    struct db_lsn *recycle_lsns; /* The array of txn_recycle records' lsns. */
    /* The array of file unique ids of files updated by this txn. */
    struct db_dbt *fileups;
    int32_t *dbregid; /* The array of dbreg file ids updated by this txn. */
};

/* Database file information. */
struct __lv_filereg_info {
#define FILE_REG_INFO_FIXSIZE (sizeof(uint32_t))
#define FILE_REG_INFO_TOTSIZE(s)                                                                   \
    (FILE_REG_INFO_FIXSIZE + (s).fileid.size + sizeof((s).fileid.size) +                           \
     sizeof(int32_t) * (s).regcnt + strlen((s).fname) + 1)

    uint32_t regcnt; /* The number of dbregids for this file-uid. */
    int32_t *dbregids;
    struct db_dbt fileid;  /* The file unique id. */
    char *fname; /* Database file name. */
};

/* Database file dbreg_register information. */
struct __lv_filelife {
    int32_t dbregid;     /* The primary key. */
    DBTYPE dbtype;       /* The database type. */
    uint32_t lifetime;   /* DBREG_CHKPNT, DBREG_CLOSE, DBREG_OPEN, DBREG_XCHKPNT, DBREG_XOPEN */
    db_pgno_t meta_pgno; /* The meta_pgno; */
    uint8_t fileid[DB_FILE_ID_LEN];
    struct db_lsn lsn; /* The lsn of log updating lifetime. */
};

/* Checkpoint information. */
struct __lv_ckp_info {
    int32_t timestamp;
    struct db_lsn lsn, ckplsn; /* Lsn member is the primary key. */
};

/*
 * General information from log records which have timestamps.
 * We use it to do time range verifications. Such information is
 * acquired when backward-playing the logs before verification.
 */
struct __lv_timestamp_info {
    struct db_lsn lsn;        /* The primary key. */
    int32_t timestamp; /* The secondary key. */

    /*
     * The log types containing a time stamp, so far only txn_ckp
     * and txn_regop types.
     */
    uint32_t logtype;
};

/*
 * Transaction ranges. Such information is acquired when backward-playing the
 * logs before verification. Can be used to find aborted txns.
 */
struct __lv_txnrange {
    /*
     * Transaction ID, the primary key. The db storing records of this
     * type should allow dup since txnids maybe reused.
     */
    uint32_t txnid;

    /*
     * The parent txn id, ptxnid is the parent of txnid
     * during [begin, end].
     */
    uint32_t ptxnid;

    /*
     * The first and last lsn, end is used to sort dup data because it's
     * seen prior to begin in a backward playback, and [begin, end]
     * intervals won't overlap.
     */
    struct db_lsn begin, end;

    int32_t when_commit; /* The time of the commit, 0 if aborted. */
};

/* Parameter types for __iterate_txninfo function. */
struct __add_recycle_params {
    uint32_t min, max; /* The recycled txnid range. */
    /* The array of txn info to update into db. */
    VRFY_TXN_INFO **ti2u;
    uint32_t ti2ui, ti2ul; /* The effective length and array length. */
    struct db_lsn recycle_lsn;
};

struct __ckp_verify_params {
    struct db_lsn lsn, ckp_lsn;
    struct __env *env;
};

/* Helper macros. */
#define LOGTYPE_NAME(lvh, type)                                                                    \
    (lvh->logtype_names[type] == NULL ? NULL : lvh->logtype_names[type] + 3)
#define NUMCMP(i1, i2) ((i1) > (i2) ? 1 : ((i1) < (i2) ? -1 : 0))

#define INVAL_DBREGID -1

/*
 * During recovery, DBREG_CHKPNT and DBREG_XCHKPNT can be seen as open,
 * and it's followed by a DBREG_RCLOSE or DBREG_CLOSE.
 */
#define IS_DBREG_OPEN(opcode)                                                                      \
    (opcode == DBREG_OPEN || opcode == DBREG_PREOPEN || opcode == DBREG_REOPEN ||                  \
     opcode == DBREG_CHKPNT || opcode == DBREG_XCHKPNT || opcode == DBREG_XOPEN ||                 \
     opcode == DBREG_XREOPEN)
#define IS_DBREG_CLOSE(opcode) (opcode == DBREG_CLOSE || opcode == DBREG_RCLOSE)

#define IS_LOG_VRFY_SUPPORTED(version) ((version) == DB_LOGVERSION)

#endif /* !_DB_LOG_VERIFY_H_*/
