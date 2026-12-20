#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_GLOBALS_H_
#define _DB_GLOBALS_H_

#if defined(__cplusplus)
extern "C" {
#endif

/*******************************************************
 * Global variables.
 *
 * Held in a single structure to minimize the name-space pollution.
 *******************************************************/
typedef struct __db_globals {

    /* TAILQ_HEAD(__envq, __dbenv) envq; */
    struct __envq {
        struct __env *tqh_first;
        struct __env **tqh_last;
    } envq;

    char *gl_db_line; /* struct db display string. */

    char gl_error_buf[40]; /* Error string buffer. */

    int gl_uid_init; /* srand set in UID generator */

    unsigned long gl_rand_next; /* rand/srand value */

    uint32_t gl_fid_serial; /* file id counter */

    int gl_db_errno; /* Errno value if not available */

    size_t gl_num_active_pids; /* number of entries in active_pids */

    size_t gl_size_active_pids; /* allocated size of active_pids */

    pid_t *gl_active_pids; /* array active pids */

    char *gl_saved_errstr; /* saved error string from backup */

    /* Underlying OS interface jump table.*/
    void (*gl_j_assert)(const char *, const char *, int);
    int (*gl_j_close)(int);
    void (*gl_j_dirfree)(char **, int);
    int (*gl_j_dirlist)(const char *, char ***, int *);
    int (*gl_j_exists)(const char *, int *);
    int (*gl_j_fsync)(int);
    int (*gl_j_ftruncate)(int, off_t);
    int(*gl_j_ioinfo) __P((const char *, int, uint32_t *, uint32_t *, uint32_t *));
    int (*gl_j_file_map)(DB_ENV *, char *, size_t, int, void **);
    int (*gl_j_file_unmap)(DB_ENV *, void *);
    int (*gl_j_open)(const char *, int, ...);
    ssize_t (*gl_j_pread)(int, void *, size_t, off_t);
    ssize_t (*gl_j_pwrite)(int, const void *, size_t, off_t);
    ssize_t (*gl_j_read)(int, void *, size_t);
    int (*gl_j_region_map)(DB_ENV *, char *, size_t, int *, void **);
    int (*gl_j_region_unmap)(DB_ENV *, void *);
    int (*gl_j_rename)(const char *, const char *);
    int (*gl_j_seek)(int, off_t, int);
    int (*gl_j_unlink)(const char *);
    ssize_t (*gl_j_write)(int, const void *, size_t);
    int (*gl_j_yield)(unsigned long, unsigned long);
} DB_GLOBALS;

extern DB_GLOBALS __db_global_values;
#define DB_GLOBAL(v) __db_global_values.v

static inline struct __env *envq_first(const struct __envq *head)
{
    return head->tqh_first;
}

#if defined(__cplusplus)
}
#endif
#endif /* !_DB_GLOBALS_H_ */
