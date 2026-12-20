#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __db_AUTO_H
#define __db_AUTO_H
#include "dbinc/log.h"
#define DB___db_addrem 41
typedef struct ___db_addrem_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t indx;
    uint32_t nbytes;
    struct db_dbt hdr;
    struct db_dbt dbt;
    struct db_lsn pagelsn;
} __db_addrem_args;

extern DB_LOG_RECSPEC __db_addrem_desc[];
static inline int __db_addrem_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  uint32_t opcode, db_pgno_t pgno, uint32_t indx, uint32_t nbytes,
                                  const struct db_dbt *hdr, const struct db_dbt *dbt, struct db_lsn *pagelsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_addrem, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(hdr) +
                                 LOG_DBT_SIZE(dbt) + sizeof(*pagelsn),
                             __db_addrem_desc, opcode, pgno, indx, nbytes, hdr, dbt, pagelsn));
}

static inline int __db_addrem_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                   __db_addrem_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_addrem_desc, sizeof(__db_addrem_args),
                              (void **)arg));
}
#define DB___db_addrem_42 41
typedef struct ___db_addrem_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t indx;
    uint32_t nbytes;
    struct db_dbt hdr;
    struct db_dbt dbt;
    struct db_lsn pagelsn;
} __db_addrem_42_args;

extern DB_LOG_RECSPEC __db_addrem_42_desc[];
static inline int __db_addrem_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __db_addrem_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_addrem_42_desc, sizeof(__db_addrem_42_args),
                              (void **)arg));
}
#define DB___db_big 43
typedef struct ___db_big_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t pgno;
    db_pgno_t prev_pgno;
    db_pgno_t next_pgno;
    struct db_dbt dbt;
    struct db_lsn pagelsn;
    struct db_lsn prevlsn;
    struct db_lsn nextlsn;
} __db_big_args;

extern DB_LOG_RECSPEC __db_big_desc[];
static inline int __db_big_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                               uint32_t opcode, db_pgno_t pgno, db_pgno_t prev_pgno,
                               db_pgno_t next_pgno, const struct db_dbt *dbt, struct db_lsn *pagelsn,
                               struct db_lsn *prevlsn, struct db_lsn *nextlsn)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_big, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(dbt) +
            sizeof(*pagelsn) + sizeof(*prevlsn) + sizeof(*nextlsn),
        __db_big_desc, opcode, pgno, prev_pgno, next_pgno, dbt, pagelsn, prevlsn, nextlsn));
}

static inline int __db_big_read(struct __env *env, struct db **dbpp, void *td, void *data, __db_big_args **arg)
{
    *arg = NULL;
    return (
        __log_read_record(env, dbpp, td, data, __db_big_desc, sizeof(__db_big_args), (void **)arg));
}
#define DB___db_big_42 43
typedef struct ___db_big_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t pgno;
    db_pgno_t prev_pgno;
    db_pgno_t next_pgno;
    struct db_dbt dbt;
    struct db_lsn pagelsn;
    struct db_lsn prevlsn;
    struct db_lsn nextlsn;
} __db_big_42_args;

extern DB_LOG_RECSPEC __db_big_42_desc[];
static inline int __db_big_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                   __db_big_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_big_42_desc, sizeof(__db_big_42_args),
                              (void **)arg));
}
#define DB___db_ovref 44
typedef struct ___db_ovref_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    int32_t adjust;
    struct db_lsn lsn;
} __db_ovref_args;

extern DB_LOG_RECSPEC __db_ovref_desc[];
static inline int __db_ovref_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                 db_pgno_t pgno, int32_t adjust, struct db_lsn *lsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_ovref, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(*lsn),
                             __db_ovref_desc, pgno, adjust, lsn));
}

static inline int __db_ovref_read(struct __env *env, struct db **dbpp, void *td, void *data, __db_ovref_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_ovref_desc, sizeof(__db_ovref_args),
                              (void **)arg));
}
#define DB___db_relink_42 45
typedef struct ___db_relink_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    db_pgno_t prev;
    struct db_lsn lsn_prev;
    db_pgno_t next;
    struct db_lsn lsn_next;
} __db_relink_42_args;

