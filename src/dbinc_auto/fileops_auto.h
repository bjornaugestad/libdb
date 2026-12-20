#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __fop_AUTO_H
#define __fop_AUTO_H
#include "dbinc/log.h"
#define DB___fop_create_42 143
typedef struct ___fop_create_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt name;
    uint32_t appname;
    uint32_t mode;
} __fop_create_42_args;

extern DB_LOG_RECSPEC __fop_create_42_desc[];
static inline int __fop_create_42_read(struct __env *env, void *data, __fop_create_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_create_42_desc,
                              sizeof(__fop_create_42_args), (void **)arg));
}
#define DB___fop_create 143
typedef struct ___fop_create_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt name;
    struct db_dbt dirname;
    uint32_t appname;
    uint32_t mode;
} __fop_create_args;

extern DB_LOG_RECSPEC __fop_create_desc[];
static inline int __fop_create_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   const struct db_dbt *name, const struct db_dbt *dirname, uint32_t appname,
                                   uint32_t mode)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___fop_create, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 LOG_DBT_SIZE(name) + LOG_DBT_SIZE(dirname) + sizeof(uint32_t) +
                                 sizeof(uint32_t),
                             __fop_create_desc, name, dirname, appname, mode));
}

static inline int __fop_create_read(struct __env *env, void *data, __fop_create_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_create_desc, sizeof(__fop_create_args),
                              (void **)arg));
}
#define DB___fop_remove 144
typedef struct ___fop_remove_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt name;
    struct db_dbt fid;
    uint32_t appname;
} __fop_remove_args;

extern DB_LOG_RECSPEC __fop_remove_desc[];
static inline int __fop_remove_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   const struct db_dbt *name, const struct db_dbt *fid, uint32_t appname)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___fop_remove, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 LOG_DBT_SIZE(name) + LOG_DBT_SIZE(fid) + sizeof(uint32_t),
                             __fop_remove_desc, name, fid, appname));
}

static inline int __fop_remove_read(struct __env *env, void *data, __fop_remove_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_remove_desc, sizeof(__fop_remove_args),
                              (void **)arg));
}
#define DB___fop_write_42 145
typedef struct ___fop_write_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt name;
    uint32_t appname;
    uint32_t pgsize;
    db_pgno_t pageno;
    uint32_t offset;
    struct db_dbt page;
    uint32_t flag;
} __fop_write_42_args;

extern DB_LOG_RECSPEC __fop_write_42_desc[];
static inline int __fop_write_42_read(struct __env *env, void *data, __fop_write_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_write_42_desc,
                              sizeof(__fop_write_42_args), (void **)arg));
}
#define DB___fop_write 145
typedef struct ___fop_write_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt name;
    struct db_dbt dirname;
    uint32_t appname;
    uint32_t pgsize;
    db_pgno_t pageno;
    uint32_t offset;
    struct db_dbt page;
    uint32_t flag;
} __fop_write_args;

extern DB_LOG_RECSPEC __fop_write_desc[];
static inline int __fop_write_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                  const struct db_dbt *name, const struct db_dbt *dirname, uint32_t appname,
                                  uint32_t pgsize, db_pgno_t pageno, uint32_t offset,
                                  const struct db_dbt *page, uint32_t flag)
{
    return (__log_put_record(
        env, NULL, txnp, ret_lsnp, flags, DB___fop_write, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + LOG_DBT_SIZE(name) +
            LOG_DBT_SIZE(dirname) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
            sizeof(uint32_t) + LOG_DBT_SIZE(page) + sizeof(uint32_t),
        __fop_write_desc, name, dirname, appname, pgsize, pageno, offset, page, flag));
}

static inline int __fop_write_read(struct __env *env, void *data, __fop_write_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_write_desc, sizeof(__fop_write_args),
                              (void **)arg));
}
#define DB___fop_rename_42 146
#define DB___fop_rename_noundo_46 150
typedef struct ___fop_rename_42_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt oldname;
    struct db_dbt newname;
    struct db_dbt fileid;
    uint32_t appname;
} __fop_rename_42_args;

extern DB_LOG_RECSPEC __fop_rename_42_desc[];
static inline int __fop_rename_42_read(struct __env *env, void *data, __fop_rename_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_rename_42_desc,
                              sizeof(__fop_rename_42_args), (void **)arg));
}
extern DB_LOG_RECSPEC __fop_rename_noundo_46_desc[];
static inline int __fop_rename_noundo_46_read(struct __env *env, void *data, __fop_rename_42_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_rename_noundo_46_desc,
                              sizeof(__fop_rename_42_args), (void **)arg));
}
#define DB___fop_rename 146
#define DB___fop_rename_noundo 150
typedef struct ___fop_rename_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt oldname;
    struct db_dbt newname;
    struct db_dbt dirname;
    struct db_dbt fileid;
    uint32_t appname;
} __fop_rename_args;

extern DB_LOG_RECSPEC __fop_rename_desc[];
static inline int __fop_rename_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                   const struct db_dbt *oldname, const struct db_dbt *newname, const struct db_dbt *dirname,
                                   const struct db_dbt *fileid, uint32_t appname)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___fop_rename, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 LOG_DBT_SIZE(oldname) + LOG_DBT_SIZE(newname) +
                                 LOG_DBT_SIZE(dirname) + LOG_DBT_SIZE(fileid) + sizeof(uint32_t),
                             __fop_rename_desc, oldname, newname, dirname, fileid, appname));
}

static inline int __fop_rename_read(struct __env *env, void *data, __fop_rename_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_rename_desc, sizeof(__fop_rename_args),
                              (void **)arg));
}
extern DB_LOG_RECSPEC __fop_rename_noundo_desc[];
static inline int __fop_rename_noundo_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                          const struct db_dbt *oldname, const struct db_dbt *newname,
                                          const struct db_dbt *dirname, const struct db_dbt *fileid, uint32_t appname)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___fop_rename_noundo, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 LOG_DBT_SIZE(oldname) + LOG_DBT_SIZE(newname) +
                                 LOG_DBT_SIZE(dirname) + LOG_DBT_SIZE(fileid) + sizeof(uint32_t),
                             __fop_rename_noundo_desc, oldname, newname, dirname, fileid, appname));
}

static inline int __fop_rename_noundo_read(struct __env *env, void *data, __fop_rename_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_rename_noundo_desc,
                              sizeof(__fop_rename_args), (void **)arg));
}
#define DB___fop_file_remove 141
typedef struct ___fop_file_remove_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt real_fid;
    struct db_dbt tmp_fid;
    struct db_dbt name;
    uint32_t appname;
    uint32_t child;
} __fop_file_remove_args;

extern DB_LOG_RECSPEC __fop_file_remove_desc[];
static inline int __fop_file_remove_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                        const struct db_dbt *real_fid, const struct db_dbt *tmp_fid, const struct db_dbt *name,
                                        uint32_t appname, uint32_t child)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___fop_file_remove, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 LOG_DBT_SIZE(real_fid) + LOG_DBT_SIZE(tmp_fid) +
                                 LOG_DBT_SIZE(name) + sizeof(uint32_t) + sizeof(uint32_t),
                             __fop_file_remove_desc, real_fid, tmp_fid, name, appname, child));
}

static inline int __fop_file_remove_read(struct __env *env, void *data, __fop_file_remove_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __fop_file_remove_desc,
                              sizeof(__fop_file_remove_args), (void **)arg));
}
#endif
