#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _hash_ext_h_
#define _hash_ext_h_

#include "dbinc/db_compact.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __ham_quick_delete(DBC *);
int __hamc_init(DBC *);
int __hamc_count(DBC *, db_recno_t *);
int __hamc_cmp(DBC *, DBC *, int *);
int __hamc_dup(DBC *, DBC *);
int __ham_contract_table(DBC *, struct db_compact *);
uint32_t __ham_call_hash(DBC *, uint8_t *, uint32_t);
int __ham_overwrite(DBC *, struct db_dbt *, uint32_t);
int __ham_lookup(DBC *, const struct db_dbt *, uint32_t, db_lockmode_t, db_pgno_t *);
int __ham_init_dbt(struct __env *, struct db_dbt *, uint32_t, void **, uint32_t *);
int __hamc_update(DBC *, uint32_t, db_ham_curadj, int);
int __ham_get_clist(struct db *, db_pgno_t, uint32_t, DBC ***);
int __ham_init_recover(struct __env *, DB_DISTAB *);
int __ham_insdel_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_insdel_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_newpage_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_splitdata_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_replace_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_replace_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_copypage_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_metagroup_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_metagroup_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_groupalloc_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_groupalloc_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_changeslot_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_contract_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_curadj_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_chgpg_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_init_print(struct __env *, DB_DISTAB *);
int __ham_compact_int(DBC *, struct db_dbt *, struct db_dbt *, uint32_t, struct db_compact *, int *, uint32_t);
int __ham_compact_bucket(DBC *, struct db_compact *, int *);
int __ham_compact_hash(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_compact *);
int __ham_pgin(struct db *, db_pgno_t, void *, struct db_dbt *);
int __ham_pgout(struct db *, db_pgno_t, void *, struct db_dbt *);
int __ham_mswap(struct __env *, void *);
int __ham_add_dup(DBC *, struct db_dbt *, uint32_t, db_pgno_t *);
int __ham_dup_convert(DBC *);
int __ham_make_dup(struct __env *, const struct db_dbt *, struct db_dbt *d, void **, uint32_t *);
void __ham_dsearch(DBC *, struct db_dbt *, uint32_t *, int *, uint32_t);
uint32_t __ham_func2(struct db *, const void *, uint32_t);
uint32_t __ham_func3(struct db *, const void *, uint32_t);
uint32_t __ham_func4(struct db *, const void *, uint32_t);
uint32_t __ham_func5(struct db *, const void *, uint32_t);
uint32_t __ham_test(struct db *, const void *, uint32_t);
int __ham_get_meta(DBC *);
int __ham_release_meta(DBC *);
int __ham_dirty_meta(DBC *, uint32_t);
int __ham_return_meta(DBC *, uint32_t, DBMETA **);
int __ham_db_create(struct db *);
int __ham_db_close(struct db *);
int __ham_get_h_ffactor(struct db *, uint32_t *);
int __ham_set_h_compare(struct db *, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *));
int __ham_get_h_nelem(struct db *, uint32_t *);
void __ham_copy_config(struct db *, struct db *, uint32_t);
int __ham_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *name, db_pgno_t, uint32_t);
int __ham_metachk(struct db *, const char *, HMETA *);
int __ham_new_file(struct db *, DB_THREAD_INFO *, DB_TXN *, DB_FH *, const char *);
int __ham_new_subdb(struct db *, struct db *, DB_THREAD_INFO *, DB_TXN *);
int __ham_item(DBC *, db_lockmode_t, db_pgno_t *);
int __ham_item_reset(DBC *);
int __ham_item_init(DBC *);
int __ham_item_last(DBC *, db_lockmode_t, db_pgno_t *);
int __ham_item_first(DBC *, db_lockmode_t, db_pgno_t *);
int __ham_item_prev(DBC *, db_lockmode_t, db_pgno_t *);
int __ham_item_next(DBC *, db_lockmode_t, db_pgno_t *);
int __ham_insertpair(DBC *, PAGE *p, db_indx_t *indxp, const struct db_dbt *, const struct db_dbt *, uint32_t,
                     uint32_t);
int __ham_getindex(DBC *, PAGE *, const struct db_dbt *, uint32_t, int *, db_indx_t *);
int __ham_verify_sorted_page(DBC *, PAGE *);
int __ham_sort_page_cursor(DBC *, PAGE *);
int __ham_sort_page(DBC *, PAGE **, PAGE *);
int __ham_del_pair(DBC *, int, PAGE *);
int __ham_replpair(DBC *, struct db_dbt *, uint32_t);
void __ham_onpage_replace(struct db *, PAGE *, uint32_t, int32_t, uint32_t, int, struct db_dbt *);
int __ham_merge_pages(DBC *, uint32_t, uint32_t, struct db_compact *);
int __ham_split_page(DBC *, uint32_t, uint32_t);
int __ham_add_el(DBC *, const struct db_dbt *, const struct db_dbt *, uint32_t);
int __ham_copypair(DBC *, PAGE *, uint32_t, PAGE *, db_indx_t *, int);
int __ham_add_ovflpage(DBC *, PAGE **);
int __ham_get_cpage(DBC *, db_lockmode_t);
int __ham_next_cpage(DBC *, db_pgno_t);
int __ham_lock_bucket(DBC *, db_lockmode_t);
void __ham_dpair(struct db *, PAGE *, uint32_t);
int __ham_insdel_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_insdel_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_newpage_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_replace_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_replace_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_splitdata_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_copypage_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_metagroup_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_contract_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_groupalloc_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_changeslot_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_curadj_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_chgpg_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_metagroup_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_groupalloc_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_reclaim(struct db *, DB_THREAD_INFO *, DB_TXN *txn, uint32_t);
int __ham_truncate(DBC *, uint32_t *);
int __ham_stat(const DBC *, void *, uint32_t);
int __ham_stat_print(DBC *, uint32_t);
void __ham_print_cursor(DBC *);
int __ham_traverse(DBC *, db_lockmode_t, int (*)(DBC *, PAGE *, void *, int *), void *, int);
int __db_no_hash_am(struct __env *);
int __ham_30_hashmeta(struct db *, char *, uint8_t *);
int __ham_30_sizefix(struct db *, DB_FH *, char *, uint8_t *);
int __ham_31_hashmeta(struct db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __ham_31_hash(struct db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __ham_46_hashmeta(struct db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __ham_46_hash(struct db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __ham_vrfy_meta(struct db *, VRFY_DBINFO *, HMETA *, db_pgno_t, uint32_t);
int __ham_vrfy(struct db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __ham_vrfy_structure(struct db *, VRFY_DBINFO *, db_pgno_t, uint32_t);
int __ham_vrfy_hashing(DBC *, uint32_t, HMETA *, uint32_t, db_pgno_t, uint32_t,
                       uint32_t(*) __P((struct db *, const void *, uint32_t)));
int __ham_salvage(struct db *, VRFY_DBINFO *, db_pgno_t, PAGE *, void *, int (*)(void *, const void *),
                  uint32_t);
int __ham_meta2pgset(struct db *, VRFY_DBINFO *, HMETA *, struct db *);

#if defined(__cplusplus)
}
#endif
#endif /* !_hash_ext_h_ */
