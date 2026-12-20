#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2002, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Initialize a regular file by writing the last page of the file.
 */
int __db_file_extend(struct __env *env, DB_FH *fhp, size_t size)
{
    db_pgno_t pages;
    size_t nw;
    uint32_t relative;
    int ret;

    char buf = '\0';
    /*
     * Extend the file by writing the last page.  If the region is >4Gb,
     * increment may be larger than the maximum possible seek "relative"
     * argument, as it's an unsigned 32-bit value.  Break the offset into
     * pages of 1MB each so we don't overflow -- (2^20 * 2^32 is bigger
     * than any memory I expect to see for awhile).
     */
    pages = (db_pgno_t)((size - sizeof(buf)) / MEGABYTE);
    relative = (uint32_t)((size - sizeof(buf)) % MEGABYTE);
    if ((ret = __os_seek(env, fhp, pages, MEGABYTE, relative)) == 0)
        ret = __os_write(env, fhp, &buf, sizeof(buf), &nw);

    return ret;
}

/*
 *	Overwrite a file with multiple passes to corrupt the data.
 */
int __db_file_multi_write(struct __env *env, const char *path)
{
    DB_FH *fhp;
    uint32_t mbytes, bytes;
    int ret;

    if ((ret = __os_open(env, path, 0, DB_OSO_REGION, 0, &fhp)) == 0 &&
        (ret = __os_ioinfo(env, path, fhp, &mbytes, &bytes, NULL)) == 0) {
        /*
         * !!!
         * Overwrite a regular file with alternating 0xff, 0x00 and 0xff
         * byte patterns.  Implies a fixed-block filesystem, journaling
         * or logging filesystems will require operating system support.
         */
        ret = __db_file_write(env, fhp, mbytes, bytes, 255);
        if (ret != 0)
            goto err;
        ret = __db_file_write(env, fhp, mbytes, bytes, 0);
        if (ret != 0)
            goto err;
        ret = __db_file_write(env, fhp, mbytes, bytes, 255);
        if (ret != 0)
            goto err;
    } else
        __db_err(env, ret, "%s", path);

err:
    if (fhp != NULL)
        (void)__os_closehandle(env, fhp);
    return ret;
}

/*
 *	A single pass over the file, writing the specified byte pattern.
 */
int __db_file_write(struct __env *env, DB_FH *fhp, uint32_t mbytes, uint32_t bytes, int pattern)
{
    size_t len, nw;
    int i, ret;
    char *buf;

#undef FILE_WRITE_IO_SIZE
#define FILE_WRITE_IO_SIZE (64 * 1024)
    if ((ret = __os_malloc(env, FILE_WRITE_IO_SIZE, &buf)) != 0)
        return ret;
    memset(buf, pattern, FILE_WRITE_IO_SIZE);

    ret = __os_seek(env, fhp, 0, 0, 0);
    if (ret != 0)
        goto err;
    for (; mbytes > 0; --mbytes)
        for (i = MEGABYTE / FILE_WRITE_IO_SIZE; i > 0; --i)
            if ((ret = __os_write(env, fhp, buf, FILE_WRITE_IO_SIZE, &nw)) != 0)
                goto err;
    for (; bytes > 0; bytes -= (uint32_t)len) {
        len = bytes < FILE_WRITE_IO_SIZE ? bytes : FILE_WRITE_IO_SIZE;
        ret = __os_write(env, fhp, buf, len, &nw);
        if (ret != 0)
            goto err;
    }

    ret = __os_fsync(env, fhp);

err:
    free(buf);
    return ret;
}
