#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _env_ext_h_
#define _env_ext_h_

#include "dbinc/db_log_cursor.h"

#include "dbinc/db_repmgr_stat.h"
#include "dbinc/db_repmgr_site.h"

#if defined(__cplusplus)
extern "C" {
#endif

void __env_alloc_init(REGINFO *, size_t);
size_t __env_alloc_overhead(void);
size_t __env_alloc_size(size_t);
int __env_alloc(REGINFO *, size_t, void *);
void __env_alloc_free(REGINFO *, void *);
int __env_alloc_extend(REGINFO *, void *, size_t *);
int __env_region_extend(struct __env *, REGINFO *);
uintmax_t __env_elem_size(struct __env *, void *);
void *__env_get_chunk(REGINFO *, void **, uintmax_t *);
void __env_alloc_print(REGINFO *, uint32_t);
int __env_get_backup_config(DB_ENV *, DB_BACKUP_CONFIG, uint32_t *);
int __env_set_backup_config(DB_ENV *, DB_BACKUP_CONFIG, uint32_t);
int __env_get_backup_callbacks(DB_ENV *, int (**)(DB_ENV *, const char *, const char *, void **),
                               int (**)(DB_ENV *, uint32_t, uint32_t, uint32_t, uint8_t *, void *),
                               int (**)(DB_ENV *, const char *, void *));
int __env_set_backup_callbacks(DB_ENV *, int (*)(DB_ENV *, const char *, const char *, void **),
                               int (*)(DB_ENV *, uint32_t, uint32_t, uint32_t, uint8_t *, void *),
                               int (*)(DB_ENV *, const char *, void *));
int __env_read_db_config(struct __env *);
int __env_failchk_pp(DB_ENV *, uint32_t);
int __env_failchk_int(DB_ENV *);
size_t __env_thread_size(struct __env *, size_t);
size_t __env_thread_max(struct __env *);
int __env_thread_init(struct __env *, int);
void __env_thread_destroy(struct __env *);
int __env_set_state(struct __env *, DB_THREAD_INFO **, DB_THREAD_STATE);
char *__env_thread_id_string(DB_ENV *, pid_t, db_threadid_t, char *);
int __db_file_extend(struct __env *, DB_FH *, size_t);
int __db_file_multi_write(struct __env *, const char *);
int __db_file_write(struct __env *, DB_FH *, uint32_t, uint32_t, int);
void __db_env_destroy(DB_ENV *);
int __env_get_memory_init(DB_ENV *, DB_MEM_CONFIG, uint32_t *);
int __env_set_memory_init(DB_ENV *, DB_MEM_CONFIG, uint32_t);
int __env_get_memory_max(DB_ENV *, uint32_t *, uint32_t *);
int __env_set_memory_max(DB_ENV *, uint32_t, uint32_t);
int __env_get_encrypt_flags(DB_ENV *, uint32_t *);
int __env_set_encrypt(DB_ENV *, const char *, uint32_t);
void __env_map_flags(const FLAG_MAP *, unsigned int, uint32_t *, uint32_t *);
void __env_fetch_flags(const FLAG_MAP *, unsigned int, uint32_t *, uint32_t *);
int __env_set_flags(DB_ENV *, uint32_t, int);
int __env_set_backup(struct __env *, int);
int __env_set_data_dir(DB_ENV *, const char *);
int __env_add_data_dir(DB_ENV *, const char *);
int __env_set_create_dir(DB_ENV *, const char *);
int __env_set_metadata_dir(DB_ENV *, const char *);
int __env_set_data_len(DB_ENV *, uint32_t);
int __env_set_intermediate_dir_mode(DB_ENV *, const char *);
void __env_get_errcall(DB_ENV *, void (**)(const DB_ENV *, const char *, const char *));
void __env_set_errcall(DB_ENV *, void (*)(const DB_ENV *, const char *, const char *));
void __env_get_errfile(DB_ENV *, FILE **);
void __env_set_errfile(DB_ENV *, FILE *);
void __env_get_errpfx(DB_ENV *, const char **);
void __env_set_errpfx(DB_ENV *, const char *);
int __env_set_thread_count(DB_ENV *, uint32_t);
void __env_get_msgcall(DB_ENV *, void (**)(const DB_ENV *, const char *));
void __env_set_msgcall(DB_ENV *, void (*)(const DB_ENV *, const char *));
void __env_get_msgfile(DB_ENV *, FILE **);
void __env_set_msgfile(DB_ENV *, FILE *);
int __env_set_paniccall(DB_ENV *, void (*)(DB_ENV *, int));
int __env_set_shm_key(DB_ENV *, long);
int __env_set_tmp_dir(DB_ENV *, const char *);
int __env_set_verbose(DB_ENV *, uint32_t, int);
int __db_mi_env(struct __env *, const char *);
int __db_mi_open(struct __env *, const char *, int);
int __env_not_config(struct __env *, char *, uint32_t);
int __env_set_timeout(DB_ENV *, db_timeout_t, uint32_t);
int __db_appname(struct __env *, APPNAME, const char *, const char **, char **);
int __db_tmp_open(struct __env *, uint32_t, DB_FH **);
int __env_open_pp(DB_ENV *, const char *, uint32_t, int);
int __env_open(DB_ENV *, const char *, uint32_t, int);
int __env_remove(DB_ENV *, const char *, uint32_t);
int __env_config(DB_ENV *, const char *, uint32_t *, int);
int __env_close_pp(DB_ENV *, uint32_t);
int __env_close(DB_ENV *, uint32_t);
int __env_refresh(DB_ENV *, uint32_t, int);
int __env_get_open_flags(DB_ENV *, uint32_t *);
int __env_attach_regions(DB_ENV *, uint32_t, uint32_t, int);
int __db_apprec(struct __env *, DB_THREAD_INFO *, struct db_lsn *, struct db_lsn *, int, uint32_t);
int __env_openfiles(struct __env *, struct db_log_cursor *, void *, struct db_dbt *, struct db_lsn *, struct db_lsn *, double, int);
int __env_init_rec(struct __env *, uint32_t);
int __env_attach(struct __env *, uint32_t *, int, int);
int __env_turn_on(struct __env *);
int __env_turn_off(struct __env *, uint32_t);
void __env_panic_set(const struct __env *, int);
int __env_ref_increment(struct __env *);
int __env_ref_decrement(struct __env *);
int __env_ref_get(DB_ENV *, uint32_t *);
int __env_detach(struct __env *, int);
int __env_remove_env(struct __env *);
int __env_region_attach(struct __env *, REGINFO *, size_t, size_t);
int __env_region_share(struct __env *, REGINFO *);
int __env_region_detach(struct __env *, REGINFO *, int);
int __envreg_register(struct __env *, int *, uint32_t);
int __envreg_unregister(struct __env *, int);
int __envreg_xunlock(struct __env *);
int __envreg_isalive(DB_ENV *, pid_t, db_threadid_t, uint32_t);
uint32_t __env_struct_sig(void);
int __env_stat_print_pp(DB_ENV *, uint32_t);
void __db_print_fh(struct __env *, const char *, DB_FH *, uint32_t);
void __db_print_fileid(struct __env *, uint8_t *, const char *);
void __db_util_pct(struct __env *, const char *, unsigned long, unsigned long);
void __db_dl(struct __env *, const char *, unsigned long);
const char *__env_regenv_tag(struct __env *, db_mutex_t, char *, size_t);
void __db_dl_pct(struct __env *, const char *, unsigned long, int, const char *);
void __db_dlbytes(struct __env *, const char *, unsigned long, unsigned long, unsigned long);
void __db_print_reginfo(struct __env *, REGINFO *, const char *, uint32_t);
int __db_stat_not_built(const struct __env *);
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

#if defined(__cplusplus)
}
#endif
#endif /* !_env_ext_h_ */
