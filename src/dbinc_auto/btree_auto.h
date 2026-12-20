#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __bam_AUTO_H
#define __bam_AUTO_H
#include "dbinc/log.h"
#define DB___bam_split 62
typedef struct ___bam_split_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    uint32_t opflags;
    db_pgno_t left;
    struct db_lsn llsn;
    db_pgno_t right;
    struct db_lsn rlsn;
    uint32_t indx;
    db_pgno_t npgno;
    struct db_lsn nlsn;
    db_pgno_t ppgno;
    struct db_lsn plsn;
    uint32_t pindx;
    struct db_dbt pg;
    struct db_dbt pentry;
    struct db_dbt rentry;
} __bam_split_args;

extern DB_LOG_RECSPEC __bam_split_desc[];
static inline int __bam_split_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  uint32_t opflags, db_pgno_t left, struct db_lsn *llsn, db_pgno_t right,
                                  struct db_lsn *rlsn, uint32_t indx, db_pgno_t npgno, struct db_lsn *nlsn,
                                  db_pgno_t ppgno, struct db_lsn *plsn, uint32_t pindx, const struct db_dbt *pg,
                                  const struct db_dbt *pentry, const struct db_dbt *rentry)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_split, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(*llsn) + sizeof(uint32_t) + sizeof(*rlsn) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(*nlsn) + sizeof(uint32_t) + sizeof(*plsn) + sizeof(uint32_t) +
            LOG_DBT_SIZE(pg) + LOG_DBT_SIZE(pentry) + LOG_DBT_SIZE(rentry),
        __bam_split_desc, opflags, left, llsn, right, rlsn, indx, npgno, nlsn, ppgno, plsn, pindx,
        pg, pentry, rentry));
}

static inline int __bam_split_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                   __bam_split_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_split_desc, sizeof(__bam_split_args),
                              (void **)arg));
}
#define DB___bam_split_48 62
typedef struct ___bam_split_48_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t left;
    struct db_lsn llsn;
    db_pgno_t right;
    struct db_lsn rlsn;
    uint32_t indx;
    db_pgno_t npgno;
    struct db_lsn nlsn;
    db_pgno_t ppgno;
    struct db_lsn plsn;
    uint32_t pindx;
    struct db_dbt pg;
    struct db_dbt pentry;
    struct db_dbt rentry;
    uint32_t opflags;
} __bam_split_48_args;

extern DB_LOG_RECSPEC __bam_split_48_desc[];
static inline int __bam_split_48_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __bam_split_48_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_split_48_desc, sizeof(__bam_split_48_args),
                              (void **)arg));
}
#define DB___bam_split_42 62
typedef struct ___bam_split_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t left;
    struct db_lsn llsn;
    db_pgno_t right;
    struct db_lsn rlsn;
    uint32_t indx;
    db_pgno_t npgno;
    struct db_lsn nlsn;
    db_pgno_t root_pgno;
    struct db_dbt pg;
    uint32_t opflags;
} __bam_split_42_args;

extern DB_LOG_RECSPEC __bam_split_42_desc[];
static inline int __bam_split_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __bam_split_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_split_42_desc, sizeof(__bam_split_42_args),
                              (void **)arg));
}
#define DB___bam_rsplit 63
typedef struct ___bam_rsplit_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_dbt pgdbt;
    db_pgno_t root_pgno;
    db_pgno_t nrec;
    struct db_dbt rootent;
    struct db_lsn rootlsn;
} __bam_rsplit_args;

extern DB_LOG_RECSPEC __bam_rsplit_desc[];
static inline int __bam_rsplit_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   db_pgno_t pgno, const struct db_dbt *pgdbt, db_pgno_t root_pgno,
                                   db_pgno_t nrec, const struct db_dbt *rootent, struct db_lsn *rootlsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_rsplit, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(pgdbt) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(rootent) +
                                 sizeof(*rootlsn),
                             __bam_rsplit_desc, pgno, pgdbt, root_pgno, nrec, rootent, rootlsn));
}

