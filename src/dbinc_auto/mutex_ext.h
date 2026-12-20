#ifndef _mutex_ext_h_
#define _mutex_ext_h_

#include "dbinc/db_msgbuf.h"
#include <stdint.h>
#include <time.h>

#if defined(__cplusplus)
extern "C" {
#endif

int __mutex_alloc(struct __env *, int, uint32_t, db_mutex_t *);
int __mutex_alloc_int(struct __env *, int, int, uint32_t, db_mutex_t *);
int __mutex_free(struct __env *, db_mutex_t *);
int __mutex_free_int(struct __env *, int, db_mutex_t *);
int __mutex_refresh(struct __env *, db_mutex_t);
int __mut_failchk(struct __env *);
int __db_fcntl_mutex_init(struct __env *, db_mutex_t, uint32_t);
int __db_fcntl_mutex_lock(struct __env *, db_mutex_t, db_timeout_t);
int __db_fcntl_mutex_trylock(struct __env *, db_mutex_t);
int __db_fcntl_mutex_unlock(struct __env *, db_mutex_t);
int __db_fcntl_mutex_destroy(struct __env *, db_mutex_t);
int __mutex_alloc_pp(DB_ENV *, uint32_t, db_mutex_t *);
int __mutex_free_pp(DB_ENV *, db_mutex_t);
int __mutex_lock_pp(DB_ENV *, db_mutex_t);
int __mutex_unlock_pp(DB_ENV *, db_mutex_t);
int __mutex_get_align(DB_ENV *, uint32_t *);
int __mutex_set_align(DB_ENV *, uint32_t);
int __mutex_get_increment(DB_ENV *, uint32_t *);
int __mutex_set_increment(DB_ENV *, uint32_t);
int __mutex_get_init(DB_ENV *, uint32_t *);
int __mutex_set_init(DB_ENV *, uint32_t);
int __mutex_get_max(DB_ENV *, uint32_t *);
int __mutex_set_max(DB_ENV *, uint32_t);
int __mutex_get_tas_spins(DB_ENV *, uint32_t *);
int __mutex_set_tas_spins(DB_ENV *, uint32_t);
int __db_pthread_mutex_init(struct __env *, db_mutex_t, uint32_t);
#ifndef HAVE_MUTEX_HYBRID
int __db_pthread_mutex_lock(struct __env *, db_mutex_t, db_timeout_t);
#endif
int __db_pthread_mutex_readlock(struct __env *, db_mutex_t);
#ifdef HAVE_MUTEX_HYBRID
int __db_hybrid_mutex_suspend(struct __env *, db_mutex_t, struct timespec *, int);
#endif
int __db_pthread_mutex_unlock(struct __env *, db_mutex_t);
int __db_pthread_mutex_destroy(struct __env *, db_mutex_t);
int __mutex_open(struct __env *, int);
int __mutex_env_refresh(struct __env *);
int __mutex_stat_pp(DB_ENV *, struct db_mutex_stat **, uint32_t);
int __mutex_stat_print_pp(DB_ENV *, uint32_t);
int __mutex_stat_print(struct __env *, uint32_t);
void __mutex_print_debug_single(struct __env *, const char *, db_mutex_t, uint32_t);
void __mutex_print_debug_stats(struct __env *, struct db_msgbuf *, db_mutex_t, uint32_t);
void __mutex_set_wait_info(struct __env *, db_mutex_t, uintmax_t *, uintmax_t *);
void __mutex_clear(struct __env *, db_mutex_t);
int __db_tas_mutex_init(struct __env *, db_mutex_t, uint32_t);
int __db_tas_mutex_lock(struct __env *, db_mutex_t, db_timeout_t);
int __db_tas_mutex_trylock(struct __env *, db_mutex_t);
int __db_tas_mutex_readlock(struct __env *, db_mutex_t);
int __db_tas_mutex_tryreadlock(struct __env *, db_mutex_t);
int __db_tas_mutex_unlock(struct __env *, db_mutex_t);
int __db_tas_mutex_destroy(struct __env *, db_mutex_t);

#if defined(__cplusplus)
}
#endif
#endif
