#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
#include <time.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _rep_ext_h_
#define _rep_ext_h_

#include "dbinc/db_log_cursor.h"

#include "dbinc/db_rep_stat.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __rep_bulk_marshal(struct __env *, __rep_bulk_args *, uint8_t *, size_t, size_t *);
int __rep_bulk_unmarshal(struct __env *, __rep_bulk_args *, uint8_t *, size_t, uint8_t **);
int __rep_control_marshal(struct __env *, __rep_control_args *, uint8_t *, size_t, size_t *);
int __rep_control_unmarshal(struct __env *, __rep_control_args *, uint8_t *, size_t, uint8_t **);
int __rep_egen_marshal(struct __env *, __rep_egen_args *, uint8_t *, size_t, size_t *);
int __rep_egen_unmarshal(struct __env *, __rep_egen_args *, uint8_t *, size_t, uint8_t **);
int __rep_fileinfo_marshal(struct __env *, uint32_t, __rep_fileinfo_args *, uint8_t *, size_t, size_t *);
int __rep_fileinfo_unmarshal(struct __env *, uint32_t, __rep_fileinfo_args **, uint8_t *, size_t,
                             uint8_t **);
int __rep_fileinfo_v6_marshal(struct __env *, uint32_t, __rep_fileinfo_v6_args *, uint8_t *, size_t,
                              size_t *);
int __rep_fileinfo_v6_unmarshal(struct __env *, uint32_t, __rep_fileinfo_v6_args **, uint8_t *, size_t,
                                uint8_t **);
int __rep_grant_info_marshal(struct __env *, __rep_grant_info_args *, uint8_t *, size_t, size_t *);
int __rep_grant_info_unmarshal(struct __env *, __rep_grant_info_args *, uint8_t *, size_t, uint8_t **);
int __rep_logreq_marshal(struct __env *, __rep_logreq_args *, uint8_t *, size_t, size_t *);
int __rep_logreq_unmarshal(struct __env *, __rep_logreq_args *, uint8_t *, size_t, uint8_t **);
int __rep_newfile_marshal(struct __env *, __rep_newfile_args *, uint8_t *, size_t, size_t *);
int __rep_newfile_unmarshal(struct __env *, __rep_newfile_args *, uint8_t *, size_t, uint8_t **);
int __rep_update_marshal(struct __env *, uint32_t, __rep_update_args *, uint8_t *, size_t, size_t *);
int __rep_update_unmarshal(struct __env *, uint32_t, __rep_update_args **, uint8_t *, size_t, uint8_t **);
int __rep_vote_info_marshal(struct __env *, __rep_vote_info_args *, uint8_t *, size_t, size_t *);
int __rep_vote_info_unmarshal(struct __env *, __rep_vote_info_args *, uint8_t *, size_t, uint8_t **);
int __rep_vote_info_v5_marshal(struct __env *, __rep_vote_info_v5_args *, uint8_t *, size_t, size_t *);
int __rep_vote_info_v5_unmarshal(struct __env *, __rep_vote_info_v5_args *, uint8_t *, size_t, uint8_t **);
void __rep_lsn_hist_key_marshal(struct __env *, __rep_lsn_hist_key_args *, uint8_t *);
int __rep_lsn_hist_key_unmarshal(struct __env *, __rep_lsn_hist_key_args *, uint8_t *, size_t, uint8_t **);
void __rep_lsn_hist_data_marshal(struct __env *, __rep_lsn_hist_data_args *, uint8_t *);
int __rep_lsn_hist_data_unmarshal(struct __env *, __rep_lsn_hist_data_args *, uint8_t *, size_t,
                                  uint8_t **);
