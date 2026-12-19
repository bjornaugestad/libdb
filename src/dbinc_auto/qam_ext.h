#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _qam_ext_h_
#define _qam_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __qam_position(DBC *, db_recno_t *, uint32_t, int *);
int __qam_pitem(DBC *, QPAGE *, uint32_t, db_recno_t, DBT *);
int __qam_append(DBC *, DBT *, DBT *);
int __qamc_dup(DBC *, DBC *);
int __qamc_init(DBC *);
int __qam_truncate(DBC *, uint32_t *);
int __qam_delete(DBC *, DBT *, uint32_t);
int __qam_init_recover(ENV *, DB_DISTAB *);
int __qam_incfirst_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_mvptr_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_del_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_add_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_delext_print(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_init_print(ENV *, DB_DISTAB *);
int __qam_mswap(ENV *, PAGE *);
int __qam_pgin_out(ENV *, db_pgno_t, void *, DBT *);
int __qam_fprobe(DBC *, db_pgno_t, void *, qam_probe_mode, DB_CACHE_PRIORITY, uint32_t);
int __qam_extent_maxpage(struct __db *, db_pgno_t *);
int __qam_fclose(struct __db *, db_pgno_t);
int __qam_fremove(struct __db *, db_pgno_t);
int __qam_sync(struct __db *);
int __qam_gen_filelist(struct __db *, DB_THREAD_INFO *, QUEUE_FILELIST **);
int __qam_extent_names(ENV *, char *, char ***);
void __qam_exid(struct __db *, uint8_t *, uint32_t);
int __qam_nameop(struct __db *, DB_TXN *, const char *, qam_name_op);
int __qam_lsn_reset(struct __db *, DB_THREAD_INFO *);
int __qam_backup_extents(struct __db *, DB_THREAD_INFO *, const char *, uint32_t);
int __qam_db_create(struct __db *);
int __qam_db_close(struct __db *, uint32_t);
int __qam_get_extentsize(struct __db *, uint32_t *);
int __queue_pageinfo(struct __db *, db_pgno_t *, db_pgno_t *, int *, int, uint32_t);
int __db_prqueue(struct __db *, uint32_t);
int __qam_remove(struct __db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, uint32_t);
int __qam_rename(struct __db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, const char *);
void __qam_map_flags(struct __db *, uint32_t *, uint32_t *);
int __qam_set_flags(struct __db *, uint32_t *flagsp);
int __qam_open(struct __db *, DB_THREAD_INFO *, DB_TXN *, const char *, db_pgno_t, int, uint32_t);
int __qam_set_ext_data(struct __db *, const char *);
int __qam_metachk(struct __db *, const char *, QMETA *);
int __qam_new_file(struct __db *, DB_THREAD_INFO *, DB_TXN *, DB_FH *, const char *);
int __qam_incfirst_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_mvptr_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_del_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_delext_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_add_recover(ENV *, DBT *, DB_LSN *, db_recops, void *);
int __qam_stat(DBC *, void *, uint32_t);
int __qam_stat_print(DBC *, uint32_t);
int __db_no_queue_am(ENV *);
int __qam_31_qammeta(struct __db *, char *, uint8_t *);
int __qam_32_qammeta(struct __db *, char *, uint8_t *);
int __qam_vrfy_meta(struct __db *, VRFY_DBINFO *, QMETA *, db_pgno_t, uint32_t);
int __qam_meta2pgset(struct __db *, VRFY_DBINFO *, struct __db *);
int __qam_vrfy_data(struct __db *, VRFY_DBINFO *, QPAGE *, db_pgno_t, uint32_t);
int __qam_vrfy_structure(struct __db *, VRFY_DBINFO *, uint32_t);
int __qam_vrfy_walkqueue(struct __db *, VRFY_DBINFO *, void *, int (*)(void *, const void *), uint32_t);
int __qam_salvage(struct __db *, VRFY_DBINFO *, db_pgno_t, PAGE *, void *, int (*)(void *, const void *),
                  uint32_t);

#if defined(__cplusplus)
}
#endif
#endif /* !_qam_ext_h_ */
