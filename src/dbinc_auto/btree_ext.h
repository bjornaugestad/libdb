#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _btree_ext_h_
#define _btree_ext_h_

#include "dbinc/db_lock.h"

#include "dbinc/db_compact.h"

#include "dbinc/db_key_range.h"

#include <stdbool.h>

#if defined(__cplusplus)
extern "C" {
#endif

int __bam_compact_int(DBC *, struct db_dbt *, struct db_dbt *, uint32_t, int *, struct db_compact *, int *);
int __bam_compact_opd(DBC *, db_pgno_t, PAGE **, uint32_t, struct db_compact *, int *);
int __bam_truncate_ipages(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_compact *, int *);
int __bam_cmp(DBC *, const struct db_dbt *, PAGE *, uint32_t, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *), int *);
int __bam_defcmp(struct db *, const struct db_dbt *, const struct db_dbt *);
size_t __bam_defpfx(struct db *, const struct db_dbt *, const struct db_dbt *);
int __bam_compress_dupcmp(struct db *, const struct db_dbt *, const struct db_dbt *);
int __bam_defcompress(struct db *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *);
int __bam_defdecompress(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *, struct db_dbt *, struct db_dbt *);
int __bamc_compress_get(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __bamc_compress_put(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __bamc_compress_del(DBC *, uint32_t);
int __bamc_compress_bulk_del(DBC *, struct db_dbt *, uint32_t);
int __bamc_compress_count(DBC *, db_recno_t *);
int __bamc_compress_cmp(DBC *, DBC *, int *);
int __bamc_compress_dup(DBC *, DBC *, uint32_t);
int __bam_compress_salvage(struct db *, VRFY_DBINFO *, void *, int (*)(void *, const void *), struct db_dbt *,
                           struct db_dbt *);
int __bam_compress_count(DBC *, uint32_t *, uint32_t *);
int __bam_pgin(struct db *, db_pgno_t, void *, struct db_dbt *);
int __bam_pgout(struct db *, db_pgno_t, void *, struct db_dbt *);
int __bam_mswap(struct __env *, PAGE *);
int __bam_ca_delete(struct db *, db_pgno_t, uint32_t, int, uint32_t *);
int __ram_ca_delete(struct db *, db_pgno_t, uint32_t *);
int __bam_ca_di(DBC *, db_pgno_t, uint32_t, int);
int __bam_ca_dup(DBC *, uint32_t, db_pgno_t, uint32_t, db_pgno_t, uint32_t);
int __bam_ca_undodup(struct db *, uint32_t, db_pgno_t, uint32_t, uint32_t);
int __bam_ca_rsplit(DBC *, db_pgno_t, db_pgno_t);
int __bam_ca_split(DBC *, db_pgno_t, db_pgno_t, db_pgno_t, uint32_t, int);
int __bam_ca_undosplit(struct db *, db_pgno_t, db_pgno_t, db_pgno_t, uint32_t);
int __bamc_init(DBC *, DBTYPE);
int __bamc_refresh(DBC *);
int __bamc_cmp(DBC *, DBC *, int *);
int __bamc_count(DBC *, db_recno_t *);
int __bamc_dup(DBC *, DBC *, uint32_t);
int __bam_bulk_overflow(DBC *, uint32_t, db_pgno_t, uint8_t *);
int __bam_bulk_duplicates(DBC *, db_pgno_t, uint8_t *, int32_t *, int32_t **, uint8_t **,
                          uint32_t *, int);
int __bamc_rget(DBC *, struct db_dbt *);
int __bam_opd_exists(DBC *, db_pgno_t);
int __bam_ditem(DBC *, PAGE *, uint32_t);
int __bam_adjindx(DBC *, PAGE *, uint32_t, uint32_t, int);
int __bam_dpages(DBC *, int, int);
int __bam_pupdate(DBC *, PAGE *);
int __bam_db_create(struct db *);
int __bam_db_close(struct db *);
void __bam_map_flags(struct db *, uint32_t *, uint32_t *);
int __bam_set_flags(struct db *, uint32_t *flagsp);
int __bam_set_bt_compare(struct db *, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *));
int __bam_set_bt_compress(struct db *,
                          int (*)(struct db *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *),
                          int (*)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *, struct db_dbt *, struct db_dbt *));
