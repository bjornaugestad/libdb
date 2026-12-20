#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#ifndef _common_ext_h_
#define _common_ext_h_

#include <stdarg.h>
#include <stdint.h>
#include <time.h>

#if defined(__cplusplus)
extern "C" {
#endif

void __clock_set_expires(struct __env *, struct timespec *, db_timeout_t);
int __clock_expired(struct __env *, struct timespec *, struct timespec *);
int __crypto_region_init(struct __env *);
int __db_isbigendian(void);
int __db_byteorder(struct __env *, int);
uint32_t __db_compress_count_int(uint64_t);
int __db_compress_int(uint8_t *, uint64_t);
uint32_t __db_decompress_count_int(const uint8_t *);
int __db_decompress_int(const uint8_t *, uint64_t *);
int __db_decompress_int32(const uint8_t *, uint32_t *);
int __db_fchk(struct __env *, const char *, uint32_t, uint32_t);
int __db_fcchk(struct __env *, const char *, uint32_t, uint32_t, uint32_t);
int __db_ferr(const struct __env *, const char *, int);
int __db_fnl(const struct __env *, const char *);
int __db_pgerr(struct db *, db_pgno_t, int);
int __db_pgfmt(struct __env *, db_pgno_t);
#ifndef NDEBUG
void __db_assert(const struct __env *, const char *, const char *, int);
#endif
int __env_panic_msg(const struct __env *);
int __env_panic(const struct __env *, int);
char *__db_unknown_error(int);
void __db_syserr (const struct __env *, int, const char *, ...) __attribute__ ((__format__ (__printf__, 3, 4)));
void __db_err (const struct __env *, int, const char *, ...) __attribute__ ((__format__ (__printf__, 3, 4)));
void __db_errx (const struct __env *, const char *, ...) __attribute__ ((__format__ (__printf__, 2, 3)));
void db_real_err (const DB_ENV *, int, db_error_set_t, int, const char *, va_list);
void db_real_msg (const DB_ENV *, const char *, va_list);
void __db_errcall (const DB_ENV *, int, db_error_set_t, const char *, va_list);
void __db_errfile (const DB_ENV *, int, db_error_set_t, const char *, va_list);
void __db_msg (const struct __env *, const char *, ...) __attribute__ ((__format__ (__printf__, 2, 3)));
void __db_repmsg (const struct __env *, const char *, ...) __attribute__ ((__format__ (__printf__, 2, 3)));
int __db_unknown_flag (struct __env *, char *, uint32_t);
int __db_unknown_type (struct __env *, char *, DBTYPE);
int __db_unknown_path (struct __env *, char *);
int __db_check_txn (struct db *, DB_TXN *, DB_LOCKER *, int);
int __db_txn_deadlock_err (struct __env *, DB_TXN *);
int __db_not_txn_env (struct __env *);
int __db_rec_toobig (struct __env *, uint32_t, uint32_t);
int __db_rec_repl (struct __env *, uint32_t, uint32_t);
int __dbc_logging (DBC *);
int __db_check_lsn (struct __env *, struct db_lsn *, struct db_lsn *);
int __db_rdonly (const struct __env *, const char *);
int __db_space_err (const struct db *);
int __db_failed (const struct __env *, const char *, pid_t, db_threadid_t);
int __db_getlong (DB_ENV *, const char *, char *, long, long, long *);
int __db_getulong (DB_ENV *, const char *, char *, unsigned long, unsigned long, unsigned long *);
void __db_idspace (uint32_t *, int, uint32_t *, uint32_t *);
uint32_t __db_log2 (uint32_t);
uint32_t __db_tablesize (uint32_t);
void __db_hashinit (void *, uint32_t);
int __dbt_usercopy (struct __env *, struct db_dbt *);
int __db_mkpath (struct __env *, const char *);
uint32_t __db_openflags (int);
int __db_util_arg (char *, char *, int *, char ***);
int __db_util_cache (struct db *, uint32_t *, int *);
int __db_util_logset (const char *, char *);
void __db_util_siginit (void);
int __db_util_interrupted (void);
void __db_util_sigresend (void);
int __db_zero_fill (struct __env *, DB_FH *);
int __db_zero_extend (struct __env *, DB_FH *, db_pgno_t, db_pgno_t, uint32_t);

#if defined(__cplusplus)
}
#endif

#endif
