#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __ham_AUTO_H
#define __ham_AUTO_H
#ifdef HAVE_HASH
#include "dbinc/log.h"
#define DB___ham_insdel 21
typedef struct ___ham_insdel_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t ndx;
    struct db_lsn pagelsn;
    uint32_t keytype;
    struct db_dbt key;
    uint32_t datatype;
    struct db_dbt data;
} __ham_insdel_args;

extern DB_LOG_RECSPEC __ham_insdel_desc[];
static inline int __ham_insdel_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   uint32_t opcode, db_pgno_t pgno, uint32_t ndx, struct db_lsn *pagelsn,
                                   uint32_t keytype, const struct db_dbt *key, uint32_t datatype,
                                   const struct db_dbt *data)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_insdel, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*pagelsn) + sizeof(uint32_t) +
            LOG_DBT_SIZE(key) + sizeof(uint32_t) + LOG_DBT_SIZE(data),
        __ham_insdel_desc, opcode, pgno, ndx, pagelsn, keytype, key, datatype, data));
}

static inline int __ham_insdel_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __ham_insdel_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_insdel_desc, sizeof(__ham_insdel_args),
                              (void **)arg));
}
#define DB___ham_insdel_42 21
typedef struct ___ham_insdel_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t ndx;
    struct db_lsn pagelsn;
    struct db_dbt key;
    struct db_dbt data;
} __ham_insdel_42_args;

extern DB_LOG_RECSPEC __ham_insdel_42_desc[];
static inline int __ham_insdel_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                       __ham_insdel_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_insdel_42_desc,
                              sizeof(__ham_insdel_42_args), (void **)arg));
}
#define DB___ham_newpage 22
typedef struct ___ham_newpage_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_pgno_t prev_pgno;
    struct db_lsn prevlsn;
    db_pgno_t new_pgno;
    struct db_lsn pagelsn;
    db_pgno_t next_pgno;
    struct db_lsn nextlsn;
} __ham_newpage_args;

extern DB_LOG_RECSPEC __ham_newpage_desc[];
static inline int __ham_newpage_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    uint32_t opcode, db_pgno_t prev_pgno, struct db_lsn *prevlsn,
                                    db_pgno_t new_pgno, struct db_lsn *pagelsn, db_pgno_t next_pgno,
                                    struct db_lsn *nextlsn)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_newpage, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(*prevlsn) + sizeof(uint32_t) + sizeof(*pagelsn) +
            sizeof(uint32_t) + sizeof(*nextlsn),
        __ham_newpage_desc, opcode, prev_pgno, prevlsn, new_pgno, pagelsn, next_pgno, nextlsn));
}

static inline int __ham_newpage_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                     __ham_newpage_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_newpage_desc, sizeof(__ham_newpage_args),
                              (void **)arg));
}
#define DB___ham_splitdata 24
typedef struct ___ham_splitdata_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    uint32_t opcode;
    db_pgno_t pgno;
    struct db_dbt pageimage;
    struct db_lsn pagelsn;
} __ham_splitdata_args;

extern DB_LOG_RECSPEC __ham_splitdata_desc[];
static inline int __ham_splitdata_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                      uint32_t opcode, db_pgno_t pgno, const struct db_dbt *pageimage,
                                      struct db_lsn *pagelsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_splitdata, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 LOG_DBT_SIZE(pageimage) + sizeof(*pagelsn),
                             __ham_splitdata_desc, opcode, pgno, pageimage, pagelsn));
}

static inline int __ham_splitdata_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                       __ham_splitdata_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_splitdata_desc,
                              sizeof(__ham_splitdata_args), (void **)arg));
}
#define DB___ham_replace 25
typedef struct ___ham_replace_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t ndx;
    struct db_lsn pagelsn;
    int32_t off;
    uint32_t oldtype;
    struct db_dbt olditem;
    uint32_t newtype;
    struct db_dbt newitem;
} __ham_replace_args;

extern DB_LOG_RECSPEC __ham_replace_desc[];
static inline int __ham_replace_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    db_pgno_t pgno, uint32_t ndx, struct db_lsn *pagelsn, int32_t off,
                                    uint32_t oldtype, const struct db_dbt *olditem, uint32_t newtype,
                                    const struct db_dbt *newitem)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_replace, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(*pagelsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            LOG_DBT_SIZE(olditem) + sizeof(uint32_t) + LOG_DBT_SIZE(newitem),
        __ham_replace_desc, pgno, ndx, pagelsn, off, oldtype, olditem, newtype, newitem));
}

