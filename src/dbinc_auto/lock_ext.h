#include "dbinc/db_msgbuf.h"
#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _lock_ext_h_
#define _lock_ext_h_

#include "dbinc/db_lock.h"
#include "dbinc/db_lockreq.h"

#include "dbinc/db_lock_stat.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __lock_vec_pp(DB_ENV *, uint32_t, uint32_t, struct db_lockreq *, int, struct db_lockreq **);
int __lock_sicleanup(ENV *);
int __lock_sicommit(ENV *, DB_LOCKER *, int);
int __lock_vec(ENV *, DB_LOCKER *, uint32_t, struct db_lockreq *, int, struct db_lockreq **);
int __lock_get_pp(DB_ENV *, uint32_t, uint32_t, struct db_dbt *, db_lockmode_t, struct db_lock *);
int __lock_get(ENV *, DB_LOCKER *, uint32_t, const struct db_dbt *, db_lockmode_t, struct db_lock *);
int __lock_get_internal(DB_LOCKTAB *, DB_LOCKER *, uint32_t, const struct db_dbt *, db_lockmode_t,
                        db_timeout_t, struct db_lock *);
int __lock_put_pp(DB_ENV *, struct db_lock *);
int __lock_put(ENV *, struct db_lock *);
int __lock_downgrade(ENV *, struct db_lock *, db_lockmode_t, uint32_t);
int __lock_locker_same_family(ENV *, DB_LOCKER *, DB_LOCKER *, int *);
int __lock_wakeup(ENV *, const struct db_dbt *);
int __lock_promote(DB_LOCKTAB *, DB_LOCKOBJ *, int *, uint32_t);
int __lock_change(ENV *, struct db_lock *, struct db_lock *);
int __lock_detect_pp(DB_ENV *, uint32_t, uint32_t, int *);
int __lock_detect(ENV *, uint32_t, int *);
int __lock_failchk(ENV *);
int __lock_id_pp(DB_ENV *, uint32_t *);
int __lock_id(ENV *, uint32_t *, DB_LOCKER **);
void __lock_set_thread_id(void *, pid_t, db_threadid_t);
int __lock_id_free_pp(DB_ENV *, uint32_t);
int __lock_id_free(ENV *, DB_LOCKER *);
int __lock_id_set(ENV *, uint32_t, uint32_t);
int __lock_getlocker(DB_LOCKTAB *, uint32_t, int, DB_LOCKER **);
int __lock_getlocker_int(DB_LOCKTAB *, uint32_t, int, DB_LOCKER **);
uint32_t __lock_nlockers(DB_LOCKREGION *);
uint32_t __lock_maxnlockers(DB_LOCKREGION *);
int __lock_addfamilylocker(ENV *, uint32_t, uint32_t, uint32_t);
int __lock_sireap_lockers(ENV *);
int __lock_freelocker(DB_LOCKTAB *, DB_LOCKER *);
int __lock_familyremove(DB_LOCKTAB *, DB_LOCKER *);
int __lock_fix_list(ENV *, struct db_dbt *, uint32_t);
int __lock_get_list(ENV *, DB_LOCKER *, uint32_t, db_lockmode_t, struct db_dbt *);
void __lock_list_print(ENV *, struct db_msgbuf *, struct db_dbt *);
int __lock_env_create(DB_ENV *);
void __lock_env_destroy(DB_ENV *);
int __lock_get_lk_conflicts(DB_ENV *, const uint8_t **, int *);
int __lock_set_lk_conflicts(DB_ENV *, uint8_t *, int);
int __lock_get_lk_detect(DB_ENV *, uint32_t *);
int __lock_set_lk_detect(DB_ENV *, uint32_t);
int __lock_get_lk_max_locks(DB_ENV *, uint32_t *);
int __lock_set_lk_max_locks(DB_ENV *, uint32_t);
int __lock_get_lk_max_lockers(DB_ENV *, uint32_t *);
int __lock_set_lk_max_lockers(DB_ENV *, uint32_t);
int __lock_get_lk_max_objects(DB_ENV *, uint32_t *);
int __lock_set_lk_max_objects(DB_ENV *, uint32_t);
int __lock_get_lk_partitions(DB_ENV *, uint32_t *);
int __lock_set_lk_partitions(DB_ENV *, uint32_t);
int __lock_get_lk_tablesize(DB_ENV *, uint32_t *);
int __lock_set_lk_tablesize(DB_ENV *, uint32_t);
int __lock_set_lk_priority(DB_ENV *, uint32_t, uint32_t);
int __lock_get_lk_priority(DB_ENV *, uint32_t, uint32_t *);
int __lock_get_env_timeout(DB_ENV *, db_timeout_t *, uint32_t);
int __lock_set_env_timeout(DB_ENV *, db_timeout_t, uint32_t);
int __lock_open(ENV *);
int __lock_env_refresh(ENV *);
uint32_t __lock_region_mutex_count(ENV *);
uint32_t __lock_region_mutex_max(ENV *);
size_t __lock_region_max(ENV *);
size_t __lock_region_size(ENV *, size_t);
int __lock_stat_pp(DB_ENV *, struct db_lock_stat **, uint32_t);
int __lock_stat_print_pp(DB_ENV *, uint32_t);
int __lock_stat_print(ENV *, uint32_t);
void __lock_printlock(DB_LOCKTAB *, struct db_msgbuf *mbp, struct __db_lock *, int);
void __lock_printlock_fl(DB_LOCKTAB *, struct db_msgbuf *mbp, struct __db_lock *, int, int);
int __lock_set_timeout(ENV *, DB_LOCKER *, db_timeout_t, uint32_t);
int __lock_set_timeout_internal(ENV *, DB_LOCKER *, db_timeout_t, uint32_t);
int __lock_inherit_timeout(ENV *, DB_LOCKER *, DB_LOCKER *);
uint32_t __lock_ohash(const struct db_dbt *);
uint32_t __lock_lhash(DB_LOCKOBJ *);
int __lock_nomem(ENV *, const char *);

#if defined(__cplusplus)
}
#endif
#endif /* !_lock_ext_h_ */
