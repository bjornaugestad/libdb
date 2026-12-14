/* libdb build configuration: Linux/glibc, LP64, GCC or Clang.
 * Maintained directly; no Autoconf or generated configuration required.
 * Keep the current build profile until its remaining conditionals are removed.
 * Undefined feature macros are intentionally left undefined.
 */
#ifndef LIBDB_CONFIG_H
#define LIBDB_CONFIG_H

/* Database features. */
#define HAVE_COMPRESSION 1
#define HAVE_CRYPTO 1
#define HAVE_HASH 1
#define HAVE_HEAP 1
#define HAVE_LOG_CHECKSUM 1
#define HAVE_PARTITION 1
#define HAVE_QUEUE 1
#define HAVE_REPLICATION 1
#define HAVE_REPLICATION_THREADS 1
#define HAVE_STATISTICS 1
#define HAVE_UPGRADE_SUPPORT 1
#define HAVE_VERIFY 1

/* Asynchronous I/O. io_uring remains opt-in. */
#define HAVE_AIO_POSIX 1
#define HAVE_AIO_THREADPOOL 1

/* Atomics and mutexes: current implementation, pending C11 conversion. */
#define HAVE_64BIT_TYPES 1
#define HAVE_MUTEX_HYBRID 1
#define HAVE_MUTEX_PTHREADS 1
#define HAVE_MUTEX_SUPPORT 1
#define HAVE_MUTEX_X86_64_GCC_ASSEMBLY 1
#define HAVE_PTHREAD_COND_REINIT_OKAY 1
#define HAVE_PTHREAD_RWLOCK_REINIT_OKAY 1
#define HAVE_PTHREAD_SELF 1
#define HAVE_SHARED_LATCHES 1
#define HAVE_SIMPLE_THREAD_TYPE 1

/* Platform headers. Remove each flag after its conditional users are gone. */
#define HAVE_DIRENT_H 1
#define HAVE_SYSTEM_INCLUDE_FILES 1
#define STDC_HEADERS 1

/* Standard C library. Temporary compatibility flags. */
#define HAVE_ABORT 1
#define HAVE_STRFTIME 1

/* POSIX and Linux/glibc interfaces. Temporary compatibility flags. */
#define HAVE_ARC4RANDOM_BUF 1
#define HAVE_BACKTRACE 1
#define HAVE_BACKTRACE_SYMBOLS 1
#define HAVE_CLOCK_GETTIME 1
#define HAVE_CTIME_R 1
#define HAVE_FCHMOD 1
#define HAVE_FCNTL 1
#define HAVE_FCNTL_F_SETFD 1
#define HAVE_FDATASYNC 1
#define HAVE_MMAP 1
#define HAVE_MPROTECT 1
#define HAVE_PREAD 1
#define HAVE_PWRITE 1
#define HAVE_SCHED_YIELD 1
#define HAVE_SHMCTL_SHM_LOCK 1
#define HAVE_SHMGET 1
#define HAVE_SIGACTION 1
#define HAVE_STAT 1
#define HAVE_STRUCT_STAT_ST_BLKSIZE 1
#define HAVE_SYSCONF 1

/* LP64 data model. Preserve values used in preprocessor expressions. */
#define SIZEOF_CHAR 1
#define SIZEOF_CHAR_P 8
#define SIZEOF_INT 4
#define SIZEOF_LONG 8
#define SIZEOF_LONG_LONG 8
#define SIZEOF_SHORT 2
#define SIZEOF_SIZE_T 8
#define SIZEOF_UNSIGNED_CHAR 1
#define SIZEOF_UNSIGNED_INT 4
#define SIZEOF_UNSIGNED_LONG 8
#define SIZEOF_UNSIGNED_LONG_LONG 8
#define SIZEOF_UNSIGNED_SHORT 2

/* Legacy package metadata. Retain until its consumers are removed. */
#define LT_OBJDIR ".libs/"
#define PACKAGE_BUGREPORT "Oracle Technology Network Berkeley DB forum"
#define PACKAGE_NAME "Berkeley DB"
#define PACKAGE_STRING "Berkeley DB 2026.0.9"
#define PACKAGE_TARNAME "db-2026.0.9"
#define PACKAGE_URL ""
#define PACKAGE_VERSION "2026.0.9"

#endif /* LIBDB_CONFIG_H */
