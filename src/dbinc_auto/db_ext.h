#include "dbinc/db_msgbuf.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _db_ext_h_
#define _db_ext_h_

#include "dbinc/db_lock.h"

#include "dbinc/db_compact.h"

#include "dbinc/db_key_range.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __crdel_init_recover(struct __env *, DB_DISTAB *);
int __crdel_metasub_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_create_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_rename_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_remove_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_init_print(struct __env *, DB_DISTAB *);
int __crdel_metasub_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_create_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_rename_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __crdel_inmem_remove_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_master_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, uint32_t, int, struct db **);
int __db_master_update(struct db *, struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, DBTYPE, mu_action,
                       const char *, uint32_t);
int __env_dbreg_setup(struct db *, DB_TXN *, const char *, const char *, uint32_t);
int __env_setup(struct db *, DB_TXN *, const char *, const char *, uint32_t, uint32_t);
int __env_mpool(struct db *, const char *, uint32_t);
int __db_close(struct db *, DB_TXN *, uint32_t);
int __db_refresh(struct db *, DB_TXN *, uint32_t, int *, int);
int __db_log_page(struct db *, DB_TXN *, struct db_lsn *, db_pgno_t, PAGE *);
int __db_walk_cursors(struct db *, DBC *,
                      int(*) __P((DBC *, DBC *, uint32_t *, db_pgno_t, uint32_t, void *)),
                      uint32_t *, db_pgno_t, uint32_t, void *);
int __db_backup_name(struct __env *, const char *, DB_TXN *, char **);
#ifdef CONFIG_TEST
int __db_testcopy(struct __env *, struct db *, const char *);
#endif
int __db_testdocopy(struct __env *, const char *);
uint32_t __db_cursor_part(struct db *);
int __db_cq_active_any(struct db *);
int __db_cursor_int(struct db *, DB_THREAD_INFO *, DB_TXN *, DBTYPE, db_pgno_t, int, DB_LOCKER *, DBC **);
int __db_put(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_del(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_dbt *, uint32_t);
int __db_sync(struct db *);
int __db_associate(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db *,
                   int (*)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *), uint32_t);
int __db_secondary_close(struct db *, uint32_t);
int __db_associate_foreign(struct db *, struct db *, int (*)(struct db *, const struct db_dbt *, struct db_dbt *, const struct db_dbt *, int *),
                           uint32_t);