int __rep_update_req(struct __env *, __rep_control_args *);
int __rep_page_req(struct __env *, DB_THREAD_INFO *, int, __rep_control_args *, struct db_dbt *);
int __rep_update_setup(struct __env *, int, __rep_control_args *, struct db_dbt *, time_t, struct db_lsn *);
int __rep_bulk_page(struct __env *, DB_THREAD_INFO *, int, __rep_control_args *, struct db_dbt *);
int __rep_page(struct __env *, DB_THREAD_INFO *, int, __rep_control_args *, struct db_dbt *);
int __rep_init_cleanup(struct __env *, REP *, int);
int __rep_pggap_req(struct __env *, REP *, __rep_fileinfo_args *, uint32_t);
int __rep_finfo_alloc(struct __env *, __rep_fileinfo_args *, __rep_fileinfo_args **);
int __rep_remove_init_file(struct __env *);
int __rep_reset_init(struct __env *);
int __rep_elect_pp(DB_ENV *, uint32_t, uint32_t, uint32_t);
int __rep_elect_int(struct __env *, uint32_t, uint32_t, uint32_t);
int __rep_vote1(struct __env *, __rep_control_args *, struct db_dbt *, int);
int __rep_vote2(struct __env *, __rep_control_args *, struct db_dbt *, int);
int __rep_update_grant(struct __env *, struct timespec *);
int __rep_islease_granted(struct __env *);
int __rep_lease_table_alloc(struct __env *, uint32_t);
int __rep_lease_grant(struct __env *, __rep_control_args *, struct db_dbt *, int);
int __rep_lease_check(struct __env *, int);
int __rep_lease_refresh(struct __env *);
int __rep_lease_expire(struct __env *);
db_timeout_t __rep_lease_waittime(struct __env *);
int __rep_allreq(struct __env *, __rep_control_args *, int);
int __rep_log(struct __env *, DB_THREAD_INFO *, __rep_control_args *, struct db_dbt *, int, time_t, struct db_lsn *);
int __rep_bulk_log(struct __env *, DB_THREAD_INFO *, __rep_control_args *, struct db_dbt *, time_t, struct db_lsn *);
int __rep_logreq(struct __env *, __rep_control_args *, struct db_dbt *, int);
int __rep_loggap_req(struct __env *, REP *, struct db_lsn *, uint32_t);
int __rep_logready(struct __env *, REP *, time_t, struct db_lsn *);
int __rep_env_create(DB_ENV *);
void __rep_env_destroy(DB_ENV *);
int __rep_get_config(DB_ENV *, uint32_t, int *);
int __rep_set_config(DB_ENV *, uint32_t, int);
int __rep_start_pp(DB_ENV *, struct db_dbt *, uint32_t);
int __rep_start_int(struct __env *, struct db_dbt *, uint32_t);
int __rep_open_sysdb(struct __env *, DB_THREAD_INFO *, DB_TXN *, const char *, uint32_t, struct db **);
int __rep_client_dbinit(struct __env *, int, repdb_t);
int __rep_get_limit(DB_ENV *, uint32_t *, uint32_t *);
int __rep_set_limit(DB_ENV *, uint32_t, uint32_t);
int __rep_set_nsites_pp(DB_ENV *, uint32_t);
int __rep_set_nsites_int(struct __env *, uint32_t);
int __rep_get_nsites(DB_ENV *, uint32_t *);
int __rep_set_priority(DB_ENV *, uint32_t);
int __rep_get_priority(DB_ENV *, uint32_t *);
int __rep_set_timeout(DB_ENV *, int, db_timeout_t);
int __rep_get_timeout(DB_ENV *, int, db_timeout_t *);
int __rep_get_request(DB_ENV *, db_timeout_t *, db_timeout_t *);
int __rep_set_request(DB_ENV *, db_timeout_t, db_timeout_t);
int __rep_set_transport_pp(DB_ENV *, int,
                           int (*)(DB_ENV *, const struct db_dbt *, const struct db_dbt *, const struct db_lsn *, int,
                                   uint32_t));
int __rep_set_transport_int(struct __env *, int,
                            int (*)(DB_ENV *, const struct db_dbt *, const struct db_dbt *, const struct db_lsn *, int,
                                    uint32_t));
