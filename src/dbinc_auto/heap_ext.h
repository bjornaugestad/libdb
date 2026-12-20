#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _heap_ext_h_
#define _heap_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __heapc_init(DBC *);
int __heap_ditem(DBC *, PAGE *, uint32_t, uint32_t);
int __heap_append(DBC *, struct db_dbt *, struct db_dbt *);
int __heap_pitem(DBC *, PAGE *, uint32_t, uint32_t, struct db_dbt *, struct db_dbt *);
int __heapc_dup(DBC *, DBC *);
int __heapc_gsplit(DBC *, struct db_dbt *, void **, uint32_t *);
int __heapc_refresh(DBC *);
int __heap_init_recover(struct __env *, DB_DISTAB *);
int __heap_addrem_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_pg_alloc_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_trunc_meta_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_trunc_page_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_init_print(struct __env *, DB_DISTAB *);
int __heap_backup(DB_ENV *, struct db *, DB_THREAD_INFO *, DB_FH *, void *, uint32_t);
int __heap_pgin(struct db *, db_pgno_t, void *, struct db_dbt *);
int __heap_pgout(struct db *, db_pgno_t, void *, struct db_dbt *);
int __heap_mswap(PAGE *);
int __heap_db_create(struct db *);
int __heap_db_close(struct db *);
int __heap_get_heapsize(struct db *, uint32_t *, uint32_t *);
int __heap_get_heap_regionsize(struct db *, uint32_t *);
int __heap_set_heapsize(struct db *, uint32_t, uint32_t, uint32_t);
int __heap_set_heap_regionsize(struct db *, uint32_t);
int __heap_exist(void);
int __heap_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, db_pgno_t, uint32_t);
int __heap_metachk(struct db *, const char *, HEAPMETA *);
int __heap_read_meta(struct db *, DB_THREAD_INFO *, DB_TXN *, db_pgno_t, uint32_t);
int __heap_new_file(struct db *, DB_THREAD_INFO *, DB_TXN *, DB_FH *, const char *);
int __heap_create_region(DBC *, db_pgno_t);
int __heap_addrem_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_pg_alloc_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_trunc_meta_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_trunc_page_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_truncate(DBC *, uint32_t *);
int __heap_stat(DBC *, void *, uint32_t);
int __heap_stat_print(DBC *, uint32_t);
void __heap_print_cursor(DBC *);
int __heap_stat_callback(DBC *, PAGE *, void *, int *);
int __heap_traverse(DBC *, int (*)(DBC *, PAGE *, void *, int *), void *);
int __db_no_heap_am(struct __env *);
int __heap_vrfy_meta(struct db *, VRFY_DBINFO *, HEAPMETA *, db_pgno_t, uint32_t);
int __heap_vrfy(struct db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __heap_vrfy_structure(struct db *, VRFY_DBINFO *, uint32_t);
int __heap_salvage(struct db *, VRFY_DBINFO *, db_pgno_t, PAGE *, void *, int (*)(void *, const void *), uint32_t);
int __heap_meta2pgset(VRFY_DBINFO *, HEAPMETA *, struct db *);

#if defined(__cplusplus)
}
#endif
#endif /* !_heap_ext_h_ */