static inline int __bam_rsplit_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __bam_rsplit_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_rsplit_desc, sizeof(__bam_rsplit_args),
                              (void **)arg));
}
#define DB___bam_adj 55
typedef struct ___bam_adj_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    uint32_t indx;
    uint32_t indx_copy;
    uint32_t is_insert;
} __bam_adj_args;

extern DB_LOG_RECSPEC __bam_adj_desc[];
static inline int __bam_adj_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                db_pgno_t pgno, struct db_lsn *lsn, uint32_t indx, uint32_t indx_copy,
                                uint32_t is_insert)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_adj, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                             __bam_adj_desc, pgno, lsn, indx, indx_copy, is_insert));
}

static inline int __bam_adj_read(struct __env *env, struct db **dbpp, void *td, void *data, __bam_adj_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_adj_desc, sizeof(__bam_adj_args),
                              (void **)arg));
}
#define DB___bam_cadjust 56
typedef struct ___bam_cadjust_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    uint32_t indx;
    int32_t adjust;
    uint32_t opflags;
} __bam_cadjust_args;

extern DB_LOG_RECSPEC __bam_cadjust_desc[];
static inline int __bam_cadjust_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    db_pgno_t pgno, struct db_lsn *lsn, uint32_t indx, int32_t adjust,
                                    uint32_t opflags)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_cadjust, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                             __bam_cadjust_desc, pgno, lsn, indx, adjust, opflags));
}

static inline int __bam_cadjust_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                     __bam_cadjust_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_cadjust_desc, sizeof(__bam_cadjust_args),
                              (void **)arg));
}
#define DB___bam_cdel 57
typedef struct ___bam_cdel_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    uint32_t indx;
} __bam_cdel_args;

extern DB_LOG_RECSPEC __bam_cdel_desc[];
static inline int __bam_cdel_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                 db_pgno_t pgno, struct db_lsn *lsn, uint32_t indx)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_cdel, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*lsn) +
                                 sizeof(uint32_t),
                             __bam_cdel_desc, pgno, lsn, indx));
}

static inline int __bam_cdel_read(struct __env *env, struct db **dbpp, void *td, void *data, __bam_cdel_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_cdel_desc, sizeof(__bam_cdel_args),
                              (void **)arg));
}
#define DB___bam_repl 58
typedef struct ___bam_repl_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    uint32_t indx;
    uint32_t isdeleted;
    struct db_dbt orig;
    struct db_dbt repl;
    uint32_t prefix;
    uint32_t suffix;
} __bam_repl_args;

extern DB_LOG_RECSPEC __bam_repl_desc[];
static inline int __bam_repl_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                 db_pgno_t pgno, struct db_lsn *lsn, uint32_t indx, uint32_t isdeleted,
                                 const struct db_dbt *orig, const struct db_dbt *repl, uint32_t prefix, uint32_t suffix)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_repl, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(*lsn) + sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(orig) +
            LOG_DBT_SIZE(repl) + sizeof(uint32_t) + sizeof(uint32_t),
        __bam_repl_desc, pgno, lsn, indx, isdeleted, orig, repl, prefix, suffix));
}

static inline int __bam_repl_read(struct __env *env, struct db **dbpp, void *td, void *data, __bam_repl_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_repl_desc, sizeof(__bam_repl_args),
                              (void **)arg));
}
#define DB___bam_irep 67
typedef struct ___bam_irep_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    uint32_t indx;
    uint32_t ptype;
    struct db_dbt hdr;
    struct db_dbt data;
    struct db_dbt old;
} __bam_irep_args;