int __bam_get_bt_minkey(struct db *, uint32_t *);
void __bam_copy_config(struct db *, struct db *, uint32_t);
void __ram_map_flags(struct db *, uint32_t *, uint32_t *);
int __ram_set_flags(struct db *, uint32_t *flagsp);
int __ram_get_re_len(struct db *, uint32_t *);
int __ram_get_re_pad(struct db *, int *);
int __bam_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, db_pgno_t, uint32_t);
int __bam_metachk(struct db *, const char *, BTMETA *);
int __bam_read_root(struct db *, DB_THREAD_INFO *, DB_TXN *, db_pgno_t, uint32_t);
int __bam_new_file(struct db *, DB_THREAD_INFO *, DB_TXN *, DB_FH *, const char *);
int __bam_new_subdb(struct db *, struct db *, DB_THREAD_INFO *, DB_TXN *);
int __bam_iitem(DBC *, struct db_dbt *, struct db_dbt *, uint32_t, uint32_t);
int __bam_ritem(DBC *, PAGE *, uint32_t, struct db_dbt *, uint32_t);
int __bam_ritem_nolog(DBC *, PAGE *, uint32_t, struct db_dbt *, struct db_dbt *, uint32_t);
int __bam_irep(DBC *, PAGE *, uint32_t, struct db_dbt *, struct db_dbt *);
int __bam_split_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_split_48_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_split_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_rsplit_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_adj_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_cadjust_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_cdel_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_repl_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_irep_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_root_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_curadj_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_rcuradj_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_merge_44_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_relink_43_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_reclaim(struct db *, DB_THREAD_INFO *, DB_TXN *, uint32_t);
int __bam_truncate(DBC *, uint32_t *);
int __ram_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, db_pgno_t, uint32_t);
int __ram_append(DBC *, struct db_dbt *, struct db_dbt *);
int __ramc_del(DBC *, uint32_t);
int __ramc_get(DBC *, struct db_dbt *, struct db_dbt *, uint32_t, db_pgno_t *);
int __ramc_put(DBC *, struct db_dbt *, struct db_dbt *, uint32_t, db_pgno_t *);
int __ram_ca(DBC *, ca_recno_arg, int *);
int __ram_getno(DBC *, const struct db_dbt *, db_recno_t *, int);
int __ram_writeback(struct db *);
int __bam_rsearch(DBC *, db_recno_t *, uint32_t, int, int *);
int __bam_adjust(DBC *, int32_t);
int __bam_nrecs(DBC *, db_recno_t *);
db_recno_t __bam_total(struct db *, PAGE *);
int __bam_get_root(DBC *, db_pgno_t, int, uint32_t, int *);
int __bam_get_root_page(DBC *, db_pgno_t *, PAGE **, uint32_t, db_lockmode_t, struct db_lock *);
int __bam_try_lock(DBC *, DBC *, db_pgno_t, db_pgno_t *, struct db_lock *, db_lockmode_t, bool *);
int __bam_search(DBC *, db_pgno_t, const struct db_dbt *, uint32_t, int, db_recno_t *, int *);
int __bam_stkrel(DBC *, uint32_t);
int __bam_stkgrow(struct __env *, BTREE_CURSOR *);
int __bam_split(DBC *, void *, db_pgno_t *);
int __bam_broot(DBC *, PAGE *, uint32_t, PAGE *, PAGE *);
int __ram_root(DBC *, PAGE *, PAGE *, PAGE *);
int __bam_pinsert(DBC *, EPG *, uint32_t, PAGE *, PAGE *, unsigned int);
int __bam_copy(struct db *, PAGE *, PAGE *, uint32_t, uint32_t);
int __bam_stat(DBC *, void *, uint32_t);
int __bam_stat_print(DBC *, uint32_t);
int __bam_stat_callback(DBC *, PAGE *, void *, int *);
void __bam_print_cursor(DBC *);
int __bam_key_range(DBC *, struct db_dbt *, struct db_key_range *, uint32_t);
int __bam_traverse(DBC *, db_lockmode_t, db_pgno_t, int (*)(DBC *, PAGE *, void *, int *), void *);
int __bam_30_btreemeta(struct db *, char *, uint8_t *);
int __bam_31_btreemeta(struct db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __bam_31_lbtree(struct db *, char *, uint32_t, DB_FH *, PAGE *, int *);
int __bam_vrfy_meta(struct db *, VRFY_DBINFO *, BTMETA *, db_pgno_t, uint32_t);
int __ram_vrfy_leaf(struct db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __bam_vrfy(struct db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __bam_vrfy_itemorder(struct db *, VRFY_DBINFO *, DB_THREAD_INFO *, PAGE *, db_pgno_t, uint32_t, int,
                         int, uint32_t);
int __bam_vrfy_structure(struct db *, VRFY_DBINFO *, db_pgno_t, void *, void *, uint32_t);
int __bam_vrfy_subtree(struct db *, VRFY_DBINFO *, db_pgno_t, void *, void *, uint32_t, uint32_t *,
                       uint32_t *, uint32_t *);
int __bam_salvage(struct db *, VRFY_DBINFO *, db_pgno_t, uint32_t, PAGE *, void *,
                  int (*)(void *, const void *), struct db_dbt *, uint32_t);
int __bam_salvage_walkdupint(struct db *, VRFY_DBINFO *, PAGE *, struct db_dbt *, void *,
                             int (*)(void *, const void *), uint32_t);
int __bam_meta2pgset(struct db *, VRFY_DBINFO *, BTMETA *, uint32_t, struct db *);
int __bam_init_recover(struct __env *, DB_DISTAB *);
int __bam_split_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_split_48_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_split_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_rsplit_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_adj_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_cadjust_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_cdel_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_repl_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_irep_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_root_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_curadj_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_rcuradj_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_relink_43_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_merge_44_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_init_print(struct __env *, DB_DISTAB *);

#if defined(__cplusplus)
}
#endif
#endif /* !_btree_ext_h_ */
