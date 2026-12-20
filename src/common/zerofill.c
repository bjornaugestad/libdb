#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Zero out bytes in the file.
 *
 *	Pages allocated by writing pages past end-of-file are not zeroed,
 *	on some systems.  Recovery could theoretically be fooled by a page
 *	showing up that contained garbage.  In order to avoid this, we
 *	have to write the pages out to disk, and flush them.  The reason
 *	for the flush is because if we don't sync, the allocation of another
 *	page subsequent to this one might reach the disk first, and if we
 *	crashed at the right moment, leave us with this page as the one
 *	allocated by writing a page past it in the file.
 */
int __db_zero_fill(struct __env *env __attribute__((unused)), DB_FH *fhp __attribute__((unused)))
{
#ifdef HAVE_FILESYSTEM_NOTZERO
    off_t stat_offset, write_offset;
    size_t blen, nw;
    uint32_t bytes, mbytes;
    int group_sync, ret;
    uint8_t *bp;

    /* Calculate the byte offset of the next write. */
    write_offset = (off_t)fhp->pgno * fhp->pgsize + fhp->offset;

    /* Stat the file. */
    if ((ret = __os_ioinfo(env, NULL, fhp, &mbytes, &bytes, NULL)) != 0)
        return ret;
    stat_offset = (off_t)mbytes * MEGABYTE + bytes;

    /* Check if the file is large enough. */
    if (stat_offset >= write_offset)
        return 0;

    /* Get a large buffer if we're writing lots of data. */
#undef ZF_LARGE_WRITE
#define ZF_LARGE_WRITE (64 * 1024)
    bp = calloc(1, ZF_LARGE_WRITE);
    ret = 0;
    if (bp == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(ZF_LARGE_WRITE));
        return ret;
    }
    blen = ZF_LARGE_WRITE;

    /* Seek to the current end of the file. */
    if ((ret = __os_seek(env, fhp, mbytes, MEGABYTE, bytes)) != 0)
        goto err;

    /*
     * Hash is the only access method that allocates groups of pages.  Hash
     * uses the existence of the last page in a group to signify the entire
     * group is OK; so, write all the pages but the last one in the group,
     * flush them to disk, then write the last one to disk and flush it.
     */
    for (group_sync = 0; stat_offset < write_offset; group_sync = 1) {
        if (write_offset - stat_offset <= (off_t)blen) {
            blen = (size_t)(write_offset - stat_offset);
            if (group_sync && (ret = __os_fsync(env, fhp)) != 0)
                goto err;
        }
        if ((ret = __os_physwrite(env, fhp, bp, blen, &nw)) != 0)
            goto err;
        stat_offset += blen;
    }
    if ((ret = __os_fsync(env, fhp)) != 0)
        goto err;

    /* Seek back to where we started. */
    mbytes = (uint32_t)(write_offset / MEGABYTE);
    bytes = (uint32_t)(write_offset % MEGABYTE);
    ret = __os_seek(env, fhp, mbytes, MEGABYTE, bytes);

err:
    free(bp);
    return ret;
#else
    return 0;
#endif /* HAVE_FILESYSTEM_NOTZERO */
}

/*
 *	Zero to the end of the file.
 */
int __db_zero_extend(struct __env *env, DB_FH *fhp, db_pgno_t pgno, db_pgno_t last_pgno, uint32_t pgsize)
{
    int ret;
    size_t nwrote;
    uint8_t *buf;

    {
        size_t alloc_num = 1;
        size_t alloc_size = pgsize;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        buf = calloc(alloc_num, alloc_size);
        ret = 0;
        if (buf == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0)
        return ret;
    memset(buf, 0, pgsize);
    for (; pgno <= last_pgno; pgno++)
        if ((ret = __os_io(env, DB_IO_WRITE, fhp, pgno, pgsize, 0, pgsize, buf, &nwrote)) != 0) {
            if (ret == 0) {
                ret = EIO;
                goto err;
            }
            goto err;
        }

err:
    free(buf);
    return ret;
}
