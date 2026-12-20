#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _mp_ext_h_
#define _mp_ext_h_

#include "dbinc/db_mpool_fstat.h"
#include "dbinc/db_mpool_stat.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __memp_alloc(DB_MPOOL *, REGINFO *, MPOOLFILE *, size_t, roff_t *, void *);
void __memp_free(REGINFO *, void *);
int __memp_purge_obsolete(struct __env *);
int __memp_bh_pinned(struct __env *, REGINFO *, BH *);
int __memp_backup_open(struct __env *, DB_MPOOLFILE *, const char *, const char *, uint32_t, DB_FH **,
                       void **);
int __memp_backup_mpf(struct __env *, DB_MPOOLFILE *, DB_THREAD_INFO *, db_pgno_t, db_pgno_t, DB_FH *,
                      void *, uint32_t);
int __memp_backup_close(struct __env *, DB_MPOOLFILE *, const char *, DB_FH *, void *HANDLE);
int __memp_failchk(struct __env *);
int __memp_bhwrite(DB_MPOOL *, DB_MPOOL_HASH *, MPOOLFILE *, BH *, int);
int __memp_pgread(DB_MPOOLFILE *, BH *, int);
int __memp_bhwrite_async(DB_MPOOL *, DB_MPOOL_HASH *, MPOOLFILE *, BH *, struct __db_aio_context *,
                         MEMP_AIO_W *, int *);
