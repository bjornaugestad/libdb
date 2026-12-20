#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
#include <time.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _repmgr_ext_h_
#define _repmgr_ext_h_

#include "dbinc/db_repmgr_stat.h"
#include "dbinc/db_repmgr_site.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __repmgr_init_recover(struct __env *, DB_DISTAB *);
void __repmgr_handshake_marshal(struct __env *, __repmgr_handshake_args *, uint8_t *);
int __repmgr_handshake_unmarshal(struct __env *, __repmgr_handshake_args *, uint8_t *, size_t, uint8_t **);
void __repmgr_v3handshake_marshal(struct __env *, __repmgr_v3handshake_args *, uint8_t *);
int __repmgr_v3handshake_unmarshal(struct __env *, __repmgr_v3handshake_args *, uint8_t *, size_t,
                                   uint8_t **);
void __repmgr_v2handshake_marshal(struct __env *, __repmgr_v2handshake_args *, uint8_t *);
int __repmgr_v2handshake_unmarshal(struct __env *, __repmgr_v2handshake_args *, uint8_t *, size_t,
                                   uint8_t **);
void __repmgr_parm_refresh_marshal(struct __env *, __repmgr_parm_refresh_args *, uint8_t *);
int __repmgr_parm_refresh_unmarshal(struct __env *, __repmgr_parm_refresh_args *, uint8_t *, size_t,
                                    uint8_t **);
void __repmgr_permlsn_marshal(struct __env *, __repmgr_permlsn_args *, uint8_t *);
int __repmgr_permlsn_unmarshal(struct __env *, __repmgr_permlsn_args *, uint8_t *, size_t, uint8_t **);
void __repmgr_version_proposal_marshal(struct __env *, __repmgr_version_proposal_args *, uint8_t *);
int __repmgr_version_proposal_unmarshal(struct __env *, __repmgr_version_proposal_args *, uint8_t *, size_t,
                                        uint8_t **);
void __repmgr_version_confirmation_marshal(struct __env *, __repmgr_version_confirmation_args *, uint8_t *);
int __repmgr_version_confirmation_unmarshal(struct __env *, __repmgr_version_confirmation_args *, uint8_t *,
                                            size_t, uint8_t **);
void __repmgr_msg_hdr_marshal(struct __env *, __repmgr_msg_hdr_args *, uint8_t *);
int __repmgr_msg_hdr_unmarshal(struct __env *, __repmgr_msg_hdr_args *, uint8_t *, size_t, uint8_t **);
void __repmgr_msg_metadata_marshal(struct __env *, __repmgr_msg_metadata_args *, uint8_t *);
int __repmgr_msg_metadata_unmarshal(struct __env *, __repmgr_msg_metadata_args *, uint8_t *, size_t,
                                    uint8_t **);
int __repmgr_membership_key_marshal(struct __env *, __repmgr_membership_key_args *, uint8_t *, size_t,
                                    size_t *);
int __repmgr_membership_key_unmarshal(struct __env *, __repmgr_membership_key_args *, uint8_t *, size_t,
                                      uint8_t **);
void __repmgr_membership_data_marshal(struct __env *, __repmgr_membership_data_args *, uint8_t *);
int __repmgr_membership_data_unmarshal(struct __env *, __repmgr_membership_data_args *, uint8_t *, size_t,
                                       uint8_t **);
void __repmgr_member_metadata_marshal(struct __env *, __repmgr_member_metadata_args *, uint8_t *);
int __repmgr_member_metadata_unmarshal(struct __env *, __repmgr_member_metadata_args *, uint8_t *, size_t,
                                       uint8_t **);
int __repmgr_gm_fwd_marshal(struct __env *, __repmgr_gm_fwd_args *, uint8_t *, size_t, size_t *);
int __repmgr_gm_fwd_unmarshal(struct __env *, __repmgr_gm_fwd_args *, uint8_t *, size_t, uint8_t **);
void __repmgr_membr_vers_marshal(struct __env *, __repmgr_membr_vers_args *, uint8_t *);
int __repmgr_membr_vers_unmarshal(struct __env *, __repmgr_membr_vers_args *, uint8_t *, size_t,
                                  uint8_t **);
int __repmgr_site_info_marshal(struct __env *, __repmgr_site_info_args *, uint8_t *, size_t, size_t *);
int __repmgr_site_info_unmarshal(struct __env *, __repmgr_site_info_args *, uint8_t *, size_t, uint8_t **);
void __repmgr_connect_reject_marshal(struct __env *, __repmgr_connect_reject_args *, uint8_t *);
int __repmgr_connect_reject_unmarshal(struct __env *, __repmgr_connect_reject_args *, uint8_t *, size_t,
                                      uint8_t **);
