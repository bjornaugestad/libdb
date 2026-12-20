#include <stddef.h>
#include <stdint.h>
#include <time.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _os_ext_h_
#define _os_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __os_umalloc(struct __env *, size_t, void *);
int __os_urealloc(struct __env *, size_t, void *);
int __os_strdup(struct __env *, const char *, void *);
int __os_malloc(struct __env *, size_t, void *);
int __os_realloc(struct __env *, size_t, void *);
void __os_gettime(struct __env *, struct timespec *, clockid_t);
int __os_fs_notzero(void);
int __os_support_direct_io(void);
int __os_support_db_register(void);
int __os_support_replication(void);
uint32_t __os_cpu_count(void);
int __os_csprng(struct __env *, void *, size_t);
char *__os_ctime(const time_t *, char *);
int __os_dirlist(struct __env *, const char *, int, char ***, int *);
void __os_dirfree(char **, int);
int __os_fileid(struct __env *, const char *, int, uint8_t *);
int __os_fdlock(struct __env *, DB_FH *, off_t, int, int);
int __os_fsync(struct __env *, DB_FH *);
int __os_getenv(struct __env *, const char *, char **, size_t);
int __os_openhandle(struct __env *, const char *, int, int, DB_FH **);
int __os_closehandle(struct __env *, DB_FH *);
int __os_attach(struct __env *, REGINFO *, REGION *);
int __os_detach(struct __env *, REGINFO *, int);
int __os_mapfile(struct __env *, char *, DB_FH *, size_t, int, void **);
int __os_unmapfile(struct __env *, void *, size_t);
int __os_mkdir(struct __env *, const char *, int);
int __os_open(struct __env *, const char *, uint32_t, uint32_t, int, DB_FH **);
int __os_concat_path(char *, size_t, const char *, const char *);
void __os_id(DB_ENV *, pid_t *, db_threadid_t *);
int __os_rename(struct __env *, const char *, const char *, uint32_t);
int __os_isroot(void);
char *__db_rpath(const char *);
int __os_io(struct __env *, int, DB_FH *, db_pgno_t, uint32_t, uint32_t, uint32_t, uint8_t *, size_t *);
int __os_read(struct __env *, DB_FH *, void *, size_t, size_t *);
int __os_write(const struct __env *, DB_FH *, const void *, size_t, size_t *);
int __os_physwrite(const struct __env *, DB_FH *, const void *, size_t, size_t *);
int __os_seek(const struct __env *, DB_FH *, db_pgno_t, uint32_t, off_t);
int __os_exists(struct __env *, const char *, int *);
int __os_ioinfo(struct __env *, const char *, DB_FH *, uint32_t *, uint32_t *, uint32_t *);
int __os_tmpdir(struct __env *, uint32_t);
int __os_truncate(struct __env *, DB_FH *, db_pgno_t, uint32_t);
void __os_unique_id(struct __env *, uint32_t *);
int __os_unlink(struct __env *, const char *, int);
void __os_yield(struct __env *, unsigned long, unsigned long);
int __os_is_winnt(void);

#if defined(__cplusplus)
}
#endif
#endif /* !_os_ext_h_ */
