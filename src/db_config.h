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
#define HAVE_ATOMIC_64BIT 1
#define HAVE_ATOMIC_BUILTINS 1
#define HAVE_ATOMIC_GCC_BUILTIN 1
#define HAVE_ATOMIC_SUPPORT 1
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
#define HAVE_DLFCN_H 1
#define HAVE_EXECINFO_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYSTEM_INCLUDE_FILES 1
#define HAVE_SYS_RANDOM_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_SOCKET_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_TIME_H 1
#define HAVE_UNISTD_H 1
#define STDC_HEADERS 1

/* Standard C library. Temporary compatibility flags. */
#define HAVE_ABORT 1
#define HAVE_ATOI 1
#define HAVE_ATOL 1
#define HAVE_BSEARCH 1
#define HAVE_EXIT_SUCCESS 1
#define HAVE_FCLOSE 1
#define HAVE_FGETC 1
#define HAVE_FGETS 1
#define HAVE_FOPEN 1
#define HAVE_FWRITE 1
#define HAVE_GETENV 1
#define HAVE_ISALPHA 1
#define HAVE_ISDIGIT 1
#define HAVE_ISPRINT 1
#define HAVE_ISSPACE 1
#define HAVE_LOCALTIME 1
#define HAVE_MEMCMP 1
#define HAVE_MEMCPY 1
#define HAVE_MEMMOVE 1
#define HAVE_PRINTF 1
#define HAVE_QSORT 1
#define HAVE_RAISE 1
#define HAVE_RAND 1
#define HAVE_SNPRINTF 1
#define HAVE_STRCAT 1
#define HAVE_STRCHR 1
#define HAVE_STRERROR 1
#define HAVE_STRFTIME 1
#define HAVE_STRNCAT 1
#define HAVE_STRNCMP 1
#define HAVE_STRRCHR 1
#define HAVE_STRTOL 1
#define HAVE_STRTOUL 1
#define HAVE_TIME 1
#define HAVE_VSNPRINTF 1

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
#define HAVE_FTRUNCATE 1
#define HAVE_GETADDRINFO 1
#define HAVE_GETCWD 1
#define HAVE_GETGID 1
#define HAVE_GETOPT 1
#define HAVE_GETRANDOM 1
#define HAVE_GETRUSAGE 1
#define HAVE_GETTIMEOFDAY 1
#define HAVE_GETUID 1
#define HAVE_HSTRERROR 1
#define HAVE_MLOCK 1
#define HAVE_MMAP 1
#define HAVE_MPROTECT 1
#define HAVE_MUNLOCK 1
#define HAVE_MUNMAP 1
#define HAVE_PREAD 1
#define HAVE_PWRITE 1
#define HAVE_RANDOM 1
#define HAVE_SCHED_YIELD 1
#define HAVE_SELECT 1
#define HAVE_SETGID 1
#define HAVE_SETUID 1
#define HAVE_SHMCTL_SHM_LOCK 1
#define HAVE_SHMGET 1
#define HAVE_SIGACTION 1
#define HAVE_STAT 1
#define HAVE_STRCASECMP 1
#define HAVE_STRDUP 1
#define HAVE_STRSEP 1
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