int __db_init_recover(struct __env *, DB_DISTAB *);
int __db_addrem_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_addrem_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_big_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_big_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_ovref_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_relink_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_debug_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_noop_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_alloc_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_alloc_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_free_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_free_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_cksum_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_freedata_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_freedata_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_init_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_sort_44_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_trunc_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_realloc_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_relink_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_merge_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pgno_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_init_print(struct __env *, DB_DISTAB *);
int __db_dbbackup_pp(DB_ENV *, const char *, const char *, uint32_t);
int __db_dbbackup(DB_ENV *, DB_THREAD_INFO *, const char *, const char *, uint32_t);
int __db_backup_pp(DB_ENV *, const char *, uint32_t);
int __dbc_close(DBC *);
int __dbc_destroy(DBC *);
int __dbc_cmp(DBC *, DBC *, int *);
int __dbc_count(DBC *, db_recno_t *);
int __dbc_del(DBC *, uint32_t);
int __dbc_idel(DBC *, uint32_t);
#ifdef HAVE_COMPRESSION
int __dbc_bulk_del(DBC *, struct db_dbt *, uint32_t);
#endif
int __dbc_dup(DBC *, DBC **, uint32_t);
int __dbc_idup(DBC *, DBC **, uint32_t);
int __dbc_newopd(DBC *, db_pgno_t, DBC *, DBC **);
int __dbc_get(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __dbc_iget(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __dbc_put(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __dbc_iput(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_duperr(struct db *, uint32_t);
int __dbc_cleanup(DBC *, DBC *, int);
int __dbc_secondary_get_pp(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __dbc_pget(DBC *, struct db_dbt *, struct db_dbt *, struct db_dbt *, uint32_t);
int __dbc_del_primary(DBC *);
int __db_s_first(struct db *, struct db **);
int __db_s_next(struct db **, DB_TXN *);
int __db_s_done(struct db *, DB_TXN *);
int __db_buildpartial(struct db *, struct db_dbt *, struct db_dbt *, struct db_dbt *);
uint32_t __db_partsize(uint32_t, struct db_dbt *);
#ifndef NDEBUG
void __db_check_skeyset(struct db *, struct db_dbt *);
#endif
int __cdsgroup_begin(struct __env *, DB_TXN **);
int __cdsgroup_begin_pp(DB_ENV *, DB_TXN **);
int __db_compact_int(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_dbt *, struct db_dbt *, struct db_compact *, uint32_t, struct db_dbt *);
int __db_exchange_page(DBC *, PAGE **, PAGE *, db_pgno_t, int, int *);
int __db_truncate_overflow(DBC *, db_pgno_t, PAGE **, struct db_compact *, int *);
int __db_truncate_root(DBC *, PAGE *, uint32_t, db_pgno_t *, uint32_t, int *);
int __db_find_free(DBC *, uint32_t, uint32_t, db_pgno_t, db_pgno_t *);
int __db_relink(DBC *, PAGE *, PAGE *, db_pgno_t);
int __db_move_metadata(DBC *, DBMETA **, struct db_compact *, int *);
int __db_pgin(DB_ENV *, db_pgno_t, void *, struct db_dbt *);
int __db_pgout(DB_ENV *, db_pgno_t, void *, struct db_dbt *);
int __db_decrypt_pg(struct __env *, struct db *, PAGE *);
int __db_encrypt_and_checksum_pg(struct __env *, struct db *, PAGE *);
void __db_metaswap(PAGE *);
int __db_byteswap(struct db *, db_pgno_t, PAGE *, size_t, int);
int __db_pageswap(struct __env *, struct db *, void *, size_t, struct db_dbt *, int);
void __db_recordswap(uint32_t, uint32_t, void *, void *, uint32_t);
int __db_dispatch(struct __env *, DB_DISTAB *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_add_recovery(DB_ENV *, DB_DISTAB *, int (*)(DB_ENV *, struct db_dbt *, struct db_lsn *, db_recops),
                      uint32_t);
int __db_add_recovery_int(struct __env *, DB_DISTAB *, int (*)(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *),
                          uint32_t);
int __db_txnlist_init(struct __env *, DB_THREAD_INFO *, uint32_t, uint32_t, struct db_lsn *, DB_TXNHEAD **);
int __db_txnlist_add(struct __env *, DB_TXNHEAD *, uint32_t, uint32_t, struct db_lsn *);
int __db_txnlist_remove(struct __env *, DB_TXNHEAD *, uint32_t);
void __db_txnlist_ckp(DB_TXNHEAD *, struct db_lsn *);
void __db_txnlist_end(struct __env *, DB_TXNHEAD *);
int __db_txnlist_find(struct __env *, DB_TXNHEAD *, uint32_t, uint32_t *);
int __db_txnlist_update(struct __env *, DB_TXNHEAD *, uint32_t, uint32_t, struct db_lsn *, uint32_t *, int);
int __db_txnlist_gen(struct __env *, DB_TXNHEAD *, int, uint32_t, uint32_t);
int __db_txnlist_lsnadd(struct __env *, DB_TXNHEAD *, struct db_lsn *);
int __db_txnlist_lsnget(struct __env *, DB_TXNHEAD *, struct db_lsn *, uint32_t);
int __db_txnlist_lsninit(struct __env *, DB_TXNHEAD *, struct db_lsn *);
void __db_txnlist_print(DB_TXNHEAD *);
int __db_ditem_nolog(DBC *, PAGE *, uint32_t, uint32_t);
int __db_ditem(DBC *, PAGE *, uint32_t, uint32_t);
int __db_pitem_nolog(DBC *, PAGE *, uint32_t, uint32_t, struct db_dbt *, struct db_dbt *);
int __db_pitem(DBC *, PAGE *, uint32_t, uint32_t, struct db_dbt *, struct db_dbt *);
int __db_associate_pp(struct db *, DB_TXN *, struct db *, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *),
                      uint32_t);
int __db_close_pp(struct db *, uint32_t);
int __db_cursor_pp(struct db *, DB_TXN *, DBC **, uint32_t);
int __db_cursor(struct db *, DB_THREAD_INFO *, DB_TXN *, DBC **, uint32_t);
int __db_del_pp(struct db *, DB_TXN *, struct db_dbt *, uint32_t);
int __db_exists(struct db *, DB_TXN *, struct db_dbt *, uint32_t);
int __db_fd_pp(struct db *, int *);
int __db_get_pp(struct db *, DB_TXN *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_get(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_join_pp(struct db *, DBC **, DBC **, uint32_t);
int __db_key_range_pp(struct db *, DB_TXN *, struct db_dbt *, struct db_key_range *, uint32_t);
int __db_open_pp(struct db *, DB_TXN *, const char *, const char *, DBTYPE, uint32_t, int);
int __db_pget_pp(struct db *, DB_TXN *, struct db_dbt *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_pget(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_dbt *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_put_pp(struct db *, DB_TXN *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_compact_pp(struct db *, DB_TXN *, struct db_dbt *, struct db_dbt *, struct db_compact *, uint32_t, struct db_dbt *);
int __db_associate_foreign_pp(struct db *, struct db *, int (*)(struct db *, const struct db_dbt *, struct db_dbt *, const struct db_dbt *, int *),
                              uint32_t);
int __db_sync_pp(struct db *, uint32_t);
int __dbc_close_pp(DBC *);
int __dbc_cmp_pp(DBC *, DBC *, int *, uint32_t);
int __dbc_count_pp(DBC *, db_recno_t *, uint32_t);
int __dbc_del_pp(DBC *, uint32_t);
int __dbc_dup_pp(DBC *, DBC **, uint32_t);
int __dbc_get_pp(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __dbc_get_arg(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_secondary_close_pp(struct db *, uint32_t);
int __dbc_pget_pp(DBC *, struct db_dbt *, struct db_dbt *, struct db_dbt *, uint32_t);
int __dbc_put_pp(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_txn_auto_init(struct __env *, DB_THREAD_INFO *, DB_TXN **);
int __db_txn_auto_resolve(struct __env *, DB_TXN *, int, int);
int __db_join(struct db *, DBC **, DBC **, uint32_t);
int __db_join_close(DBC *);
int __db_secondary_corrupt(struct db *);
int __db_new(DBC *, uint32_t, struct db_lock *, PAGE **);
int __db_free(DBC *, PAGE *, uint32_t);
void __db_freelist_pos(db_pgno_t, db_pgno_t *, uint32_t, uint32_t *);
void __db_freelist_sort(db_pglist_t *, uint32_t);
int __db_pg_truncate(DBC *, DB_TXN *, db_pglist_t *, struct db_compact *, uint32_t *, db_pgno_t,
                     db_pgno_t *, struct db_lsn *, int);
int __db_free_truncate(struct db *, DB_THREAD_INFO *, DB_TXN *, uint32_t, struct db_compact *, db_pglist_t **,
                       uint32_t *, db_pgno_t *);
int __db_lprint(DBC *);
int __db_lget(DBC *, int, db_pgno_t, db_lockmode_t, uint32_t, struct db_lock *);
#ifndef NDEBUG
int __db_haslock(struct __env *, DB_LOCKER *, DB_MPOOLFILE *, db_pgno_t, db_lockmode_t, uint32_t);
#endif
#ifndef NDEBUG
int __db_has_pagelock(struct __env *, DB_LOCKER *, DB_MPOOLFILE *, PAGE *, db_lockmode_t);
#endif
int __db_lput(DBC *, struct db_lock *);
int __db_create_internal(struct db **, struct __env *, uint32_t);
int __dbh_am_chk(struct db *, uint32_t);
int __db_get_flags(struct db *, uint32_t *);
int __db_set_flags(struct db *, uint32_t);
int __db_get_lorder(struct db *, int *);
int __db_set_lorder(struct db *, int);
int __db_set_pagesize(struct db *, uint32_t);
int __db_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, DBTYPE, uint32_t, int,
              db_pgno_t);
int __db_get_open_flags(struct db *, uint32_t *);
int __db_new_file(struct db *, DB_THREAD_INFO *, DB_TXN *, DB_FH *, const char *);
int __db_init_subdb(struct db *, struct db *, const char *, DB_THREAD_INFO *, DB_TXN *);
int __db_chk_meta(struct __env *, struct db *, DBMETA *, uint32_t);
int __db_meta_setup(struct __env *, struct db *, const char *, DBMETA *, uint32_t, uint32_t);
int __db_reopen(DBC *);
int __db_goff(DBC *, struct db_dbt *, uint32_t, db_pgno_t, void **, uint32_t *);
int __db_poff(DBC *, const struct db_dbt *, db_pgno_t *);
int __db_ovref(DBC *, db_pgno_t);
int __db_doff(DBC *, db_pgno_t);
int __db_moff(DBC *, const struct db_dbt *, db_pgno_t, uint32_t, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *),
              int *);
int __db_coff(DBC *, const struct db_dbt *, const struct db_dbt *, int (*)(struct db *, const struct db_dbt *, const struct db_dbt *), int *);
int __db_vrfy_overflow(struct db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __db_vrfy_ovfl_structure(struct db *, VRFY_DBINFO *, db_pgno_t, uint32_t, uint32_t);
int __db_safe_goff(struct db *, VRFY_DBINFO *, db_pgno_t, struct db_dbt *, void *, uint32_t *, uint32_t);
void __db_loadme(void);
int __db_dumptree(struct db *, DB_TXN *, char *, char *, db_pgno_t, db_pgno_t);
const FN *__db_get_flags_fn(void);
int __db_prnpage(struct db *, DB_TXN *, db_pgno_t);
int __db_prpage(struct db *, PAGE *, uint32_t);
const char *__db_lockmode_to_string(db_lockmode_t);
int __db_prpage_int(struct __env *, struct db_msgbuf *, struct db *, char *, PAGE *, uint32_t, uint8_t *, uint32_t);
void __db_prbytes(struct __env *, struct db_msgbuf *, uint8_t *, uint32_t);
void __db_prflags(struct __env *, struct db_msgbuf *, uint32_t, const FN *, const char *, const char *);
int __db_name_to_val(FN const *, char *);
const char *__db_pagetype_to_string(uint32_t);
int __db_dump_pp(struct db *, const char *, int (*)(void *, const void *), void *, int, int);
int __db_dump(struct db *, const char *, int (*)(void *, const void *), void *, int, int);
int __db_prdbt(struct db_dbt *, int, const char *, void *, int (*)(void *, const void *), int, int);
int __db_prheader(struct db *, const char *, int, int, void *, int (*)(void *, const void *),
                  VRFY_DBINFO *, db_pgno_t);
int __db_prfooter(void *, int (*)(void *, const void *));
int __db_pr_callback(void *, const void *);
const char *__db_dbtype_to_string(DBTYPE);
int __db_addrem_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_addrem_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_big_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_big_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_ovref_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_debug_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_noop_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_alloc_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_free_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_freedata_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_cksum_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_init_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_trunc_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_realloc_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_sort_44_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_alloc_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_free_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pg_freedata_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_relink_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_relink_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_merge_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __db_pgno_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
void __db_pglist_swap(uint32_t, void *);
void __db_pglist_print(struct __env *, struct db_msgbuf *, struct db_dbt *);
int __db_traverse_big(DBC *, db_pgno_t, int (*)(DBC *, PAGE *, void *, int *), void *);
int __db_reclaim_callback(DBC *, PAGE *, void *, int *);
int __db_truncate_callback(DBC *, PAGE *, void *, int *);
int __env_dbremove_pp(DB_ENV *, DB_TXN *, const char *, const char *, uint32_t);
int __db_remove_pp(struct db *, const char *, const char *, uint32_t);
int __db_remove(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, uint32_t);
int __db_remove_int(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, uint32_t);
int __db_inmem_remove(struct db *, DB_TXN *, const char *);
int __env_dbrename_pp(DB_ENV *, DB_TXN *, const char *, const char *, const char *, uint32_t);
int __db_rename_pp(struct db *, const char *, const char *, const char *, uint32_t);
int __db_rename_int(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, const char *,
                    uint32_t);
int __db_ret(DBC *, PAGE *, uint32_t, struct db_dbt *, void **, uint32_t *);
int __db_retcopy(struct __env *, struct db_dbt *, void *, uint32_t, void **, uint32_t *);
int __env_fileid_reset_pp(DB_ENV *, const char *, uint32_t);
int __env_fileid_reset(struct __env *, DB_THREAD_INFO *, const char *, int);
int __env_lsn_reset_pp(DB_ENV *, const char *, uint32_t);
int __db_lsn_reset(DB_MPOOLFILE *, DB_THREAD_INFO *);
int __db_compare_both(struct db *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *);
int __db_sort_multiple(struct db *, struct db_dbt *, struct db_dbt *, uint32_t);
int __db_stat_pp(struct db *, DB_TXN *, void *, uint32_t);
int __db_stat_print_pp(struct db *, uint32_t);
int __db_stat_print(struct db *, DB_THREAD_INFO *, uint32_t);
int __db_truncate_pp(struct db *, DB_TXN *, uint32_t *, uint32_t);
int __db_truncate(struct db *, DB_THREAD_INFO *, DB_TXN *, uint32_t *);
int __db_upgrade_pp(struct db *, const char *, uint32_t);
int __db_upgrade(struct db *, const char *, uint32_t);
int __db_lastpgno(struct db *, char *, DB_FH *, db_pgno_t *);
int __db_31_offdup(struct db *, char *, DB_FH *, int, db_pgno_t *);
int __db_verify_pp(struct db *, const char *, const char *, FILE *, uint32_t);
int __db_verify_internal(struct db *, const char *, const char *, void *, int (*)(void *, const void *),
                         uint32_t);
int __db_verify(struct db *, DB_THREAD_INFO *, const char *, const char *, void *,
                int (*)(void *, const void *), void *, void *, uint32_t);
int __db_vrfy_common(struct db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __db_vrfy_datapage(struct db *, VRFY_DBINFO *, PAGE *, db_pgno_t, uint32_t);
int __db_vrfy_meta(struct db *, VRFY_DBINFO *, DBMETA *, db_pgno_t, uint32_t);
void __db_vrfy_struct_feedback(struct db *, VRFY_DBINFO *);
int __db_salvage_pg(struct db *, VRFY_DBINFO *, db_pgno_t, PAGE *, void *, int (*)(void *, const void *),
                    uint32_t);
int __db_salvage_leaf(struct db *, VRFY_DBINFO *, db_pgno_t, PAGE *, void *, int (*)(void *, const void *),
                      uint32_t);
int __db_vrfy_inpitem(struct db *, PAGE *, db_pgno_t, uint32_t, int, uint32_t, uint32_t *, uint32_t *);
int __db_vrfy_duptype(struct db *, VRFY_DBINFO *, db_pgno_t, uint32_t);
int __db_salvage_duptree(struct db *, VRFY_DBINFO *, db_pgno_t, struct db_dbt *, void *,
                         int (*)(void *, const void *), uint32_t);
int __db_vrfy_dbinfo_create(struct __env *, DB_THREAD_INFO *, uint32_t, VRFY_DBINFO **);
int __db_vrfy_dbinfo_destroy(struct __env *, VRFY_DBINFO *);
int __db_vrfy_getpageinfo(VRFY_DBINFO *, db_pgno_t, VRFY_PAGEINFO **);
int __db_vrfy_putpageinfo(struct __env *, VRFY_DBINFO *, VRFY_PAGEINFO *);
int __db_vrfy_pgset(struct __env *, DB_THREAD_INFO *, uint32_t, struct db **);
int __db_vrfy_pgset_get(struct db *, DB_THREAD_INFO *, DB_TXN *, db_pgno_t, int *);
int __db_vrfy_pgset_inc(struct db *, DB_THREAD_INFO *, DB_TXN *, db_pgno_t);
int __db_vrfy_pgset_next(DBC *, db_pgno_t *);
int __db_vrfy_childcursor(VRFY_DBINFO *, DBC **);
int __db_vrfy_childput(VRFY_DBINFO *, db_pgno_t, VRFY_CHILDINFO *);
int __db_vrfy_ccset(DBC *, db_pgno_t, VRFY_CHILDINFO **);
int __db_vrfy_ccnext(DBC *, VRFY_CHILDINFO **);
int __db_vrfy_ccclose(DBC *);
int __db_salvage_init(VRFY_DBINFO *);
int __db_salvage_destroy(VRFY_DBINFO *);
int __db_salvage_getnext(VRFY_DBINFO *, DBC **, db_pgno_t *, uint32_t *, int);
int __db_salvage_isdone(VRFY_DBINFO *, db_pgno_t);
int __db_salvage_markdone(VRFY_DBINFO *, db_pgno_t);
int __db_salvage_markneeded(VRFY_DBINFO *, db_pgno_t, uint32_t);
int __db_vrfy_prdbt(struct db_dbt *, int, const char *, void *, int (*)(void *, const void *), int, int,
                    VRFY_DBINFO *);
int __partition_init(struct db *, uint32_t);
int __partition_set(struct db *, uint32_t, struct db_dbt *, uint32_t (*callback)(struct db *, struct db_dbt *key));
int __partition_set_dirs(struct db *, const char **);
int __partition_open(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, DBTYPE, uint32_t, int, int);
int __partition_get_callback(struct db *, uint32_t *, uint32_t (**callback)(struct db *, struct db_dbt *key));
int __partition_get_keys(struct db *, uint32_t *, struct db_dbt **);
int __partition_get_dirs(struct db *, const char ***);
int __partc_init(DBC *);
int __partc_get(DBC *, struct db_dbt *, struct db_dbt *, uint32_t);
int __partition_close(struct db *, DB_TXN *, uint32_t);
int __partition_sync(struct db *);
int __partition_stat(DBC *, void *, uint32_t);
int __part_truncate(DBC *, uint32_t *);
int __part_compact(struct db *, DB_THREAD_INFO *, DB_TXN *, struct db_dbt *, struct db_dbt *, struct db_compact *, uint32_t, struct db_dbt *);
int __part_lsn_reset(struct db *, DB_THREAD_INFO *);
int __part_fileid_reset(struct __env *, DB_THREAD_INFO *, const char *, uint32_t, int);
int __part_key_range(DBC *, struct db_dbt *, struct db_key_range *, uint32_t);
int __part_remove(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, uint32_t);
int __part_rename(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, const char *);
int __part_verify(struct db *, VRFY_DBINFO *, const char *, void *, int (*)(void *, const void *),
                  uint32_t);
int __part_testdocopy(struct db *, const char *);
int __db_no_partition(struct __env *);

#if defined(__cplusplus)
}
#endif
#endif /* !_db_ext_h_ */
