#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef	ex_apprec_AUTO_H
#define	ex_apprec_AUTO_H
#define	DB_ex_apprec_mkdir	10000
typedef struct _ex_apprec_mkdir_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    struct db_dbt	dirname;
} ex_apprec_mkdir_args;

extern DB_LOG_RECSPEC ex_apprec_mkdir_desc[];
static inline int
ex_apprec_mkdir_log(DB_ENV *dbenv, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
    const struct db_dbt *dirname)
{
    return (dbenv->log_put_record(dbenv, NULL, txnp, ret_lsnp,
        flags, DB_ex_apprec_mkdir, 0,
        sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
        LOG_DBT_SIZE(dirname),
        ex_apprec_mkdir_desc,
        dirname));
}

static inline int ex_apprec_mkdir_read(DB_ENV *dbenv,
    void *data, ex_apprec_mkdir_args **arg)
{
    return (dbenv->log_read_record(dbenv,
        NULL, NULL, data, ex_apprec_mkdir_desc, sizeof(ex_apprec_mkdir_args), (void**)arg));
}
#endif
