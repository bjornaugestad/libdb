#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __txn_AUTO_H
#define __txn_AUTO_H
#include "dbinc/log.h"
#define DB___txn_regop_42 10
typedef struct ___txn_regop_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t timestamp;
    struct db_dbt locks;
} __txn_regop_42_args;

extern DB_LOG_RECSPEC __txn_regop_42_desc[];
static inline int __txn_regop_42_read(struct __env *env, void *data, __txn_regop_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_regop_42_desc,
                              sizeof(__txn_regop_42_args), (void **)arg));
}
#define DB___txn_regop 10
typedef struct ___txn_regop_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    int32_t timestamp;
    uint32_t envid;
    struct db_dbt locks;
} __txn_regop_args;

extern DB_LOG_RECSPEC __txn_regop_desc[];
static inline int __txn_regop_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  uint32_t opcode, int32_t timestamp, uint32_t envid,
                                  const struct db_dbt *locks)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___txn_regop, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 LOG_DBT_SIZE(locks),
                             __txn_regop_desc, opcode, timestamp, envid, locks));
}

static inline int __txn_regop_read(struct __env *env, void *data, __txn_regop_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_regop_desc, sizeof(__txn_regop_args),
                              (void **)arg));
}
#define DB___txn_ckp_42 11
typedef struct ___txn_ckp_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_lsn ckp_lsn;
    struct db_lsn last_ckp;
    int32_t timestamp;
    uint32_t rep_gen;
} __txn_ckp_42_args;

extern DB_LOG_RECSPEC __txn_ckp_42_desc[];
static inline int __txn_ckp_42_read(struct __env *env, void *data, __txn_ckp_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_ckp_42_desc, sizeof(__txn_ckp_42_args),
                              (void **)arg));
}
#define DB___txn_ckp 11
typedef struct ___txn_ckp_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_lsn ckp_lsn;
    struct db_lsn last_ckp;
    int32_t timestamp;
    uint32_t envid;
    uint32_t spare;
} __txn_ckp_args;

extern DB_LOG_RECSPEC __txn_ckp_desc[];
static inline int __txn_ckp_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                struct db_lsn *ckp_lsn, struct db_lsn *last_ckp, int32_t timestamp,
                                uint32_t envid, uint32_t spare)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___txn_ckp, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(*ckp_lsn) + sizeof(*last_ckp) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t),
                             __txn_ckp_desc, ckp_lsn, last_ckp, timestamp, envid, spare));
}

static inline int __txn_ckp_read(struct __env *env, void *data, __txn_ckp_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_ckp_desc, sizeof(__txn_ckp_args),
                              (void **)arg));
}
#define DB___txn_child 12
typedef struct ___txn_child_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t child;
    struct db_lsn c_lsn;
} __txn_child_args;

extern DB_LOG_RECSPEC __txn_child_desc[];
static inline int __txn_child_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  uint32_t child, struct db_lsn *c_lsn)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___txn_child, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(*c_lsn),
                             __txn_child_desc, child, c_lsn));
}

static inline int __txn_child_read(struct __env *env, void *data, __txn_child_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_child_desc, sizeof(__txn_child_args),
                              (void **)arg));
}
#define DB___txn_xa_regop_42 13
typedef struct ___txn_xa_regop_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    struct db_dbt xid;
    int32_t formatID;
    uint32_t gtrid;
    uint32_t bqual;
    struct db_lsn begin_lsn;
    struct db_dbt locks;
} __txn_xa_regop_42_args;

extern DB_LOG_RECSPEC __txn_xa_regop_42_desc[];
static inline int __txn_xa_regop_42_read(struct __env *env, void *data, __txn_xa_regop_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_xa_regop_42_desc,
                              sizeof(__txn_xa_regop_42_args), (void **)arg));
}
#define DB___txn_prepare 13
typedef struct ___txn_prepare_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    struct db_dbt gid;
    struct db_lsn begin_lsn;
    struct db_dbt locks;
} __txn_prepare_args;

extern DB_LOG_RECSPEC __txn_prepare_desc[];
static inline int __txn_prepare_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    uint32_t opcode, const struct db_dbt *gid, struct db_lsn *begin_lsn,
                                    const struct db_dbt *locks)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___txn_prepare, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + LOG_DBT_SIZE(gid) + sizeof(*begin_lsn) +
                                 LOG_DBT_SIZE(locks),
                             __txn_prepare_desc, opcode, gid, begin_lsn, locks));
}

static inline int __txn_prepare_read(struct __env *env, void *data, __txn_prepare_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_prepare_desc, sizeof(__txn_prepare_args),
                              (void **)arg));
}
#define DB___txn_recycle 14
typedef struct ___txn_recycle_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t min;
    uint32_t max;
} __txn_recycle_args;

extern DB_LOG_RECSPEC __txn_recycle_desc[];
static inline int __txn_recycle_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    uint32_t min, uint32_t max)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___txn_recycle, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t),
                             __txn_recycle_desc, min, max));
}

static inline int __txn_recycle_read(struct __env *env, void *data, __txn_recycle_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __txn_recycle_desc, sizeof(__txn_recycle_args),
                              (void **)arg));
}
#endif
