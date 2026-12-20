#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __dbreg_AUTO_H
#define __dbreg_AUTO_H
#include "dbinc/log.h"
#define DB___dbreg_register 2
typedef struct ___dbreg_register_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t opcode;
    struct db_dbt name;
    struct db_dbt uid;
    int32_t fileid;
    DBTYPE ftype;
    db_pgno_t meta_pgno;
    uint32_t id;
} __dbreg_register_args;

extern DB_LOG_RECSPEC __dbreg_register_desc[];
static inline int __dbreg_register_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                       uint32_t opcode, const struct db_dbt *name, const struct db_dbt *uid,
                                       int32_t fileid, DBTYPE ftype, db_pgno_t meta_pgno,
                                       uint32_t id)
{
    return (
        __log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___dbreg_register, 0,
                         sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) + sizeof(uint32_t) +
                             LOG_DBT_SIZE(name) + LOG_DBT_SIZE(uid) + sizeof(uint32_t) +
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                         __dbreg_register_desc, opcode, name, uid, fileid, ftype, meta_pgno, id));
}

static inline int __dbreg_register_read(struct __env *env, void *data, __dbreg_register_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __dbreg_register_desc,
                              sizeof(__dbreg_register_args), (void **)arg));
}
#endif