static inline int __ham_replace_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                     __ham_replace_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_replace_desc, sizeof(__ham_replace_args),
                              (void **)arg));
}
#define DB___ham_replace_42 25
typedef struct ___ham_replace_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t ndx;
    struct db_lsn pagelsn;
    int32_t off;
    struct db_dbt olditem;
    struct db_dbt newitem;
    uint32_t makedup;
} __ham_replace_42_args;

extern DB_LOG_RECSPEC __ham_replace_42_desc[];
static inline int __ham_replace_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                        __ham_replace_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_replace_42_desc,
                              sizeof(__ham_replace_42_args), (void **)arg));
}
#define DB___ham_copypage 28
typedef struct ___ham_copypage_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_lsn pagelsn;
    db_pgno_t next_pgno;
    struct db_lsn nextlsn;
    db_pgno_t nnext_pgno;
    struct db_lsn nnextlsn;
    struct db_dbt page;
} __ham_copypage_args;

extern DB_LOG_RECSPEC __ham_copypage_desc[];
static inline int __ham_copypage_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                     db_pgno_t pgno, struct db_lsn *pagelsn, db_pgno_t next_pgno,
                                     struct db_lsn *nextlsn, db_pgno_t nnext_pgno, struct db_lsn *nnextlsn,
                                     const struct db_dbt *page)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_copypage, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(*pagelsn) + sizeof(uint32_t) + sizeof(*nextlsn) + sizeof(uint32_t) +
            sizeof(*nnextlsn) + LOG_DBT_SIZE(page),
        __ham_copypage_desc, pgno, pagelsn, next_pgno, nextlsn, nnext_pgno, nnextlsn, page));
}

static inline int __ham_copypage_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __ham_copypage_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_copypage_desc, sizeof(__ham_copypage_args),
                              (void **)arg));
}
#define DB___ham_metagroup_42 29
typedef struct ___ham_metagroup_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    uint32_t bucket;
    db_pgno_t mmpgno;
    struct db_lsn mmetalsn;
    db_pgno_t mpgno;
    struct db_lsn metalsn;
    db_pgno_t pgno;
    struct db_lsn pagelsn;
    uint32_t newalloc;
} __ham_metagroup_42_args;

extern DB_LOG_RECSPEC __ham_metagroup_42_desc[];
static inline int __ham_metagroup_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                          __ham_metagroup_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_metagroup_42_desc,
                              sizeof(__ham_metagroup_42_args), (void **)arg));
}
#define DB___ham_metagroup 29
typedef struct ___ham_metagroup_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    uint32_t bucket;
    db_pgno_t mmpgno;
    struct db_lsn mmetalsn;
    db_pgno_t mpgno;
    struct db_lsn metalsn;
    db_pgno_t pgno;
    struct db_lsn pagelsn;
    uint32_t newalloc;
    db_pgno_t last_pgno;
} __ham_metagroup_args;

extern DB_LOG_RECSPEC __ham_metagroup_desc[];
static inline int __ham_metagroup_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                      uint32_t bucket, db_pgno_t mmpgno, struct db_lsn *mmetalsn,
                                      db_pgno_t mpgno, struct db_lsn *metalsn, db_pgno_t pgno,
                                      struct db_lsn *pagelsn, uint32_t newalloc, db_pgno_t last_pgno)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_metagroup, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(*mmetalsn) + sizeof(uint32_t) + sizeof(*metalsn) +
            sizeof(uint32_t) + sizeof(*pagelsn) + sizeof(uint32_t) + sizeof(uint32_t),
        __ham_metagroup_desc, bucket, mmpgno, mmetalsn, mpgno, metalsn, pgno, pagelsn, newalloc,
        last_pgno));
}

static inline int __ham_metagroup_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                       __ham_metagroup_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_metagroup_desc,
                              sizeof(__ham_metagroup_args), (void **)arg));
}
#define DB___ham_groupalloc_42 32
typedef struct ___ham_groupalloc_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn meta_lsn;
    db_pgno_t start_pgno;
    uint32_t num;
    db_pgno_t free;
} __ham_groupalloc_42_args;