extern DB_LOG_RECSPEC __db_relink_42_desc[];
static inline int __db_relink_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __db_relink_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_relink_42_desc, sizeof(__db_relink_42_args),
                              (void **)arg));
}
#define DB___db_debug 47
typedef struct ___db_debug_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt op;
    int32_t fileid;
    struct db_dbt key;
    struct db_dbt data;
    uint32_t arg_flags;
} __db_debug_args;

extern DB_LOG_RECSPEC __db_debug_desc[];
static inline int __db_debug_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                 const struct db_dbt *op, int32_t fileid, const struct db_dbt *key, const struct db_dbt *data,
                                 uint32_t arg_flags)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___db_debug, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 LOG_DBT_SIZE(op) + sizeof(uint32_t) + LOG_DBT_SIZE(key) +
                                 LOG_DBT_SIZE(data) + sizeof(uint32_t),
                             __db_debug_desc, op, fileid, key, data, arg_flags));
}

static inline int __db_debug_read(struct __env *env, void *data, __db_debug_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __db_debug_desc, sizeof(__db_debug_args),
                              (void **)arg));
}
#define DB___db_noop 48
typedef struct ___db_noop_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn prevlsn;
} __db_noop_args;

extern DB_LOG_RECSPEC __db_noop_desc[];
static inline int __db_noop_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                db_pgno_t pgno, struct db_lsn *prevlsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_noop, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*prevlsn),
                             __db_noop_desc, pgno, prevlsn));
}

static inline int __db_noop_read(struct __env *env, struct db **dbpp, void *td, void *data, __db_noop_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_noop_desc, sizeof(__db_noop_args),
                              (void **)arg));
}
#define DB___db_pg_alloc_42 49
typedef struct ___db_pg_alloc_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn meta_lsn;
    db_pgno_t meta_pgno;
    struct db_lsn page_lsn;
    db_pgno_t pgno;
    uint32_t ptype;
    db_pgno_t next;
} __db_pg_alloc_42_args;

extern DB_LOG_RECSPEC __db_pg_alloc_42_desc[];
static inline int __db_pg_alloc_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                        __db_pg_alloc_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_alloc_42_desc,
                              sizeof(__db_pg_alloc_42_args), (void **)arg));
}
#define DB___db_pg_alloc 49
typedef struct ___db_pg_alloc_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn meta_lsn;
    db_pgno_t meta_pgno;
    struct db_lsn page_lsn;
    db_pgno_t pgno;
    uint32_t ptype;
    db_pgno_t next;
    db_pgno_t last_pgno;
} __db_pg_alloc_args;

extern DB_LOG_RECSPEC __db_pg_alloc_desc[];
static inline int __db_pg_alloc_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    struct db_lsn *meta_lsn, db_pgno_t meta_pgno, struct db_lsn *page_lsn,
                                    db_pgno_t pgno, uint32_t ptype, db_pgno_t next,
                                    db_pgno_t last_pgno)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_pg_alloc, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) +
            sizeof(*meta_lsn) + sizeof(uint32_t) + sizeof(*page_lsn) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
        __db_pg_alloc_desc, meta_lsn, meta_pgno, page_lsn, pgno, ptype, next, last_pgno));
}

static inline int __db_pg_alloc_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                     __db_pg_alloc_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_alloc_desc, sizeof(__db_pg_alloc_args),
                              (void **)arg));
}
#define DB___db_pg_free_42 50
typedef struct ___db_pg_free_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn meta_lsn;
    db_pgno_t meta_pgno;
    struct db_dbt header;
    db_pgno_t next;
} __db_pg_free_42_args;

extern DB_LOG_RECSPEC __db_pg_free_42_desc[];
static inline int __db_pg_free_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                       __db_pg_free_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_free_42_desc,
                              sizeof(__db_pg_free_42_args), (void **)arg));
}
#define DB___db_pg_free 50
typedef struct ___db_pg_free_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn meta_lsn;
    db_pgno_t meta_pgno;
    struct db_dbt header;
    db_pgno_t next;
    db_pgno_t last_pgno;
} __db_pg_free_args;

