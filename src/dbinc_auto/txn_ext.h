#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
#include <time.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _txn_ext_h_
#define _txn_ext_h_

#include "dbinc/db_lock.h"

#include "dbinc/db_txn_stat.h"
#include "dbinc/db_preplist.h"
#include "dbinc/db_txn_token.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __txn_begin_pp(DB_ENV *, DB_TXN *, DB_TXN **, uint32_t);
int __txn_begin(struct __env *, DB_THREAD_INFO *, DB_TXN *, DB_TXN **, uint32_t);
int __txn_recycle_id(struct __env *, int);
int __txn_continue(struct __env *, DB_TXN *, TXN_DETAIL *, DB_THREAD_INFO *, int);
int __txn_commit(DB_TXN *, uint32_t);
int __txn_abort(DB_TXN *);
int __txn_discard_int(DB_TXN *);
int __txn_prepare(DB_TXN *, uint8_t *);
uint32_t __txn_id(DB_TXN *);
int __txn_get_name(DB_TXN *, const char **);
int __txn_set_name(DB_TXN *, const char *);
int __txn_get_priority(DB_TXN *, uint32_t *);
int __txn_set_priority(DB_TXN *, uint32_t);
int __txn_set_timeout(DB_TXN *, db_timeout_t, uint32_t);
int __txn_activekids(struct __env *, uint32_t, DB_TXN *);
int __txn_force_abort(struct __env *, uint8_t *);
int __txn_preclose(struct __env *);
int __txn_reset(struct __env *);
int __txn_applied_pp(DB_ENV *, struct db_txn_token *, db_timeout_t, uint32_t);
int __txn_init_recover(struct __env *, DB_DISTAB *);
int __txn_regop_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_regop_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_ckp_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_ckp_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_child_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_xa_regop_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_prepare_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_recycle_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_init_print(struct __env *, DB_DISTAB *);
int __txn_checkpoint_pp(DB_ENV *, uint32_t, uint32_t, uint32_t);
int __txn_checkpoint(struct __env *, uint32_t, uint32_t, uint32_t);
int __txn_getactive(struct __env *, struct db_lsn *);
int __txn_getckp(struct __env *, struct db_lsn *);
int __txn_updateckp(struct __env *, struct db_lsn *);
int __txn_failchk(struct __env *);
int __txn_env_create(DB_ENV *);
void __txn_env_destroy(DB_ENV *);
int __txn_get_tx_max(DB_ENV *, uint32_t *);
int __txn_set_tx_max(DB_ENV *, uint32_t);
int __txn_get_tx_timestamp(DB_ENV *, time_t *);
int __txn_set_tx_timestamp(DB_ENV *, time_t *);
int __txn_regop_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_prepare_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_ckp_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_child_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_restore_txn(struct __env *, struct db_lsn *, __txn_prepare_args *);
int __txn_recycle_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_regop_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_ckp_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __txn_recover_pp(DB_ENV *, struct db_preplist *, long, long *, uint32_t);
int __txn_recover(struct __env *, struct db_preplist *, long, long *, uint32_t);
int __txn_get_prepared(struct __env *, XID *, struct db_preplist *, long, long *, uint32_t);
int __txn_openfiles(struct __env *, DB_THREAD_INFO *, struct db_lsn *, int);
int __txn_open(struct __env *);
int __txn_findlastckp(struct __env *, struct db_lsn *, struct db_lsn *);
int __txn_env_refresh(struct __env *);
uint32_t __txn_region_mutex_count(struct __env *);
uint32_t __txn_region_mutex_max(struct __env *);
size_t __txn_region_size(struct __env *);
size_t __txn_region_max(struct __env *);
int __txn_id_set(struct __env *, uint32_t, uint32_t);
int __txn_oldest_reader(struct __env *, struct db_lsn *);
int __txn_reap_si_details(struct __env *);
int __txn_mvcc_mtx_free(struct __env *, DB_TXNREGION *, db_mutex_t *);
int __txn_add_buffer(struct __env *, TXN_DETAIL *);
int __txn_remove_buffer(struct __env *, TXN_DETAIL *, db_mutex_t);
int __txn_stat_pp(DB_ENV *, struct db_txn_stat **, uint32_t);
int __txn_stat_print_pp(DB_ENV *, uint32_t);
int __txn_stat_print(struct __env *, uint32_t);
int __txn_closeevent(struct __env *, DB_TXN *, struct db *);
int __txn_remevent(struct __env *, DB_TXN *, const char *, uint8_t *, int);
void __txn_remrem(struct __env *, DB_TXN *, const char *);
int __txn_lockevent(struct __env *, DB_TXN *, struct db *, struct db_lock *, DB_LOCKER *);
void __txn_remlock(struct __env *, DB_TXN *, struct db_lock *, DB_LOCKER *);
int __txn_doevents(struct __env *, DB_TXN *, int, int);
int __txn_fname_recorded(struct __env *, DB_TXN *, FNAME *);
int __txn_record_fname(struct __env *, DB_TXN *, FNAME *);
int __txn_dref_fname(struct __env *, DB_TXN *);
void __txn_reset_fe_watermarks(DB_TXN *);
void __txn_remove_fe_watermark(DB_TXN *, struct db *);
void __txn_add_fe_watermark(DB_TXN *, struct db *, db_pgno_t);
int __txn_flush_fe_files(DB_TXN *);
int __txn_pg_above_fe_watermark(DB_TXN *, MPOOLFILE *, db_pgno_t);

#if defined(__cplusplus)
}
#endif
#endif /* !_txn_ext_h_ */