int __rep_get_clockskew(DB_ENV *, uint32_t *, uint32_t *);
int __rep_set_clockskew(DB_ENV *, uint32_t, uint32_t);
int __rep_flush(DB_ENV *);
int __rep_sync(DB_ENV *, uint32_t);
int __rep_txn_applied(struct __env *, DB_THREAD_INFO *, DB_COMMIT_INFO *, db_timeout_t);
int __rep_process_message_pp(DB_ENV *, struct db_dbt *, struct db_dbt *, int, struct db_lsn *);
int __rep_process_message_int(struct __env *, struct db_dbt *, struct db_dbt *, int, struct db_lsn *);
int __rep_apply(struct __env *, DB_THREAD_INFO *, __rep_control_args *, struct db_dbt *, struct db_lsn *, int *, struct db_lsn *);
int __rep_process_txn(struct __env *, struct db_dbt *);
int __rep_resend_req(struct __env *, int);
int __rep_check_doreq(struct __env *, REP *);
int __rep_check_missing(struct __env *, uint32_t, struct db_lsn *);
int __rep_open(struct __env *);
int __rep_close_diagfiles(struct __env *);
int __rep_env_refresh(struct __env *);
int __rep_env_close(struct __env *);
int __rep_preclose(struct __env *);
int __rep_closefiles(struct __env *);
int __rep_write_egen(struct __env *, REP *, uint32_t);
int __rep_write_gen(struct __env *, REP *, uint32_t);
int __rep_stat_pp(DB_ENV *, struct db_rep_stat **, uint32_t);
int __rep_stat_print_pp(DB_ENV *, uint32_t);
int __rep_stat_print(struct __env *, uint32_t);
int __rep_bulk_message(struct __env *, REP_BULK *, REP_THROTTLE *, struct db_lsn *, const struct db_dbt *, uint32_t);
int __rep_send_bulk(struct __env *, REP_BULK *, uint32_t);
int __rep_bulk_alloc(struct __env *, REP_BULK *, int, uintptr_t *, uint32_t *, uint32_t);
int __rep_bulk_free(struct __env *, REP_BULK *, uint32_t);
int __rep_send_message(struct __env *, int, uint32_t, struct db_lsn *, const struct db_dbt *, uint32_t, uint32_t);
int __rep_new_master(struct __env *, __rep_control_args *, int);
void __rep_elect_done(struct __env *, REP *);
int __env_rep_enter(struct __env *, int);
int __env_db_rep_exit(struct __env *);
int __db_rep_enter(struct db *, int, int, int);
int __op_handle_enter(struct __env *);
int __op_rep_enter(struct __env *, int, int);
int __op_rep_exit(struct __env *);
int __archive_rep_enter(struct __env *);
int __archive_rep_exit(struct __env *);
int __rep_lockout_archive(struct __env *, REP *);
int __rep_lockout_api(struct __env *, REP *);
int __rep_take_apilockout(struct __env *);
int __rep_clear_apilockout(struct __env *);
int __rep_lockout_apply(struct __env *, REP *, uint32_t);
int __rep_lockout_msg(struct __env *, REP *, uint32_t);
int __rep_send_throttle(struct __env *, int, REP_THROTTLE *, uint32_t, uint32_t);
uint32_t __rep_msg_to_old(uint32_t, uint32_t);
uint32_t __rep_msg_from_old(uint32_t, uint32_t);

int __rep_print_system (struct __env *, uint32_t, const char *, ...) __attribute__ ((__format__ (__printf__, 3, 4)));
int __rep_print (struct __env *, uint32_t, const char *, ...) __attribute__ ((__format__ (__printf__, 3, 4)));

void __rep_print_message (struct __env *, int, __rep_control_args *, char *, uint32_t);
void __rep_fire_event (struct __env *, uint32_t, void *);
void __rep_msg (const struct __env *, const char *);
int __rep_notify_threads (struct __env *, rep_waitreason_t);
int __rep_check_goal (struct __env *, struct rep_waitgoal *);
int __rep_log_backup (struct __env *, struct db_log_cursor *, struct db_lsn *, uint32_t);
int __rep_get_maxpermlsn (struct __env *, struct db_lsn *);
int __rep_is_internal_rep_file (char *);
int __rep_get_datagen (struct __env *, uint32_t *);
int __rep_verify (struct __env *, __rep_control_args *, struct db_dbt *, int, time_t);
int __rep_verify_fail (struct __env *, __rep_control_args *);
int __rep_verify_req (struct __env *, __rep_control_args *, int);
int __rep_dorecovery (struct __env *, struct db_lsn *, struct db_lsn *);
int __rep_verify_match (struct __env *, struct db_lsn *, time_t);

#if defined(__cplusplus)
}
#endif
#endif /* !_rep_ext_h_ */