extern DB_LOG_RECSPEC __db_pg_free_desc[];
static inline int __db_pg_free_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   db_pgno_t pgno, struct db_lsn *meta_lsn, db_pgno_t meta_pgno,
                                   const struct db_dbt *header, db_pgno_t next, db_pgno_t last_pgno)
{
    return (
        __log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_pg_free, 0,
                         sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) +
                             sizeof(uint32_t) + sizeof(*meta_lsn) + sizeof(uint32_t) +
                             LOG_DBT_SIZE(header) + sizeof(uint32_t) + sizeof(uint32_t),
                         __db_pg_free_desc, pgno, meta_lsn, meta_pgno, header, next, last_pgno));
}

static inline int __db_pg_free_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __db_pg_free_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_free_desc, sizeof(__db_pg_free_args),
                              (void **)arg));
}
#define DB___db_cksum 51
typedef struct ___db_cksum_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
} __db_cksum_args;

extern DB_LOG_RECSPEC __db_cksum_desc[];
static inline int __db_cksum_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___db_cksum, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn),
                             __db_cksum_desc));
}

static inline int __db_cksum_read(struct __env *env, void *data, __db_cksum_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __db_cksum_desc, sizeof(__db_cksum_args),
                              (void **)arg));
}
#define DB___db_pg_freedata_42 52
typedef struct ___db_pg_freedata_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn meta_lsn;
    db_pgno_t meta_pgno;
    struct db_dbt header;
    db_pgno_t next;
    struct db_dbt data;
} __db_pg_freedata_42_args;

extern DB_LOG_RECSPEC __db_pg_freedata_42_desc[];
static inline int __db_pg_freedata_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                           __db_pg_freedata_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_freedata_42_desc,
                              sizeof(__db_pg_freedata_42_args), (void **)arg));
}
#define DB___db_pg_freedata 52
typedef struct ___db_pg_freedata_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn meta_lsn;
    db_pgno_t meta_pgno;
    struct db_dbt header;
    db_pgno_t next;
    db_pgno_t last_pgno;
    struct db_dbt data;
} __db_pg_freedata_args;

extern DB_LOG_RECSPEC __db_pg_freedata_desc[];
static inline int __db_pg_freedata_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                       db_pgno_t pgno, struct db_lsn *meta_lsn, db_pgno_t meta_pgno,
                                       const struct db_dbt *header, db_pgno_t next, db_pgno_t last_pgno,
                                       const struct db_dbt *data)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_pg_freedata, 1,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(*meta_lsn) + sizeof(uint32_t) + LOG_DBT_SIZE(header) + sizeof(uint32_t) +
            sizeof(uint32_t) + LOG_DBT_SIZE(data),
        __db_pg_freedata_desc, pgno, meta_lsn, meta_pgno, header, next, last_pgno, data));
}

static inline int __db_pg_freedata_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                        __db_pg_freedata_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_freedata_desc,
                              sizeof(__db_pg_freedata_args), (void **)arg));
}
#define DB___db_pg_init 60
typedef struct ___db_pg_init_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_dbt header;
    struct db_dbt data;
} __db_pg_init_args;

extern DB_LOG_RECSPEC __db_pg_init_desc[];
static inline int __db_pg_init_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   db_pgno_t pgno, const struct db_dbt *header, const struct db_dbt *data)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_pg_init, 1,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(header) +
                                 LOG_DBT_SIZE(data),
                             __db_pg_init_desc, pgno, header, data));
}

static inline int __db_pg_init_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __db_pg_init_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_init_desc, sizeof(__db_pg_init_args),
                              (void **)arg));
}
#define DB___db_pg_sort_44 61
typedef struct ___db_pg_sort_44_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t meta;
    struct db_lsn meta_lsn;
    db_pgno_t last_free;
    struct db_lsn last_lsn;
    db_pgno_t last_pgno;
    struct db_dbt list;
} __db_pg_sort_44_args;

extern DB_LOG_RECSPEC __db_pg_sort_44_desc[];
static inline int __db_pg_sort_44_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                       __db_pg_sort_44_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_sort_44_desc,
                              sizeof(__db_pg_sort_44_args), (void **)arg));
}
#define DB___db_pg_trunc 66
typedef struct ___db_pg_trunc_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t meta;
    struct db_lsn meta_lsn;
    db_pgno_t last_free;
    struct db_lsn last_lsn;
    db_pgno_t next_free;
    db_pgno_t last_pgno;
    struct db_dbt list;
} __db_pg_trunc_args;

