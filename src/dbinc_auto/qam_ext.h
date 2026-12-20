#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _qam_ext_h_
#define _qam_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __qam_position(DBC *, db_recno_t *, uint32_t, int *);
int __qam_pitem(DBC *, QPAGE *, uint32_t, db_recno_t, struct db_dbt *);
int __qam_append(DBC *, struct db_dbt *, struct db_dbt *);
int __qamc_dup(DBC *, DBC *);
int __qamc_init(DBC *);
int __qam_truncate(DBC *, uint32_t *);
int __qam_delete(DBC *, struct db_dbt *, uint32_t);
int __qam_init_recover(struct __env *, DB_DISTAB *);
int __qam_incfirst_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_mvptr_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_del_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_add_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_delext_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_init_print(struct __env *, DB_DISTAB *);
int __qam_mswap(struct __env *, PAGE *);
int __qam_pgin_out(struct __env *, db_pgno_t, void *, struct db_dbt *);
int __qam_fprobe(DBC *, db_pgno_t, void *, qam_probe_mode, DB_CACHE_PRIORITY, uint32_t);
int __qam_extent_maxpage(struct db *, db_pgno_t *);
int __qam_fclose(struct db *, db_pgno_t);
int __qam_fremove(struct db *, db_pgno_t);
int __qam_sync(struct db *);
int __qam_gen_filelist(struct db *, DB_THREAD_INFO *, QUEUE_FILELIST **);
int __qam_extent_names(struct __env *, char *, char ***);
void __qam_exid(struct db *, uint8_t *, uint32_t);
int __qam_nameop(struct db *, DB_TXN *, const char *, qam_name_op);
int __qam_lsn_reset(struct db *, DB_THREAD_INFO *);
int __qam_backup_extents(struct db *, DB_THREAD_INFO *, const char *, uint32_t);
int __qam_db_create(struct db *);
int __qam_db_close(struct db *, uint32_t);
int __qam_get_extentsize(struct db *, uint32_t *);
int __queue_pageinfo(struct db *, db_pgno_t *, db_pgno_t *, int *, int, uint32_t);
int __db_prqueue(struct db *, uint32_t);
int __qam_remove(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, uint32_t);
int __qam_rename(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, const char *);
void __qam_map_flags(struct db *, uint32_t *, uint32_t *);
int __qam_set_flags(struct db *, uint32_t *flagsp);
int __qam_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, db_pgno_t, int, uint32_t);
int __qam_set_ext_data(struct db *, const char *);
int __qam_metachk(struct db *, const char *, QMETA *);
int __qam_new_file(struct db *, DB_THREAD_INFO *, DB_TXN *, DB_FH *, const char *);
int __qam_incfirst_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_mvptr_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_del_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_delext_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_add_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __qam_stat(DBC *, void *, uint32_t);
int __qam_stat_print(DBC *, uint32_t);
int __db_no_queue_am(struct __env *);
int __qam_31_qammeta(struct db *, char *, uint8_t *);
int __qam_32_qammeta(struct db *, char *, uint8_t *);
int __qam_vrfy_meta(struct db *, VRFY_DBINFO *, QMETA *, db_pgno_t, uint32_t);
int __qam_meta2pgset(struct db *, VRFY_DBINFO *, struct db *);
int __qam_vrfy_data(struct db *, VRFY_DBINFO *, QPAGE *, db_pgno_t, uint32_t);
int __qam_vrfy_structure(struct db *, VRFY_DBINFO *, uint32_t);
int __qam_vrfy_walkqueue(struct db *, VRFY_DBINFO *, void *, int (*)(void *, const void *), uint32_t);
int __qam_salvage(struct db *, VRFY_DBINFO *, db_pgno_t, PAGE *, void *, int (*)(void *, const void *),
                  uint32_t);

#if defined(__cplusplus)
}
#endif
#endif /* !_qam_ext_h_ */