int __repmgr_member_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __repmgr_init_print(struct __env *, DB_DISTAB *);
int __repmgr_init_election(struct __env *, uint32_t);
int __repmgr_claim_victory(struct __env *);
int __repmgr_turn_on_elections(struct __env *);
int __repmgr_start(DB_ENV *, int, uint32_t);
int __repmgr_valid_config(struct __env *, uint32_t);
int __repmgr_autostart(struct __env *);
int __repmgr_start_selector(struct __env *);
int __repmgr_close(struct __env *);
int __repmgr_stop(struct __env *);
int __repmgr_set_ack_policy(DB_ENV *, int);
int __repmgr_get_ack_policy(DB_ENV *, int *);
int __repmgr_env_create(struct __env *, DB_REP *);
void __repmgr_env_destroy(struct __env *, DB_REP *);
int __repmgr_stop_threads(struct __env *);
int __repmgr_local_site(DB_ENV *, DB_SITE **);
int __repmgr_channel(DB_ENV *, int, DB_CHANNEL **, uint32_t);
int __repmgr_set_msg_dispatch(DB_ENV *, void (*)(DB_ENV *, DB_CHANNEL *, struct db_dbt *, uint32_t, uint32_t),
                              uint32_t);
int __repmgr_send_msg(DB_CHANNEL *, struct db_dbt *, uint32_t, uint32_t);
int __repmgr_send_request(DB_CHANNEL *, struct db_dbt *, uint32_t, struct db_dbt *, db_timeout_t, uint32_t);
int __repmgr_send_response(DB_CHANNEL *, struct db_dbt *, uint32_t, uint32_t);
int __repmgr_channel_close(DB_CHANNEL *, uint32_t);
int __repmgr_channel_timeout(DB_CHANNEL *, db_timeout_t);
int __repmgr_send_request_inval(DB_CHANNEL *, struct db_dbt *, uint32_t, struct db_dbt *, db_timeout_t, uint32_t);
int __repmgr_channel_close_inval(DB_CHANNEL *, uint32_t);
int __repmgr_channel_timeout_inval(DB_CHANNEL *, db_timeout_t);
int __repmgr_join_group(struct __env *);
int __repmgr_site(DB_ENV *, const char *, unsigned int, DB_SITE **, uint32_t);
int __repmgr_site_by_eid(DB_ENV *, int, DB_SITE **);
int __repmgr_get_site_address(DB_SITE *, const char **, unsigned int *);
int __repmgr_get_eid(DB_SITE *, int *);
int __repmgr_get_config(DB_SITE *, uint32_t, uint32_t *);
int __repmgr_site_config(DB_SITE *, uint32_t, uint32_t);
int __repmgr_site_close(DB_SITE *);
void *__repmgr_msg_thread(void *);
int __repmgr_send_err_resp(struct __env *, CHANNEL *, int);
int __repmgr_handle_event(struct __env *, uint32_t, void *);
int __repmgr_update_membership(struct __env *, DB_THREAD_INFO *, int, uint32_t);
int __repmgr_set_gm_version(struct __env *, DB_THREAD_INFO *, DB_TXN *, uint32_t);
int __repmgr_setup_gmdb_op(struct __env *, DB_THREAD_INFO *, DB_TXN **, uint32_t);
int __repmgr_cleanup_gmdb_op(struct __env *, int);
int __repmgr_hold_master_role(struct __env *, REPMGR_CONNECTION *);
int __repmgr_rlse_master_role(struct __env *);
int __repmgr_set_sites(struct __env *);
int __repmgr_connect(struct __env *, repmgr_netaddr_t *, REPMGR_CONNECTION **, int *);
int __repmgr_send(DB_ENV *, const struct db_dbt *, const struct db_dbt *, const struct db_lsn *, int, uint32_t);
int __repmgr_sync_siteaddr(struct __env *);
int __repmgr_send_broadcast(struct __env *, unsigned int, const struct db_dbt *, const struct db_dbt *, unsigned int *, unsigned int *, int *);
int __repmgr_send_one(struct __env *, REPMGR_CONNECTION *, unsigned int, const struct db_dbt *, const struct db_dbt *, db_timeout_t);
int __repmgr_send_many(struct __env *, REPMGR_CONNECTION *, REPMGR_IOVECS *, db_timeout_t);
int __repmgr_send_own_msg(struct __env *, REPMGR_CONNECTION *, uint32_t, uint8_t *, uint32_t);
int __repmgr_write_iovecs(struct __env *, REPMGR_CONNECTION *, REPMGR_IOVECS *, size_t *);
int __repmgr_bust_connection(struct __env *, REPMGR_CONNECTION *);
int __repmgr_disable_connection(struct __env *, REPMGR_CONNECTION *);
int __repmgr_cleanup_defunct(struct __env *, REPMGR_CONNECTION *);
int __repmgr_close_connection(struct __env *, REPMGR_CONNECTION *);
int __repmgr_decr_conn_ref(struct __env *, REPMGR_CONNECTION *);
int __repmgr_destroy_conn(struct __env *, REPMGR_CONNECTION *);
int __repmgr_pack_netaddr(struct __env *, const char *, unsigned int, repmgr_netaddr_t *);
int __repmgr_getaddr(struct __env *, const char *, unsigned int, int, ADDRINFO **);
int __repmgr_listen(struct __env *);
int __repmgr_net_close(struct __env *);
void __repmgr_net_destroy(struct __env *, DB_REP *);
int __repmgr_thread_start(struct __env *, REPMGR_RUNNABLE *);
int __repmgr_thread_join(REPMGR_RUNNABLE *);
int __repmgr_set_nonblock_conn(REPMGR_CONNECTION *);
int __repmgr_set_nonblocking(int);
int __repmgr_wake_waiters(struct __env *, waiter_t *);
int __repmgr_await_cond(struct __env *, PREDICATE, void *, db_timeout_t, waiter_t *);
int __repmgr_await_gmdbop(struct __env *);
void __repmgr_compute_wait_deadline(struct __env *, struct timespec *, db_timeout_t);
int __repmgr_await_drain(struct __env *, REPMGR_CONNECTION *, db_timeout_t);
int __repmgr_alloc_cond(cond_var_t *);
int __repmgr_free_cond(cond_var_t *);
void __repmgr_env_create_pf(DB_REP *);
int __repmgr_create_mutex_pf(mgr_mutex_t *);
int __repmgr_destroy_mutex_pf(mgr_mutex_t *);
int __repmgr_init(struct __env *);
int __repmgr_deinit(struct __env *);
int __repmgr_init_waiters(struct __env *, waiter_t *);
int __repmgr_destroy_waiters(struct __env *, waiter_t *);
int __repmgr_lock_mutex(mgr_mutex_t *);
int __repmgr_unlock_mutex(mgr_mutex_t *);
int __repmgr_signal(cond_var_t *);
int __repmgr_wake_msngers(struct __env *, unsigned int);
int __repmgr_wake_main_thread(struct __env *);
int __repmgr_writev(int, db_iovec_t *, int, size_t *);
int __repmgr_readv(int, db_iovec_t *, int, size_t *);
int __repmgr_select_loop(struct __env *);
int __repmgr_queue_destroy(struct __env *);
int __repmgr_queue_get(struct __env *, REPMGR_MESSAGE **, REPMGR_RUNNABLE *);
int __repmgr_queue_put(struct __env *, REPMGR_MESSAGE *);
int __repmgr_queue_size(struct __env *);
int __repmgr_member_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
void *__repmgr_select_thread(void *);
int __repmgr_bow_out(struct __env *);
int __repmgr_accept(struct __env *);
int __repmgr_compute_timeout(struct __env *, struct timespec *);
REPMGR_SITE *__repmgr_connected_master(struct __env *);
int __repmgr_check_timeouts(struct __env *);
int __repmgr_first_try_connections(struct __env *);
int __repmgr_send_v1_handshake(struct __env *, REPMGR_CONNECTION *, void *, size_t);
int __repmgr_read_from_site(struct __env *, REPMGR_CONNECTION *);
int __repmgr_read_conn(REPMGR_CONNECTION *);
int __repmgr_prepare_simple_input(struct __env *, REPMGR_CONNECTION *, __repmgr_msg_hdr_args *);
int __repmgr_send_handshake(struct __env *, REPMGR_CONNECTION *, void *, size_t, uint32_t);
int __repmgr_find_version_info(struct __env *, REPMGR_CONNECTION *, struct db_dbt *);
int __repmgr_write_some(struct __env *, REPMGR_CONNECTION *);
int __repmgr_stat_pp(DB_ENV *, struct db_repmgr_stat **, uint32_t);
int __repmgr_stat_print_pp(DB_ENV *, uint32_t);
int __repmgr_stat_print(struct __env *, uint32_t);
int __repmgr_site_list(DB_ENV *, unsigned int *, struct db_repmgr_site **);
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_close(struct __env *);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_get_ack_policy(DB_ENV *, int *);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_set_ack_policy(DB_ENV *, int);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_site(DB_ENV *, const char *, unsigned int, DB_SITE **, uint32_t);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_site_by_eid(DB_ENV *, int, DB_SITE **);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_local_site(DB_ENV *, DB_SITE **);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_site_list(DB_ENV *, unsigned int *, struct db_repmgr_site **);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_start(DB_ENV *, int, uint32_t);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_stat_pp(DB_ENV *, struct db_repmgr_stat **, uint32_t);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_stat_print_pp(DB_ENV *, uint32_t);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_handle_event(struct __env *, uint32_t, void *);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_channel(DB_ENV *, int, DB_CHANNEL **, uint32_t);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_set_msg_dispatch(DB_ENV *, void (*)(DB_ENV *, DB_CHANNEL *, struct db_dbt *, uint32_t, uint32_t),
                              uint32_t);