int __memp_aio_drain(struct __env *, DB_MPOOL *, struct __db_aio_context *, MEMP_AIO_W *, int, int *);
int __memp_pg(DB_MPOOLFILE *, db_pgno_t, void *, int);
int __memp_bhfree(DB_MPOOL *, REGINFO *, MPOOLFILE *, DB_MPOOL_HASH *, BH *, uint32_t);
int __memp_fget_pp(DB_MPOOLFILE *, db_pgno_t *, DB_TXN *, uint32_t, void *);
int __memp_fget(DB_MPOOLFILE *, db_pgno_t *, DB_THREAD_INFO *, DB_TXN *, uint32_t, void *);
int __memp_fget_opt(DB_MPOOLFILE *, db_pgno_t *, DB_THREAD_INFO *, BH_SAMPLE *, void *);
int __memp_fget_opt_valid(BH_SAMPLE *);
void __memp_fget_opt_release(struct __env *, DB_THREAD_INFO *, BH_SAMPLE *);
int __memp_fcreate_pp(DB_ENV *, DB_MPOOLFILE **, uint32_t);
int __memp_fcreate(struct __env *, DB_MPOOLFILE **);
int __memp_set_clear_len(DB_MPOOLFILE *, uint32_t);
int __memp_get_fileid(DB_MPOOLFILE *, uint8_t *);
int __memp_set_fileid(DB_MPOOLFILE *, uint8_t *);
int __memp_get_flags(DB_MPOOLFILE *, uint32_t *);
int __memp_set_flags(DB_MPOOLFILE *, uint32_t, int);
int __memp_get_ftype(DB_MPOOLFILE *, int *);
int __memp_set_ftype(DB_MPOOLFILE *, int);
int __memp_set_lsn_offset(DB_MPOOLFILE *, int32_t);
int __memp_get_pgcookie(DB_MPOOLFILE *, struct db_dbt *);
int __memp_set_pgcookie(DB_MPOOLFILE *, struct db_dbt *);
int __memp_get_priority(DB_MPOOLFILE *, DB_CACHE_PRIORITY *);
int __memp_get_last_pgno(DB_MPOOLFILE *, db_pgno_t *);
char *__memp_fn(DB_MPOOLFILE *);
char *__memp_fns(DB_MPOOL *, MPOOLFILE *);
int __memp_fopen_pp(DB_MPOOLFILE *, const char *, uint32_t, int, size_t);
int __memp_fopen(DB_MPOOLFILE *, MPOOLFILE *, const char *, const char **, uint32_t, int, size_t);
int __memp_fclose_pp(DB_MPOOLFILE *, uint32_t);
int __memp_fclose(DB_MPOOLFILE *, uint32_t);
int __memp_mf_discard(DB_MPOOL *, MPOOLFILE *, int);
int __memp_inmemlist(struct __env *, char ***, int *);
int __memp_fput_pp(DB_MPOOLFILE *, void *, DB_CACHE_PRIORITY, uint32_t);
int __memp_fput(DB_MPOOLFILE *, DB_THREAD_INFO *, void *, DB_CACHE_PRIORITY);
int __memp_unpin_buffers(struct __env *, DB_THREAD_INFO *);
int __memp_wire(DB_MPOOLFILE *, void *, int *);
int __memp_unwire(DB_MPOOLFILE *, void *);
int __memp_dirty(DB_MPOOLFILE *, void *, DB_THREAD_INFO *, DB_TXN *, DB_CACHE_PRIORITY, uint32_t);
int __memp_shared(DB_MPOOLFILE *, void *);
int __memp_env_create(DB_ENV *);
void __memp_env_destroy(DB_ENV *);
int __memp_get_cachesize(DB_ENV *, uint32_t *, uint32_t *, int *);
int __memp_set_cachesize(DB_ENV *, uint32_t, uint32_t, int);
int __memp_set_config(DB_ENV *, uint32_t, int);
int __memp_get_config(DB_ENV *, uint32_t, int *);
int __memp_get_mp_max_openfd(DB_ENV *, int *);
int __memp_set_mp_max_openfd(DB_ENV *, int);
int __memp_get_mp_max_write(DB_ENV *, int *, db_timeout_t *);
int __memp_set_mp_max_write(DB_ENV *, int, db_timeout_t);
int __memp_get_mp_mmapsize(DB_ENV *, size_t *);
int __memp_set_mp_mmapsize(DB_ENV *, size_t);
int __memp_get_mp_pagesize(DB_ENV *, uint32_t *);
int __memp_set_mp_pagesize(DB_ENV *, uint32_t);
int __memp_get_mp_tablesize(DB_ENV *, uint32_t *);
int __memp_set_mp_tablesize(DB_ENV *, uint32_t);
int __memp_get_mp_mtxcount(DB_ENV *, uint32_t *);
int __memp_set_mp_mtxcount(DB_ENV *, uint32_t);
int __memp_nameop(struct __env *, uint8_t *, const char *, const char *, const char *, int);
int __memp_ftruncate(DB_MPOOLFILE *, DB_TXN *, DB_THREAD_INFO *, db_pgno_t, uint32_t);
int __memp_alloc_freelist(DB_MPOOLFILE *, uint32_t, db_pgno_t **);
int __memp_free_freelist(DB_MPOOLFILE *);
int __memp_get_freelist(DB_MPOOLFILE *, uint32_t *, db_pgno_t **);
int __memp_extend_freelist(DB_MPOOLFILE *, uint32_t, db_pgno_t **);
int __memp_set_last_pgno(DB_MPOOLFILE *, db_pgno_t);
int __memp_bh_settxn(DB_MPOOL *, MPOOLFILE *mfp, BH *, void *);
int __memp_skip_curadj(DBC *, db_pgno_t);
int __memp_bh_freeze(DB_MPOOL *, REGINFO *, DB_MPOOL_HASH *, BH *, int *);
int __memp_bh_thaw(DB_MPOOL *, REGINFO *, DB_MPOOL_HASH *, BH *, BH *);
int __memp_open(struct __env *, int);
int __memp_init(struct __env *, DB_MPOOL *, unsigned int, uint32_t, unsigned int);
uint32_t __memp_max_regions(struct __env *);
uint32_t __memp_region_mutex_count(struct __env *);
int __memp_env_refresh(struct __env *);
int __memp_register_pp(DB_ENV *, int, int (*)(DB_ENV *, db_pgno_t, void *, struct db_dbt *), int (*)(DB_ENV *, db_pgno_t, void *, struct db_dbt *));
int __memp_register(struct __env *, int, int (*)(DB_ENV *, db_pgno_t, void *, struct db_dbt *), int (*)(DB_ENV *, db_pgno_t, void *, struct db_dbt *));
int __memp_get_bucket(struct __env *, MPOOLFILE *, db_pgno_t, REGINFO **, DB_MPOOL_HASH **, uint32_t *);
int __memp_resize(DB_MPOOL *, uint32_t, uint32_t);
int __memp_get_cache_max(DB_ENV *, uint32_t *, uint32_t *);
int __memp_set_cache_max(DB_ENV *, uint32_t, uint32_t);
int __memp_stat_pp(DB_ENV *, struct db_mpool_stat **, struct db_mpool_fstat ***, uint32_t);
int __memp_stat_print_pp(DB_ENV *, uint32_t);
int __memp_stat_print(struct __env *, uint32_t);
void __memp_stat_hash(REGINFO *, MPOOL *, uint32_t *);
int __memp_walk_files(struct __env *, MPOOL *, int(*) __P((struct __env *, MPOOLFILE *, void *, uint32_t *, uint32_t)), void *, uint32_t *, uint32_t);
int __memp_discard_all_mpfs(struct __env *, MPOOL *);
int __memp_sync_pp(DB_ENV *, struct db_lsn *);
int __memp_sync(struct __env *, uint32_t, struct db_lsn *);
int __memp_fsync_pp(DB_MPOOLFILE *);
int __memp_fsync(DB_MPOOLFILE *);
int __mp_xxx_fh(DB_MPOOLFILE *, DB_FH **);
int __memp_sync_int(struct __env *, DB_MPOOLFILE *, uint32_t, uint32_t, uint32_t *, int *);
int __memp_mf_sync(DB_MPOOL *, MPOOLFILE *, int);
int __memp_trickle_pp(DB_ENV *, int, int *);

#if defined(__cplusplus)
}
#endif
#endif /* !_mp_ext_h_ */
