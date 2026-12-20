#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __repmgr_AUTO_H
#define __repmgr_AUTO_H
#ifdef HAVE_REPLICATION_THREADS
#include "dbinc/log.h"
#define DB___repmgr_member 200
typedef struct ___repmgr_member_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    uint32_t version;
    uint32_t prev_status;
    uint32_t status;
    struct db_dbt host;
    uint32_t port;
} __repmgr_member_args;

extern DB_LOG_RECSPEC __repmgr_member_desc[];
static inline int __repmgr_member_log(struct __env *env, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                      uint32_t version, uint32_t prev_status, uint32_t status,
                                      const struct db_dbt *host, uint32_t port)
{
    return (__log_put_record(env, NULL, txnp, ret_lsnp, flags, DB___repmgr_member, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 LOG_DBT_SIZE(host) + sizeof(uint32_t),
                             __repmgr_member_desc, version, prev_status, status, host, port));
}

static inline int __repmgr_member_read(struct __env *env, void *data, __repmgr_member_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, NULL, NULL, data, __repmgr_member_desc,
                              sizeof(__repmgr_member_args), (void **)arg));
}
#endif /* HAVE_REPLICATION_THREADS */
#endif