#endif
#ifndef HAVE_REPLICATION_THREADS
int __repmgr_init_recover(struct __env *, DB_DISTAB *);
#endif
int __repmgr_schedule_connection_attempt(struct __env *, int, int);
int __repmgr_is_server(struct __env *, REPMGR_SITE *);
void __repmgr_reset_for_reading(REPMGR_CONNECTION *);
int __repmgr_new_connection(struct __env *, REPMGR_CONNECTION **, int, int);
int __repmgr_set_keepalive(struct __env *, REPMGR_CONNECTION *);
int __repmgr_new_site(struct __env *, REPMGR_SITE **, const char *, unsigned int);
int __repmgr_create_mutex(struct __env *, mgr_mutex_t **);
int __repmgr_destroy_mutex(struct __env *, mgr_mutex_t *);
void __repmgr_cleanup_netaddr(struct __env *, repmgr_netaddr_t *);
void __repmgr_iovec_init(REPMGR_IOVECS *);
void __repmgr_add_buffer(REPMGR_IOVECS *, void *, size_t);
void __repmgr_add_dbt(REPMGR_IOVECS *, const struct db_dbt *);
int __repmgr_update_consumed(REPMGR_IOVECS *, size_t);
int __repmgr_prepare_my_addr(struct __env *, struct db_dbt *);
int __repmgr_get_nsites(struct __env *, uint32_t *);
int __repmgr_thread_failure(struct __env *, int);
char *__repmgr_format_eid_loc(DB_REP *, REPMGR_CONNECTION *, char *);
char *__repmgr_format_site_loc(REPMGR_SITE *, char *);
char *__repmgr_format_addr_loc(repmgr_netaddr_t *, char *);
int __repmgr_repstart(struct __env *, uint32_t);
int __repmgr_become_master(struct __env *);
int __repmgr_each_connection(struct __env *, CONNECTION_ACTION, void *, int);
int __repmgr_open(struct __env *, void *);
int __repmgr_join(struct __env *, void *);
int __repmgr_env_refresh(struct __env *env);
int __repmgr_share_netaddrs(struct __env *, void *, unsigned int, unsigned int);
int __repmgr_copy_in_added_sites(struct __env *);
int __repmgr_init_new_sites(struct __env *, int, int);
int __repmgr_failchk(struct __env *);
int __repmgr_master_is_known(struct __env *);
int __repmgr_stable_lsn(struct __env *, struct db_lsn *);
int __repmgr_send_sync_msg(struct __env *, REPMGR_CONNECTION *, uint32_t, uint8_t *, uint32_t);
int __repmgr_marshal_member_list(struct __env *, uint8_t **, size_t *);
int __repmgr_refresh_membership(struct __env *, uint8_t *, size_t);
int __repmgr_reload_gmdb(struct __env *);
int __repmgr_gmdb_version_cmp(struct __env *, uint32_t, uint32_t);
int __repmgr_init_save(struct __env *, struct db_dbt *);
int __repmgr_init_restore(struct __env *, struct db_dbt *);
int __repmgr_defer_op(struct __env *, uint32_t);
void __repmgr_fire_conn_err_event(struct __env *, REPMGR_CONNECTION *, int);
void __repmgr_print_conn_err(struct __env *, repmgr_netaddr_t *, int);
int __repmgr_become_client(struct __env *);
REPMGR_SITE *__repmgr_lookup_site(struct __env *, const char *, unsigned int);
int __repmgr_find_site(struct __env *, const char *, unsigned int, int *);
int __repmgr_set_membership(struct __env *, const char *, unsigned int, uint32_t);
int __repmgr_bcast_parm_refresh(struct __env *);
int __repmgr_chg_prio(struct __env *, uint32_t, uint32_t);
int __repmgr_bcast_own_msg(struct __env *, uint32_t, uint8_t *, size_t);

#if defined(__cplusplus)
}
#endif
#endif /* !_repmgr_ext_h_ */
