#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 * EXTERN: int db_env_set_func_assert
 * EXTERN:     (void (*)(const char *, const char *, int));
 */
int db_env_set_func_assert(void (*func_assert)(const char *, const char *, int))
{
    DB_GLOBAL(gl_j_assert) = func_assert;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_close (int (*)(int));
 */
int db_env_set_func_close(int (*func_close)(int))
{
    DB_GLOBAL(gl_j_close) = func_close;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_dirfree (void (*)(char **, int));
 */
int db_env_set_func_dirfree(void (*func_dirfree)(char **, int))
{
    DB_GLOBAL(gl_j_dirfree) = func_dirfree;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_dirlist
 * EXTERN:     (int (*)(const char *, char ***, int *));
 */
int db_env_set_func_dirlist(int (*func_dirlist)(const char *, char ***, int *))
{
    DB_GLOBAL(gl_j_dirlist) = func_dirlist;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_exists (int (*)(const char *, int *));
 */
int db_env_set_func_exists(int (*func_exists)(const char *, int *))
{
    DB_GLOBAL(gl_j_exists) = func_exists;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_fsync (int (*)(int));
 */
int db_env_set_func_fsync(int (*func_fsync)(int))
{
    DB_GLOBAL(gl_j_fsync) = func_fsync;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_ftruncate (int (*)(int, off_t));
 */
int db_env_set_func_ftruncate(int (*func_ftruncate)(int, off_t))
{
    DB_GLOBAL(gl_j_ftruncate) = func_ftruncate;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_ioinfo (int (*)(const char *,
 * EXTERN:     int, uint32_t *, uint32_t *, uint32_t *));
 */
int db_env_set_func_ioinfo(
    int (*func_ioinfo)(const char *, int, uint32_t *, uint32_t *, uint32_t *))
{
    DB_GLOBAL(gl_j_ioinfo) = func_ioinfo;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_file_map
 * EXTERN:    (int (*)(DB_ENV *, char *, size_t, int, void **),
 * EXTERN:    int (*)(DB_ENV *, void *));
 */
int db_env_set_func_file_map(int (*func_file_map)(DB_ENV *, char *, size_t, int, void **),
    int (*func_file_unmap)(DB_ENV *, void *))
{
    DB_GLOBAL(gl_j_file_map) = func_file_map;
    DB_GLOBAL(gl_j_file_unmap) = func_file_unmap;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_region_map
 * EXTERN:    (int (*)(DB_ENV *, char *, size_t, int *, void **),
 * EXTERN:    int (*)(DB_ENV *, void *));
 */
int db_env_set_func_region_map(int (*func_region_map)(DB_ENV *, char *, size_t, int *, void **),
    int (*func_region_unmap)(DB_ENV *, void *))
{
    DB_GLOBAL(gl_j_region_map) = func_region_map;
    DB_GLOBAL(gl_j_region_unmap) = func_region_unmap;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_pread
 * EXTERN:    (ssize_t (*)(int, void *, size_t, off_t));
 */
int db_env_set_func_pread(ssize_t (*func_pread)(int, void *, size_t, off_t))
{
    DB_GLOBAL(gl_j_pread) = func_pread;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_pwrite
 * EXTERN:    (ssize_t (*)(int, const void *, size_t, off_t));
 */
int db_env_set_func_pwrite(ssize_t (*func_pwrite)(int, const void *, size_t, off_t))
{
    DB_GLOBAL(gl_j_pwrite) = func_pwrite;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_open (int (*)(const char *, int, ...));
 */
int db_env_set_func_open(int (*func_open)(const char *, int, ...))
{
    DB_GLOBAL(gl_j_open) = func_open;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_read (ssize_t (*)(int, void *, size_t));
 */
int db_env_set_func_read(ssize_t (*func_read)(int, void *, size_t))
{
    DB_GLOBAL(gl_j_read) = func_read;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_rename
 * EXTERN:     (int (*)(const char *, const char *));
 */
int db_env_set_func_rename(int (*func_rename)(const char *, const char *))
{
    DB_GLOBAL(gl_j_rename) = func_rename;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_seek
 * EXTERN:     (int (*)(int, off_t, int));
 */
int db_env_set_func_seek(int (*func_seek)(int, off_t, int))
{
    DB_GLOBAL(gl_j_seek) = func_seek;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_unlink (int (*)(const char *));
 */
int db_env_set_func_unlink(int (*func_unlink)(const char *))
{
    DB_GLOBAL(gl_j_unlink) = func_unlink;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_write
 * EXTERN:     (ssize_t (*)(int, const void *, size_t));
 */
int db_env_set_func_write(ssize_t (*func_write)(int, const void *, size_t))
{
    DB_GLOBAL(gl_j_write) = func_write;
    return 0;
}

/*
 * EXTERN: int db_env_set_func_yield (int (*)(unsigned long, unsigned long));
 */
int db_env_set_func_yield(int (*func_yield)(unsigned long, unsigned long))
{
    DB_GLOBAL(gl_j_yield) = func_yield;
    return 0;
}
