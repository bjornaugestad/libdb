#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _btree_ext_h_
#define _btree_ext_h_

#include <stdbool.h>

#if defined(__cplusplus)
extern "C" {
#endif

int __bam_compact_int(DBC *, DBT *, DBT *, uint32_t, int *, DB_COMPACT *, int *);
int __bam_compact_opd(DBC *, db_pgno_t, PAGE **, uint32_t, DB_COMPACT *, int *);
int __bam_truncate_ipages(struct __db *, DB_THREAD_INFO *, DB_TXN *, DB_COMPACT *, int *);
int __bam_cmp(DBC *, const DBT *, PAGE *, uint32_t, int (*)(struct __db *, const DBT *, const DBT *), int *);
int __bam_defcmp(struct __db *, const DBT *, const DBT *);
size_t __bam_defpfx(struct __db *, const DBT *, const DBT *);
int __bam_compress_dupcmp(struct __db *, const DBT *, const DBT *);
int __bam_defcompress(struct __db *, const DBT *, const DBT *, const DBT *, const DBT *, DBT *);
int __bam_defdecompress(struct __db *, const DBT *, const DBT *, DBT *, DBT *, DBT *);
int __bamc_compress_get(DBC *, DBT *, DBT *, uint32_t);
int __bamc_compress_put(DBC *, DBT *, DBT *, uint32_t);
int __bamc_compress_del(DBC *, uint32_t);
int __bamc_compress_bulk_del(DBC *, DBT *, uint32_t);
int __bamc_compress_count(DBC *, db_recno_t *);
int __bamc_compress_cmp(DBC *, DBC *, int *);
int __bamc_compress_dup(DBC *, DBC *, uint32_t);
int __bam_compress_salvage(struct __db *, VRFY_DBINFO *, void *, int (*)(void *, const void *), DBT *,
                           DBT *);
int __bam_compress_count(DBC *, uint32_t *, uint32_t *);
int __bam_pgin(struct __db *, db_pgno_t, void *, DBT *);
int __bam_pgout(struct __db *, db_pgno_t, void *, DBT *);
int __bam_mswap(ENV *, PAGE *);
int __bam_ca_delete(struct __db *, db_pgno_t, uint32_t, int, uint32_t *);
int __ram_ca_delete(struct __db *, db_pgno_t, uint32_t *);
int __bam_ca_di(DBC *, db_pgno_t, uint32_t, int);
int __bam_ca_dup(DBC *, uint32_t, db_pgno_t, uint32_t, db_pgno_t, uint32_t);
int __bam_ca_undodup(struct __db *, uint32_t, db_pgno_t, uint32_t, uint32_t);
int __bam_ca_rsplit(DBC *, db_pgno_t, db_pgno_t);
int __bam_ca_split(DBC *, db_pgno_t, db_pgno_t, db_pgno_t, uint32_t, int);
int __bam_ca_undosplit(struct __db *, db_pgno_t, db_pgno_t, db_pgno_t, uint32_t);
int __bamc_init(DBC *, DBTYPE);
int __bamc_refresh(DBC *);
int __bamc_cmp(DBC *, DBC *, int *);
int __bamc_count(DBC *, db_recno_t *);
int __bamc_dup(DBC *, DBC *, uint32_t);
int __bam_bulk_overflow(DBC *, uint32_t, db_pgno_t, uint8_t *);
int __bam_bulk_duplicates(DBC *, db_pgno_t, uint8_t *, int32_t *, int32_t **, uint8_t **,
                          uint32_t *, int);
int __bamc_rget(DBC *, DBT *);
int __bam_opd_exists(DBC *, db_pgno_t);
int __bam_ditem(DBC *, PAGE *, uint32_t);
int __bam_adjindx(DBC *, PAGE *, uint32_t, uint32_t, int);
int __bam_dpages(DBC *, int, int);
int __bam_pupdate(DBC *, PAGE *);
int __bam_db_create(struct __db *);
int __bam_db_close(struct __db *);
void __bam_map_flags(struct __db *, uint32_t *, uint32_t *);
int __bam_set_flags(struct __db *, uint32_t *flagsp);
int __bam_set_bt_compare(struct __db *, int (*)(struct __db *, const DBT *, const DBT *));
int __bam_set_bt_compress(struct __db *,
                          int (*)(struct __db *, const DBT *, const DBT *, const DBT *, const DBT *, DBT *),
                          int (*)(struct __db *, const DBT *, const DBT *, DBT *, DBT *, DBT *));
int __bam_get_bt_minkey(struct __db *, uint32_t *);
void __bam_copy_config(struct __db *, struct __db *, uint32_t);
void __ram_map_flags(struct __db *, uint32_t *, uint32_t *);
int __ram_set_flags(struct __db *, uint32_t *flagsp);
int __ram_get_re_len(struct __db *, uint32_t *);
int __ram_get_re_pad(struct __db *, int *);
int __bam_open(struct __db *, DB_THREAD_INFO *, DB_TXN *, const char *, db_pgno_t, uint32_t);
int __bam_metachk(struct __db *, const char *, BTMETA *);
int __bam_read_root(struct __db *, DB_THREAD_INFO *, DB_TXN *, db_pgno_t, uint32_t);
int __bam_new_file(struct __db *, DB_THREAD_INFO *, DB_TXN *, DB_FH *, const char *);
int __bam_new_subdb(struct __db *, struct __db *, DB_THREAD_INFO *, DB_TXN *);
int __bam_iitem(DBC *, DBT *, DBT *, uint32_t, uint32_t);
int __bam_ritem(DBC *, PAGE *, uint32_t, DBT *, uint32_t);
int __bam_ritem_nolog(DBC *, PAGE *, uint32_t, DBT *, DBT *, uint32_t);
int __bam_irep(DBC *, PAGE *, uint32_t, DBT *, DBT *);
int __bam_split_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_split_48_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_split_42_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_rsplit_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_adj_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_cadjust_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_cdel_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_repl_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_irep_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_root_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_curadj_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_rcuradj_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_merge_44_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_relink_43_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_reclaim(struct __db *, DB_THREAD_INFO *, DB_TXN *, uint32_t);
int __bam_truncate(DBC *, uint32_t *);
int __ram_open(struct __db *, DB_THREAD_INFO *, DB_TXN *, const char *, db_pgno_t, uint32_t);
int __ram_append(DBC *, DBT *, DBT *);
int __ramc_del(DBC *, uint32_t);
int __ramc_get(DBC *, DBT *, DBT *, uint32_t, db_pgno_t *);
int __ramc_put(DBC *, DBT *, DBT *, uint32_t, db_pgno_t *);
int __ram_ca(DBC *, ca_recno_arg, int *);
int __ram_getno(DBC *, const DBT *, db_recno_t *, int);
int __ram_writeback(struct __db *);
int __bam_rsearch(DBC *, db_recno_t *, uint32_t, int, int *);
int __bam_adjust(DBC *, int32_t);
int __bam_nrecs(DBC *, db_recno_t *);
db_recno_t __bam_total(struct __db *, PAGE *);
int __bam_get_root(DBC *, db_pgno_t, int, uint32_t, int *);
int __bam_get_root_page(DBC *, db_pgno_t *, PAGE **, uint32_t, db_lockmode_t, DB_LOCK *);
int __bam_try_lock(DBC *, DBC *, db_pgno_t, db_pgno_t *, DB_LOCK *, db_lockmode_t, bool *);
int __bam_search(DBC *, db_pgno_t, const DBT *, uint32_t, int, db_recno_t *, int *);
int __bam_stkrel(DBC *, uint32_t);
int __bam_stkgrow(ENV *, BTREE_CURSOR *);
int __bam_split(DBC *, void *, db_pgno_t *);
int __bam_broot(DBC *, PAGE *, uint32_t, PAGE *, PAGE *);
int __ram_root(DBC *, PAGE *, PAGE *, PAGE *);
int __bam_pinsert(DBC *, EPG *, uint32_t, PAGE *, PAGE *, int);
int __bam_copy(struct __db *, PAGE *, PAGE *, uint32_t, uint32_t);
int __bam_stat(DBC *, void *, uint32_t);
int __bam_stat_print(DBC *, uint32_t);
int __bam_stat_callback(DBC *, PAGE *, void *, int *);
void __bam_print_cursor(DBC *);
int __bam_key_range(DBC *, DBT *, DB_KEY_RANGE *, uint32_t);
int __bam_traverse(DBC *, db_lockmode_t, db_pgno_t, int (*)(DBC *, PAGE *, void *, int *), void *);
int __bam_30_btreemeta(struct __db *, char *, uint8_t *);
int __bam_31_btreemeta(struct __db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __bam_31_lbtree(struct __db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __bam_vrfy_meta(struct __db *, VRFY_DBINFO *, BTMETA *, db_pgno_t, uint32_t);
int __ram_vrfy_leaf(struct __db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __bam_vrfy(struct __db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __bam_vrfy_itemorder(struct __db *, VRFY_DBINFO *, DB_THREAD_INFO *, PAGE *, db_pgno_t, uint32_t, int,
                         int, uint32_t);
int __bam_vrfy_structure(struct __db *, VRFY_DBINFO *, db_pgno_t, void *, void *, uint32_t);
int __bam_vrfy_subtree(struct __db *, VRFY_DBINFO *, db_pgno_t, void *, void *, uint32_t, uint32_t *,
                       uint32_t *, uint32_t *);
int __bam_salvage(struct __db *, VRFY_DBINFO *, db_pgno_t, uint32_t, PAGE *, void *,
                  int (*)(void *, const void *), DBT *, uint32_t);
int __bam_salvage_walkdupint(struct __db *, VRFY_DBINFO *, PAGE *, DBT *, void *,
                             int (*)(void *, const void *), uint32_t);
int __bam_meta2pgset(struct __db *, VRFY_DBINFO *, BTMETA *, uint32_t, struct __db *);
int __bam_init_recover(ENV *, DB_DISTAB *);
int __bam_split_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_split_48_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_split_42_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_rsplit_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_adj_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_cadjust_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_cdel_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_repl_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_irep_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_root_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_curadj_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_rcuradj_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_relink_43_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_merge_44_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __bam_init_print(ENV *, DB_DISTAB *);

#if defined(__cplusplus)
}
#endif
#endif /* !_btree_ext_h_ */
