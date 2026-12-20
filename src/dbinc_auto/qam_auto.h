#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __qam_AUTO_H
#define __qam_AUTO_H
#ifdef HAVE_QUEUE
#include "dbinc/log.h"
#define DB___qam_incfirst 84
typedef struct ___qam_incfirst_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_recno_t recno;
    db_pgno_t meta_pgno;
} __qam_incfirst_args;

extern DB_LOG_RECSPEC __qam_incfirst_desc[];
static inline int __qam_incfirst_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                     db_recno_t recno, db_pgno_t meta_pgno)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___qam_incfirst, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                             __qam_incfirst_desc, recno, meta_pgno));
}

static inline int __qam_incfirst_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                      __qam_incfirst_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __qam_incfirst_desc, sizeof(__qam_incfirst_args),
                              (void **)arg));
}
#define DB___qam_mvptr 85
typedef struct ___qam_mvptr_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t fileid;
    db_recno_t old_first;
    db_recno_t new_first;
    db_recno_t old_cur;
    db_recno_t new_cur;
    struct db_lsn metalsn;
    db_pgno_t meta_pgno;
} __qam_mvptr_args;

extern DB_LOG_RECSPEC __qam_mvptr_desc[];
static inline int __qam_mvptr_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  uint32_t opcode, db_recno_t old_first, db_recno_t new_first,
                                  db_recno_t old_cur, db_recno_t new_cur, struct db_lsn *metalsn,
                                  db_pgno_t meta_pgno)
{
    return (__log_put_record(
        (dbp)->env, dbp, txnp, ret_lsnp, flags, DB___qam_mvptr, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(*metalsn) + sizeof(uint32_t),
        __qam_mvptr_desc, opcode, old_first, new_first, old_cur, new_cur, metalsn, meta_pgno));
}

static inline int __qam_mvptr_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                   __qam_mvptr_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __qam_mvptr_desc, sizeof(__qam_mvptr_args),
                              (void **)arg));
}
#define DB___qam_del 79
typedef struct ___qam_del_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn lsn;
    db_pgno_t pgno;
    uint32_t indx;
    db_recno_t recno;
} __qam_del_args;

extern DB_LOG_RECSPEC __qam_del_desc[];
static inline int __qam_del_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                struct db_lsn *lsn, db_pgno_t pgno, uint32_t indx, db_recno_t recno)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___qam_del, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(*lsn) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t),
                             __qam_del_desc, lsn, pgno, indx, recno));
}

static inline int __qam_del_read(struct __env *env, struct db **dbpp, void *td, void *data, __qam_del_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __qam_del_desc, sizeof(__qam_del_args),
                              (void **)arg));
}
#define DB___qam_add 80
typedef struct ___qam_add_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn lsn;
    db_pgno_t pgno;
    uint32_t indx;
    db_recno_t recno;
    struct db_dbt data;
    uint32_t vflag;
    struct db_dbt olddata;
} __qam_add_args;

extern DB_LOG_RECSPEC __qam_add_desc[];
static inline int __qam_add_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                struct db_lsn *lsn, db_pgno_t pgno, uint32_t indx, db_recno_t recno,
                                const struct db_dbt *data, uint32_t vflag, const struct db_dbt *olddata)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___qam_add, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(*lsn) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(data) +
                                 sizeof(uint32_t) + LOG_DBT_SIZE(olddata),
                             __qam_add_desc, lsn, pgno, indx, recno, data, vflag, olddata));
}

static inline int __qam_add_read(struct __env *env, struct db **dbpp, void *td, void *data, __qam_add_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __qam_add_desc, sizeof(__qam_add_args),
                              (void **)arg));
}
#define DB___qam_delext 83
typedef struct ___qam_delext_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn lsn;
    db_pgno_t pgno;
    uint32_t indx;
    db_recno_t recno;
    struct db_dbt data;
} __qam_delext_args;

extern DB_LOG_RECSPEC __qam_delext_desc[];
static inline int __qam_delext_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   struct db_lsn *lsn, db_pgno_t pgno, uint32_t indx, db_recno_t recno,
                                   const struct db_dbt *data)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___qam_delext, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(*lsn) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(data),
                             __qam_delext_desc, lsn, pgno, indx, recno, data));
}

static inline int __qam_delext_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                    __qam_delext_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __qam_delext_desc, sizeof(__qam_delext_args),
                              (void **)arg));
}
#endif /* HAVE_QUEUE */
#endif