extern DB_LOG_RECSPEC __bam_irep_desc[];
static inline int __bam_irep_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                 db_pgno_t pgno, struct db_lsn *lsn, uint32_t indx, uint32_t ptype,
                                 const struct db_dbt *hdr, const struct db_dbt *data, const struct db_dbt *old)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_irep, 1,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(hdr) +
                                 LOG_DBT_SIZE(data) + LOG_DBT_SIZE(old),
                             __bam_irep_desc, pgno, lsn, indx, ptype, hdr, data, old));
}

static inline int __bam_irep_read(struct __env *env, struct db **dbpp, void *td, void *data, __bam_irep_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_irep_desc, sizeof(__bam_irep_args),
                              (void **)arg));
}
#define DB___bam_root 59
typedef struct ___bam_root_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t meta_pgno;
    db_pgno_t root_pgno;
    struct db_lsn meta_lsn;
} __bam_root_args;

extern DB_LOG_RECSPEC __bam_root_desc[];
static inline int __bam_root_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                 db_pgno_t meta_pgno, db_pgno_t root_pgno, struct db_lsn *meta_lsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_root, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(*meta_lsn),
                             __bam_root_desc, meta_pgno, root_pgno, meta_lsn));
}

static inline int __bam_root_read(struct __env *env, struct db **dbpp, void *td, void *data, __bam_root_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_root_desc, sizeof(__bam_root_args),
                              (void **)arg));
}
#define DB___bam_curadj 64
typedef struct ___bam_curadj_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_ca_mode mode;
    db_pgno_t from_pgno;
    db_pgno_t to_pgno;
    db_pgno_t left_pgno;
    uint32_t first_indx;
    uint32_t from_indx;
    uint32_t to_indx;
} __bam_curadj_args;

extern DB_LOG_RECSPEC __bam_curadj_desc[];
static inline int __bam_curadj_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   db_ca_mode mode, db_pgno_t from_pgno, db_pgno_t to_pgno,
                                   db_pgno_t left_pgno, uint32_t first_indx, uint32_t from_indx,
                                   uint32_t to_indx)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_curadj, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(uint32_t),
        __bam_curadj_desc, mode, from_pgno, to_pgno, left_pgno, first_indx, from_indx, to_indx));
}

static inline int __bam_curadj_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __bam_curadj_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_curadj_desc, sizeof(__bam_curadj_args),
                              (void **)arg));
}
#define DB___bam_rcuradj 65
typedef struct ___bam_rcuradj_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    ca_recno_arg mode;
    db_pgno_t root;
    db_recno_t recno;
    uint32_t order;
} __bam_rcuradj_args;

extern DB_LOG_RECSPEC __bam_rcuradj_desc[];
static inline int __bam_rcuradj_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    ca_recno_arg mode, db_pgno_t root, db_recno_t recno,
                                    uint32_t order)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___bam_rcuradj, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t),
                             __bam_rcuradj_desc, mode, root, recno, order));
}

static inline int __bam_rcuradj_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                     __bam_rcuradj_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_rcuradj_desc, sizeof(__bam_rcuradj_args),
                              (void **)arg));
}
#define DB___bam_relink_43 147
typedef struct ___bam_relink_43_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    db_pgno_t prev;
    struct db_lsn lsn_prev;
    db_pgno_t next;
    struct db_lsn lsn_next;
} __bam_relink_43_args;

extern DB_LOG_RECSPEC __bam_relink_43_desc[];
static inline int __bam_relink_43_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                       __bam_relink_43_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_relink_43_desc,
                              sizeof(__bam_relink_43_args), (void **)arg));
}
#define DB___bam_merge_44 148
typedef struct ___bam_merge_44_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    db_pgno_t npgno;
    struct db_lsn nlsn;
    struct db_dbt hdr;
    struct db_dbt data;
    struct db_dbt ind;
} __bam_merge_44_args;

extern DB_LOG_RECSPEC __bam_merge_44_desc[];
static inline int __bam_merge_44_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __bam_merge_44_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __bam_merge_44_desc, sizeof(__bam_merge_44_args),
                              (void **)arg));
}
#endif
