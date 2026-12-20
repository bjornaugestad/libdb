#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _log_ext_h_
#define _log_ext_h_

#include "dbinc/db_log_stat.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __log_open(ENV *);
int __log_find(DB_LOG *, int, uint32_t *, logfile_validity *);
int __log_valid(DB_LOG *, uint32_t, int, DB_FH **, uint32_t, logfile_validity *, uint32_t *);
int __log_env_refresh(ENV *);
int __log_get_cached_ckp_lsn(ENV *, struct db_lsn *);
uint32_t __log_region_mutex_count(ENV *);
uint32_t __log_region_mutex_max(ENV *);
size_t __log_region_size(ENV *);
size_t __log_region_max(ENV *);
int __log_vtruncate(ENV *, struct db_lsn *, struct db_lsn *, struct db_lsn *);
int __log_is_outdated(ENV *, uint32_t, int *);
int __log_zero(ENV *, struct db_lsn *);
int __log_inmem_lsnoff(DB_LOG *, struct db_lsn *, size_t *);
int __log_inmem_newfile(DB_LOG *, uint32_t);
int __log_inmem_chkspace(DB_LOG *, size_t);
void __log_inmem_copyout(DB_LOG *, size_t, void *, size_t);
void __log_inmem_copyin(DB_LOG *, size_t, void *, size_t);
void __log_set_version(ENV *, uint32_t);
int __log_get_oldversion(ENV *, uint32_t *);
int __log_archive_pp(DB_ENV *, char **[], uint32_t);
int __log_archive(ENV *, char **[], uint32_t);
int __log_get_stable_lsn(ENV *, struct db_lsn *, int);
void __log_autoremove(ENV *);
int __log_check_page_lsn(ENV *, struct db *, struct db_lsn *);
int __log_printf_capi (DB_ENV *, DB_TXN *, const char *, ...) __attribute__ ((__format__ (__printf__, 3, 4)));
int __log_printf_pp (DB_ENV *, DB_TXN *, const char *, va_list);
int __log_printf (ENV *, DB_TXN *, const char *, ...) __attribute__ ((__format__ (__printf__, 3, 4)));
int __log_cursor_pp (DB_ENV *, DB_LOGC **, uint32_t);
int __log_cursor (ENV *, DB_LOGC **);
int __logc_close (DB_LOGC *);
int __logc_version (DB_LOGC *, uint32_t *);
int __logc_get (DB_LOGC *, struct db_lsn *, struct db_dbt *, uint32_t);
void __log_hdrswap (HDR *, int);
void __log_persistswap (LOGP *);
int __log_read_record_pp  (DB_ENV *, struct db **, void *, void *, DB_LOG_RECSPEC *, uint32_t, void **);
int __log_read_record  (ENV *, struct db **, void *, void *, DB_LOG_RECSPEC *, uint32_t, void **);
int __log_env_create (DB_ENV *);
void __log_env_destroy (DB_ENV *);
int __log_get_lg_bsize (DB_ENV *, uint32_t *);
int __log_set_lg_bsize (DB_ENV *, uint32_t);
int __log_get_lg_filemode (DB_ENV *, int *);
int __log_set_lg_filemode (DB_ENV *, int);
int __log_get_lg_max (DB_ENV *, uint32_t *);
int __log_set_lg_max (DB_ENV *, uint32_t);
int __log_get_lg_regionmax (DB_ENV *, uint32_t *);
int __log_set_lg_regionmax (DB_ENV *, uint32_t);
int __log_get_lg_dir (DB_ENV *, const char **);
int __log_set_lg_dir (DB_ENV *, const char *);
void __log_get_flags (DB_ENV *, uint32_t *);
void __log_set_flags (ENV *, uint32_t, int);
int __log_get_config (DB_ENV *, uint32_t, int *);
int __log_set_config (DB_ENV *, uint32_t, int);
int __log_set_config_int (DB_ENV *, uint32_t, int, int);
int __log_check_sizes (ENV *, uint32_t, uint32_t);
int __log_print_record  (ENV *, struct db_dbt *, struct db_lsn *, char *, DB_LOG_RECSPEC *, void *);
int __log_put_pp (DB_ENV *, struct db_lsn *, const struct db_dbt *, uint32_t);
int __log_put (ENV *, struct db_lsn *, const struct db_dbt *, uint32_t);
int __log_current_lsn_int (ENV *, struct db_lsn *, uint32_t *, uint32_t *);
int __log_current_lsn (ENV *, struct db_lsn *, uint32_t *, uint32_t *);
int __log_newfile (DB_LOG *, struct db_lsn *, uint32_t, uint32_t);
int __log_flush_pp (DB_ENV *, const struct db_lsn *);
int __log_flush (ENV *, const struct db_lsn *);
int __log_flush_int (DB_LOG *, const struct db_lsn *, int);
int __log_file_pp (DB_ENV *, const struct db_lsn *, char *, size_t);
int __log_name (DB_LOG *, uint32_t, char **, DB_FH **, uint32_t);
int __log_rep_put (ENV *, struct db_lsn *, const struct db_dbt *, uint32_t);
int __log_put_record_pp (DB_ENV *, struct db *, DB_TXN *, struct db_lsn *, uint32_t, uint32_t, uint32_t, uint32_t, DB_LOG_RECSPEC *, ...);
int __log_put_record (ENV *, struct db *, DB_TXN *, struct db_lsn *, uint32_t, uint32_t, uint32_t, uint32_t, DB_LOG_RECSPEC *, ...);
int __log_stat_pp (DB_ENV *, struct db_log_stat **, uint32_t);
int __log_stat_print_pp (DB_ENV *, uint32_t);
int __log_stat_print (ENV *, uint32_t);
int __log_verify_pp (DB_ENV *, const DB_LOG_VERIFY_CONFIG *);
int __log_verify (DB_ENV *, DB_LOG_VERIFY_CONFIG *, DB_THREAD_INFO *);
int __log_verify_wrap (ENV *, const char *, uint32_t, const char *, const char *, time_t, time_t, uint32_t, uint32_t, uint32_t, uint32_t, int, int);
int __crdel_init_verify (ENV *, DB_DISTAB *);
int __db_init_verify (ENV *, DB_DISTAB *);
int __dbreg_init_verify (ENV *, DB_DISTAB *);
int __bam_init_verify (ENV *, DB_DISTAB *);
int __fop_init_verify (ENV *, DB_DISTAB *);
int __ham_init_verify (ENV *, DB_DISTAB *);
int __heap_init_verify (ENV *, DB_DISTAB *);
int __qam_init_verify (ENV *, DB_DISTAB *);
int __txn_init_verify (ENV *, DB_DISTAB *);
void __db_log_verify_global_report (const DB_LOG_VRFY_INFO *);
int __crdel_metasub_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_create_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_rename_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_remove_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_addrem_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_big_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_ovref_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_relink_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_debug_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_noop_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_alloc_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_alloc_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_free_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_free_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_cksum_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_freedata_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_freedata_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_init_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_sort_44_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_trunc_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_realloc_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_relink_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_merge_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pgno_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __dbreg_register_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_split_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_split_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_rsplit_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_adj_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_irep_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_cadjust_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_cdel_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_repl_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_root_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_curadj_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_rcuradj_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_relink_43_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __bam_merge_44_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_create_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_create_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_remove_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_write_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_write_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_file_remove_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_insdel_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_newpage_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_splitdata_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_replace_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_copypage_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_metagroup_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_metagroup_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_groupalloc_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_groupalloc_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_changeslot_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_contract_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_curadj_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __ham_chgpg_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_addrem_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_pg_alloc_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_trunc_meta_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __heap_trunc_page_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_incfirst_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_mvptr_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_del_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_add_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_delext_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_regop_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_regop_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_ckp_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_ckp_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_child_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_xa_regop_42_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_prepare_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_recycle_verify (ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __create_log_vrfy_info (const DB_LOG_VERIFY_CONFIG *, DB_LOG_VRFY_INFO **, DB_THREAD_INFO *);
int __destroy_log_vrfy_info (DB_LOG_VRFY_INFO *);
int __put_txn_vrfy_info (const DB_LOG_VRFY_INFO *, const VRFY_TXN_INFO *);
int __get_txn_vrfy_info (const DB_LOG_VRFY_INFO *, uint32_t, VRFY_TXN_INFO **);
int __add_recycle_lsn_range (DB_LOG_VRFY_INFO *, const struct db_lsn *, uint32_t, uint32_t);
int __iterate_txninfo (DB_LOG_VRFY_INFO *, uint32_t, uint32_t, TXNINFO_HANDLER, void *);
int __rem_last_recycle_lsn (VRFY_TXN_INFO *);
int __add_file_updated (VRFY_TXN_INFO *, const struct db_dbt *, int32_t);
int __del_file_updated (VRFY_TXN_INFO *, const struct db_dbt *);
int __clear_fileups (VRFY_TXN_INFO *);
int __free_txninfo_stack (VRFY_TXN_INFO *);
int __free_txninfo (VRFY_TXN_INFO *);
int __put_filereg_info (const DB_LOG_VRFY_INFO *, const VRFY_FILEREG_INFO *);
int __del_filelife (const DB_LOG_VRFY_INFO *, int32_t);
int __put_filelife (const DB_LOG_VRFY_INFO *, VRFY_FILELIFE *);
int __get_filelife (const DB_LOG_VRFY_INFO *, int32_t, VRFY_FILELIFE **);
int __get_filereg_by_dbregid (const DB_LOG_VRFY_INFO *, int32_t, VRFY_FILEREG_INFO **);
int __add_dbregid (DB_LOG_VRFY_INFO *, VRFY_FILEREG_INFO *, int32_t, uint32_t, struct db_lsn, DBTYPE, db_pgno_t, int *);
int __get_filereg_info (const DB_LOG_VRFY_INFO *, const struct db_dbt *, VRFY_FILEREG_INFO **);
int __free_filereg_info (VRFY_FILEREG_INFO *);
int __get_ckp_info (const DB_LOG_VRFY_INFO *, struct db_lsn, VRFY_CKP_INFO **);
int __get_last_ckp_info (const DB_LOG_VRFY_INFO *, VRFY_CKP_INFO **);
int __put_ckp_info (const DB_LOG_VRFY_INFO *, const VRFY_CKP_INFO *);
int __get_timestamp_info (const DB_LOG_VRFY_INFO *, struct db_lsn, VRFY_TIMESTAMP_INFO **);
int __get_latest_timestamp_info (const DB_LOG_VRFY_INFO *, struct db_lsn, VRFY_TIMESTAMP_INFO **);
int __put_timestamp_info (const DB_LOG_VRFY_INFO *, const VRFY_TIMESTAMP_INFO *);
int __find_lsnrg_by_timerg (DB_LOG_VRFY_INFO *, time_t, time_t, struct db_lsn *, struct db_lsn *);
int __add_txnrange (DB_LOG_VRFY_INFO *, uint32_t, struct db_lsn, int32_t, int);
int __get_aborttxn (DB_LOG_VRFY_INFO *, struct db_lsn);
int __txn_started (DB_LOG_VRFY_INFO *, struct db_lsn, uint32_t, int *);
int __set_logvrfy_dbfuid (DB_LOG_VRFY_INFO *);
int __add_page_to_txn (DB_LOG_VRFY_INFO *, int32_t, db_pgno_t, uint32_t, uint32_t *, int *);
int __del_txn_pages (DB_LOG_VRFY_INFO *, uint32_t);
int __is_ancestor_txn (DB_LOG_VRFY_INFO *, uint32_t, uint32_t, struct db_lsn, int *);
int __return_txn_pages (DB_LOG_VRFY_INFO *, uint32_t, uint32_t);

#if defined(__cplusplus)
}
#endif
#endif /* !_log_ext_h_ */
