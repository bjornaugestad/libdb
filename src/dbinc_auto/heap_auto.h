#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#ifndef __heap_AUTO_H
#define __heap_AUTO_H
#ifdef HAVE_HEAP
#include "dbinc/log.h"
#define DB___heap_addrem 151
typedef struct ___heap_addrem_args {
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
} __heap_addrem_args;

extern DB_LOG_RECSPEC __heap_addrem_desc[];
static inline int __heap_addrem_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                    uint32_t opcode, db_pgno_t pgno, uint32_t indx, uint32_t nbytes,
                                    const struct db_dbt *hdr, const struct db_dbt *dbt, struct db_lsn *pagelsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___heap_addrem, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(hdr) +
                                 LOG_DBT_SIZE(dbt) + sizeof(*pagelsn),
                             __heap_addrem_desc, opcode, pgno, indx, nbytes, hdr, dbt, pagelsn));
}

static inline int __heap_addrem_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                     __heap_addrem_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __heap_addrem_desc, sizeof(__heap_addrem_args),
                              (void **)arg));
}
#define DB___heap_pg_alloc 152
typedef struct ___heap_pg_alloc_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    struct db_lsn meta_lsn;
    db_pgno_t meta_pgno;
    db_pgno_t pgno;
    uint32_t ptype;
    db_pgno_t last_pgno;
} __heap_pg_alloc_args;

extern DB_LOG_RECSPEC __heap_pg_alloc_desc[];
static inline int __heap_pg_alloc_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                      struct db_lsn *meta_lsn, db_pgno_t meta_pgno, db_pgno_t pgno,
                                      uint32_t ptype, db_pgno_t last_pgno)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___heap_pg_alloc, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(*meta_lsn) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
                             __heap_pg_alloc_desc, meta_lsn, meta_pgno, pgno, ptype, last_pgno));
}

static inline int __heap_pg_alloc_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                       __heap_pg_alloc_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __heap_pg_alloc_desc,
                              sizeof(__heap_pg_alloc_args), (void **)arg));
}
#define DB___heap_trunc_meta 153
typedef struct ___heap_trunc_meta_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    uint32_t last_pgno;
    uint32_t key_count;
    uint32_t record_count;
    uint32_t curregion;
    uint32_t nregions;
    struct db_lsn pagelsn;
} __heap_trunc_meta_args;

extern DB_LOG_RECSPEC __heap_trunc_meta_desc[];
static inline int __heap_trunc_meta_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                        db_pgno_t pgno, uint32_t last_pgno, uint32_t key_count,
                                        uint32_t record_count, uint32_t curregion,
                                        uint32_t nregions, struct db_lsn *pagelsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___heap_trunc_meta, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                                 sizeof(uint32_t) + sizeof(*pagelsn),
                             __heap_trunc_meta_desc, pgno, last_pgno, key_count, record_count,
                             curregion, nregions, pagelsn));
}

static inline int __heap_trunc_meta_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                         __heap_trunc_meta_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __heap_trunc_meta_desc,
                              sizeof(__heap_trunc_meta_args), (void **)arg));
}
#define DB___heap_trunc_page 154
typedef struct ___heap_trunc_page_args {
    uint32_t type;
    DB_TXN *txnp;
    struct db_lsn prev_lsn;
    int32_t fileid;
    db_pgno_t pgno;
    struct db_dbt old_data;
    uint32_t is_region;
    struct db_lsn pagelsn;
} __heap_trunc_page_args;

extern DB_LOG_RECSPEC __heap_trunc_page_desc[];
static inline int __heap_trunc_page_log(struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                        db_pgno_t pgno, const struct db_dbt *old_data, uint32_t is_region,
                                        struct db_lsn *pagelsn)
{
    return (__log_put_record((dbp)->env, dbp, txnp, ret_lsnp, flags, DB___heap_trunc_page, 0,
                             sizeof(uint32_t) + sizeof(uint32_t) + sizeof(struct db_lsn) +
                                 sizeof(uint32_t) + sizeof(uint32_t) + LOG_DBT_SIZE(old_data) +
                                 sizeof(uint32_t) + sizeof(*pagelsn),
                             __heap_trunc_page_desc, pgno, old_data, is_region, pagelsn));
}

static inline int __heap_trunc_page_read(struct __env *env, struct db **dbpp, void *td, void *data,
                                         __heap_trunc_page_args **arg)
{
    *arg = NULL;
    return (__log_read_record(env, dbpp, td, data, __heap_trunc_page_desc,
                              sizeof(__heap_trunc_page_args), (void **)arg));
}
#endif /* HAVE_HEAP */
#endif