extern DB_LOG_RECSPEC __db_pg_trunc_desc[];
static inline int __db_pg_trunc_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    db_pgno_t meta, struct db_lsn *meta_lsn, db_pgno_t last_free,
                                    struct db_lsn *last_lsn, db_pgno_t next_free, db_pgno_t last_pgno,
                                    const struct db_dbt *list)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_pg_trunc, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(*meta_lsn) + sizeof(uint32_t) + sizeof(*last_lsn) + sizeof(uint32_t) +
            sizeof(uint32_t) + LOG_DBT_SIZE(list),
        __db_pg_trunc_desc, meta, meta_lsn, last_free, last_lsn, next_free, last_pgno, list));
}

static inline int __db_pg_trunc_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                     __db_pg_trunc_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pg_trunc_desc, sizeof(__db_pg_trunc_args),
                              (void **)arg));
}
#define DB___db_realloc 36
typedef struct ___db_realloc_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t prev_pgno;
    struct db_lsn page_lsn;
    db_pgno_t next_free;
    uint32_t ptype;
    struct db_dbt list;
} __db_realloc_args;

extern DB_LOG_RECSPEC __db_realloc_desc[];
static inline int __db_realloc_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   db_pgno_t prev_pgno, struct db_lsn *page_lsn, db_pgno_t next_free,
                                   uint32_t ptype, const struct db_dbt *list)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_realloc, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*page_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(list),
                             __db_realloc_desc, prev_pgno, page_lsn, next_free, ptype, list));
}

static inline int __db_realloc_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __db_realloc_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_realloc_desc, sizeof(__db_realloc_args),
                              (void **)arg));
}
#define DB___db_relink 147
typedef struct ___db_relink_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    db_pgno_t new_pgno;
    db_pgno_t prev_pgno;
    struct db_lsn lsn_prev;
    db_pgno_t next_pgno;
    struct db_lsn lsn_next;
} __db_relink_args;

extern DB_LOG_RECSPEC __db_relink_desc[];
static inline int __db_relink_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  db_pgno_t pgno, db_pgno_t new_pgno, db_pgno_t prev_pgno,
                                  struct db_lsn *lsn_prev, db_pgno_t next_pgno, struct db_lsn *lsn_next)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_relink, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*lsn_prev) + sizeof(uint32_t) +
            sizeof(*lsn_next),
        __db_relink_desc, pgno, new_pgno, prev_pgno, lsn_prev, next_pgno, lsn_next));
}

static inline int __db_relink_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                   __db_relink_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_relink_desc, sizeof(__db_relink_args),
                              (void **)arg));
}
#define DB___db_merge 148
typedef struct ___db_merge_args {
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
    int32_t pg_copy;
} __db_merge_args;

extern DB_LOG_RECSPEC __db_merge_desc[];
static inline int __db_merge_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                 db_pgno_t pgno, struct db_lsn *lsn, db_pgno_t npgno, struct db_lsn *nlsn,
                                 const struct db_dbt *hdr, const struct db_dbt *data, int32_t pg_copy)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_merge, 1,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*lsn) +
                                 sizeof(uint32_t) + sizeof(*nlsn) + LOG_DBT_SIZE(hdr) +
                                 LOG_DBT_SIZE(data) + sizeof(uint32_t),
                             __db_merge_desc, pgno, lsn, npgno, nlsn, hdr, data, pg_copy));
}

static inline int __db_merge_read(struct __env *env, struct db **dbpp, void *td, void *data, __db_merge_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_merge_desc, sizeof(__db_merge_args),
                              (void **)arg));
}
#define DB___db_pgno 149
typedef struct ___db_pgno_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn lsn;
    uint32_t indx;
    db_pgno_t opgno;
    db_pgno_t npgno;
} __db_pgno_args;

extern DB_LOG_RECSPEC __db_pgno_desc[];
static inline int __db_pgno_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                db_pgno_t pgno, struct db_lsn *lsn, uint32_t indx, db_pgno_t opgno,
                                db_pgno_t npgno)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___db_pgno, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                             __db_pgno_desc, pgno, lsn, indx, opgno, npgno));
}

static inline int __db_pgno_read(struct __env *env, struct db **dbpp, void *td, void *data, __db_pgno_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __db_pgno_desc, sizeof(__db_pgno_args),
                              (void **)arg));
}
#endif
