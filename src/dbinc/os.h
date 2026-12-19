#include <errno.h>
#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_OS_H_
#define _DB_OS_H_

#include <assert.h>
#include <stdbool.h>

#if defined(__cplusplus)
extern "C" {
#endif

static inline bool path_is_absolute(const char *path)
{
    assert(path != NULL);
    assert(*path != '\0');

    return *path == '/';
}

/* Number of times to retry system calls that return EINTR or EBUSY. */
#define DB_RETRY 100

#define RETRY_CHK(op, ret)                                                                         \
    do {                                                                                           \
        int __retries;                                                                    \
        for ((ret) = 0, __retries = DB_RETRY;;) {                                                  \
            if ((op) == 0)                                                                         \
                break;                                                                             \
            (ret) = errno;                                                             \
            if (((ret) == EAGAIN || (ret) == EBUSY ||                  \
                 (ret) == EINTR || (ret) == EIO) &&                                            \
                --__retries > 0)                                                                   \
                continue;                                                                          \
            break;                                                                                 \
        }                                                                                          \
    } while (0)

#define RETRY_CHK_EINTR_ONLY(op, ret)                                                              \
    do {                                                                                           \
        int __retries;                                                                             \
        for ((ret) = 0, __retries = DB_RETRY;;) {                                                  \
            if ((op) == 0)                                                                         \
                break;                                                                             \
            (ret) = errno;                                                             \
            if (ret == EINTR && --__retries > 0)                                   \
                continue;                                                                          \
            break;                                                                                 \
        }                                                                                          \
    } while (0)

/*
 * Flags understood by __os_open.
 */
#define DB_OSO_ABSMODE 0x0001 /* Absolute mode specified. */
#define DB_OSO_CREATE 0x0002  /* POSIX: O_CREAT */
#define DB_OSO_DIRECT 0x0004  /* Don't buffer the file in the OS. */
#define DB_OSO_DSYNC 0x0008   /* POSIX: O_DSYNC. */
#define DB_OSO_EXCL 0x0010    /* POSIX: O_EXCL */
#define DB_OSO_RDONLY 0x0020  /* POSIX: O_RDONLY */
#define DB_OSO_REGION 0x0040  /* Opening a region file. */
#define DB_OSO_SEQ 0x0080     /* Expected sequential access. */
#define DB_OSO_TEMP 0x0100    /* Remove after last close. */
#define DB_OSO_TRUNC 0x0200   /* POSIX: O_TRUNC */

/*
 * File modes.
 */
#define DB_MODE_400 (S_IRUSR)
#define DB_MODE_600 (S_IRUSR | S_IWUSR)
#define DB_MODE_660 (S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP)
#define DB_MODE_666 (S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH)
#define DB_MODE_700 (S_IRUSR | S_IWUSR | S_IXUSR)

/*
 * We group certain seek/write calls into a single function so that we
 * can use pread(2)/pwrite(2) where they're available.
 */
#define DB_IO_READ 1
#define DB_IO_WRITE 2

/*
 * Make a last "panic" check.  Imagine a thread of control running in Berkeley
 * struct __db, going to sleep.  Another thread of control decides to run recovery
 * because the environment is broken.  The first thing recovery does is panic
 * the existing environment, but we only check the panic flag when crossing the
 * public API.  If the sleeping thread wakes up and writes something, we could
 * have two threads of control writing the log files at the same time.  So,
 * before reading or writing, make a last panic check.  Obviously, there's still
 * a window, but it's very, very small.
 */
/*
 * Berkeley struct __db sets DB_ENV_NOIO on an environment it is tearing down after a
 * panic, together with DB_ENV_NOPANIC -- and NOPANIC makes PANIC_ISSET (and so
 * PANIC_CHECK above) false, so this second clause is what actually stops the
 * I/O on that path.  It must therefore stay.
 *
 * It used to test DB_ENV_NOFLUSH, which is a PUBLIC flag meaning "do not flush
 * the cache on close" (dist/api_flags:221, implemented at env_open.c:844).  The
 * two are unrelated, so an application that legitimately set DB_NOFLUSH turned
 * this into an unconditional `return (0)' inside __os_physwrite's write loop and
 * both arms of __os_io: every read and write in the library reported success and
 * moved no data.  The observable result was a zero-length region file and SIGBUS
 * in __env_alloc_init for a shared environment, or DB_PAGE_NOTFOUND on the first
 * struct __db->open for a private one -- defect P8, present verbatim since Oracle 5.1.29.
 */
#define LAST_PANIC_CHECK_BEFORE_IO(env)                                                            \
    PANIC_CHECK(env);                                                                              \
    if (env != NULL && f_isset(((env)->env_dbenv)->flags, DB_ENV_NOIO))                                         \
    return (0)                                                                                     \
                                                                                                   \
        /* struct __db filehandle. */
struct __fh_t {
    /*
     * Linked list of DB_FH's, linked from the DB_ENV, used to keep track
     * of all open file handles for resource cleanup.
     */
    struct {
        struct __fh_t *tqe_next;
        struct __fh_t **tqe_prev;
    } q;

    /*
     * The file-handle mutex is only used to protect the handle/fd
     * across seek and read/write pairs, it does not protect the
     * the reference count, or any other fields in the structure.
     */
    db_mutex_t mtx_fh; /* Mutex to lock. */

    int ref; /* Reference count. */

    int fd; /* POSIX file descriptor. */

    char *name; /* File name at open. */

    /*
     * Last seek statistics, used for zero-filling on filesystems
     * that don't support it directly.
     */
    db_pgno_t pgno;
    uint32_t pgsize;
    off_t offset;

#ifdef HAVE_STATISTICS
    uint32_t seek_count; /* I/O statistics */
    uint32_t read_count;
    uint32_t write_count;
#endif

#define DB_FH_ENVLINK 0x01 /* We're linked on the DB_ENV. */
#define DB_FH_NOSYNC 0x02  /* Handle doesn't need to be sync'd. */
#define DB_FH_OPENED 0x04  /* Handle is valid. */
#define DB_FH_UNLINK 0x08  /* Unlink on close */
#define DB_FH_REGION 0x10  /* Opened to contain a region */
    uint8_t flags;
};

static inline uint8_t fh_isset_flags(const DB_FH *fh, uint8_t mask)
{
    return fh->flags & mask;
}

static inline void fh_set_flags(DB_FH *fh, uint8_t mask)
{
    fh->flags |= mask;
}

static inline DB_FH *fdlist_next(const DB_FH *fhp)
{
    return fhp->q.tqe_next;
}

/* Standard buffer size for ctime/ctime_r function calls. */
#define CTIME_BUFLEN 26

/*
 * Some historical ports needed to cast away const when passing variables to
 * system calls like stat, read and write.  On supported platforms these are
 * no-ops, retained so call sites need not change.
 */
#define CHAR_STAR_CAST
#define VOID_STAR_CAST

#if defined(__cplusplus)
}
#endif

#include "dbinc/atomic.h"
#include "dbinc_auto/os_ext.h"
#endif /* !_DB_OS_H_ */