extern DB_LOG_RECSPEC __ham_groupalloc_42_desc[];
static inline int __ham_groupalloc_42_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                           __ham_groupalloc_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_groupalloc_42_desc,
                              sizeof(__ham_groupalloc_42_args), (void **)arg));
}
#define DB___ham_groupalloc 32
typedef struct ___ham_groupalloc_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn meta_lsn;
    db_pgno_t start_pgno;
    uint32_t num;
    db_pgno_t unused;
    db_pgno_t last_pgno;
} __ham_groupalloc_args;

extern DB_LOG_RECSPEC __ham_groupalloc_desc[];
static inline int __ham_groupalloc_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                       struct db_lsn *meta_lsn, db_pgno_t start_pgno, uint32_t num,
                                       db_pgno_t unused, db_pgno_t last_pgno)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_groupalloc, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(*meta_lsn) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                             __ham_groupalloc_desc, meta_lsn, start_pgno, num, unused, last_pgno));
}

static inline int __ham_groupalloc_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                        __ham_groupalloc_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_groupalloc_desc,
                              sizeof(__ham_groupalloc_args), (void **)arg));
}
#define DB___ham_changeslot 35
typedef struct ___ham_changeslot_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn meta_lsn;
    uint32_t slot;
    db_pgno_t old;
    db_pgno_t new;
} __ham_changeslot_args;

extern DB_LOG_RECSPEC __ham_changeslot_desc[];
static inline int __ham_changeslot_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                       struct db_lsn *meta_lsn, uint32_t slot, db_pgno_t old,
                                       db_pgno_t new)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_changeslot, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(*meta_lsn) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t),
                             __ham_changeslot_desc, meta_lsn, slot, old, new));
}

static inline int __ham_changeslot_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                        __ham_changeslot_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_changeslot_desc,
                              sizeof(__ham_changeslot_args), (void **)arg));
}
#define DB___ham_contract 37
typedef struct ___ham_contract_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t meta;
    struct db_lsn meta_lsn;
    uint32_t bucket;
    db_pgno_t pgno;
} __ham_contract_args;

extern DB_LOG_RECSPEC __ham_contract_desc[];
static inline int __ham_contract_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                     db_pgno_t meta, struct db_lsn *meta_lsn, uint32_t bucket,
                                     db_pgno_t pgno)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_contract, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(*meta_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t),
                             __ham_contract_desc, meta, meta_lsn, bucket, pgno));
}

static inline int __ham_contract_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __ham_contract_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_contract_desc, sizeof(__ham_contract_args),
                              (void **)arg));
}
#define DB___ham_curadj 33
typedef struct ___ham_curadj_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t indx;
    uint32_t len;
    uint32_t dup_off;
    int add;
    int is_dup;
    uint32_t order;
} __ham_curadj_args;

extern DB_LOG_RECSPEC __ham_curadj_desc[];
static inline int __ham_curadj_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   db_pgno_t pgno, uint32_t indx, uint32_t len, uint32_t dup_off,
                                   int add, int is_dup, uint32_t order)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_curadj, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t),
                             __ham_curadj_desc, pgno, indx, len, dup_off, add, is_dup, order));
}

static inline int __ham_curadj_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __ham_curadj_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_curadj_desc, sizeof(__ham_curadj_args),
                              (void **)arg));
}
#define DB___ham_chgpg 34
typedef struct ___ham_chgpg_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_ham_mode mode;
    db_pgno_t old_pgno;
    db_pgno_t new_pgno;
    uint32_t old_indx;
    uint32_t new_indx;
} __ham_chgpg_args;

extern DB_LOG_RECSPEC __ham_chgpg_desc[];
static inline int __ham_chgpg_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  db_ham_mode mode, db_pgno_t old_pgno, db_pgno_t new_pgno,
                                  uint32_t old_indx, uint32_t new_indx)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___ham_chgpg, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                             __ham_chgpg_desc, mode, old_pgno, new_pgno, old_indx, new_indx));
}

static inline int __ham_chgpg_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                   __ham_chgpg_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __ham_chgpg_desc, sizeof(__ham_chgpg_args),
                              (void **)arg));
}
#endif /* HAVE_HASH */
#endif
