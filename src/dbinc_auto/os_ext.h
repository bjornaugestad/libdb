/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _os_ext_h_
#define _os_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

void __os_abort(ENV *);
int __os_abspath(const char *);
#if defined(HAVE_REPLICATION_THREADS)
int __os_getaddrinfo(ENV *, const char *, u_int, const char *, const ADDRINFO *, ADDRINFO **);
#endif
#if defined(HAVE_REPLICATION_THREADS)
void __os_freeaddrinfo(ENV *, ADDRINFO *);
#endif
int __os_umalloc(ENV *, size_t, void *);
int __os_urealloc(ENV *, size_t, void *);
void __os_ufree(ENV *, void *);
int __os_strdup(ENV *, const char *, void *);
int __os_calloc(ENV *, size_t, size_t, void *);
int __os_malloc(ENV *, size_t, void *);
int __os_realloc(ENV *, size_t, void *);
void __os_free(ENV *, void *);
void *__ua_memcpy(void *, const void *, size_t);
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_read_relaxed(const db_atomic_t *);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
int __os_atomic_cas_ptr(ENV *, void *volatile *, void *, void *);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if (defined(HAVE_ATOMIC_STDATOMIC) || defined(HAVE_ATOMIC_GCC_BUILTIN)) &&                        \
    defined(HAVE_ATOMIC_SUPPORT)
void __os_atomic_thread_fence(void);
#endif
#if defined(HAVE_ATOMIC_GCC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_64BIT_TYPES)
int __os_atomic_cas_64(ENV *, volatile int64_t *, int64_t, int64_t);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
int __os_atomic_cas_ptr(ENV *, void *volatile *, void *, void *);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)
void __os_atomic_thread_fence(void);
#endif
#if defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_64BIT_TYPES)
int __os_atomic_cas_64(ENV *, volatile int64_t *, int64_t, int64_t);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_X86_GCC_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                       \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_thread_fence(void);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM64_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_thread_fence(void);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_ARM32_ASSEMBLY) && defined(HAVE_ATOMIC_SUPPORT) &&                         \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_thread_fence(void);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(HAVE_ATOMIC_SOLARIS) && defined(HAVE_ATOMIC_SUPPORT) &&                                \
    !defined(HAVE_ATOMIC_GCC_BUILTIN) && !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_thread_fence(void);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN)
void __os_atomic_thread_fence(void);
#endif
#if defined(DB_WIN32) && defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_ATOMIC_GCC_BUILTIN) &&      \
    !defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_64BIT_TYPES)
int __os_atomic_cas_64(ENV *, volatile int64_t *, int64_t, int64_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && defined(HAVE_MUTEX_SUPPORT)
void __os_atomic_thread_fence(void);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
void __os_atomic_init(db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_read(const db_atomic_t *);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
void __os_atomic_store(db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_inc(ENV *, db_atomic_t *);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_dec(ENV *, db_atomic_t *);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
int __os_atomic_cas(ENV *, db_atomic_t *, atomic_value_t, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_fetch_add(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
atomic_value_t __os_atomic_exchange(ENV *, db_atomic_t *, atomic_value_t);
#endif
#if !defined(HAVE_ATOMIC_SUPPORT) && !defined(HAVE_MUTEX_SUPPORT)
void __os_atomic_thread_fence(void);
#endif
#if !(defined(HAVE_ATOMIC_GCC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT)) &&                         \
    !(defined(HAVE_ATOMIC_SYNC_BUILTIN) && defined(HAVE_ATOMIC_SUPPORT))
int __os_atomic_cas_ptr(ENV *, void *volatile *, void *, void *);
#endif
void __os_gettime(ENV *, db_timespec *, int);
int __os_fs_notzero(void);
int __os_support_direct_io(void);
int __os_support_db_register(void);
int __os_support_replication(void);
uint32_t __os_cpu_count(void);
int __os_csprng(ENV *, void *, size_t);
char *__os_ctime(const time_t *, char *);
int __os_dirlist(ENV *, const char *, int, char ***, int *);
void __os_dirfree(ENV *, char **, int);
int __os_get_errno_ret_zero(void);
int __os_get_errno(void);
int __os_get_neterr(void);
int __os_get_syserr(void);
void __os_set_errno(int);
char *__os_strerror(int, char *, size_t);
int __os_posix_err(int);
int __os_fileid(ENV *, const char *, int, u_int8_t *);
int __os_fdlock(ENV *, DB_FH *, off_t, int, int);
int __os_fsync(ENV *, DB_FH *);
int __os_getenv(ENV *, const char *, char **, size_t);
int __os_openhandle(ENV *, const char *, int, int, DB_FH **);
int __os_closehandle(ENV *, DB_FH *);
int __os_attach(ENV *, REGINFO *, REGION *);
int __os_detach(ENV *, REGINFO *, int);
int __os_mapfile(ENV *, char *, DB_FH *, size_t, int, void **);
int __os_unmapfile(ENV *, void *, size_t);
int __os_mkdir(ENV *, const char *, int);
int __os_open(ENV *, const char *, uint32_t, uint32_t, int, DB_FH **);
int __os_concat_path(char *, size_t, const char *, const char *);
void __os_id(DB_ENV *, pid_t *, db_threadid_t *);
int __os_rename(ENV *, const char *, const char *, uint32_t);
int __os_isroot(void);
char *__db_rpath(const char *);
int __os_io(ENV *, int, DB_FH *, db_pgno_t, uint32_t, uint32_t, uint32_t, u_int8_t *, size_t *);
int __os_read(ENV *, DB_FH *, void *, size_t, size_t *);
int __os_write(ENV *, DB_FH *, void *, size_t, size_t *);
int __os_physwrite(ENV *, DB_FH *, void *, size_t, size_t *);
int __os_seek(ENV *, DB_FH *, db_pgno_t, uint32_t, off_t);
void __os_stack(ENV *);
int __os_exists(ENV *, const char *, int *);
int __os_ioinfo(ENV *, const char *, DB_FH *, uint32_t *, uint32_t *, uint32_t *);
int __os_tmpdir(ENV *, uint32_t);
int __os_truncate(ENV *, DB_FH *, db_pgno_t, uint32_t);
void __os_unique_id(ENV *, uint32_t *);
int __os_unlink(ENV *, const char *, int);
void __os_yield(ENV *, u_long, u_long);
#ifdef HAVE_QNX
int __os_qnx_region_open(ENV *, const char *, int, int, DB_FH **);
#endif
int __os_is_winnt(void);
#ifdef HAVE_REPLICATION_THREADS
int __os_get_neterr(void);
#endif

#if defined(__cplusplus)
}
#endif
#endif /* !_os_ext_h_ */
