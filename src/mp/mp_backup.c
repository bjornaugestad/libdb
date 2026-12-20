#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/mp.h"
#ifndef HAVE_ATOMICFILEREAD
#include "dbinc/db_page.h"
#endif

#ifndef HAVE_ATOMICFILEREAD
#endif

/*
 *	Setup to backup a database file.
 */
int __memp_backup_open(struct __env *env, DB_MPOOLFILE *mpf, const char *dbfile, const char *target,
    uint32_t flags, DB_FH **fpp, void **handlep)
{
#ifndef HAVE_ATOMICFILEREAD
    MPOOLFILE *mfp;
#endif
    int ret;
    char *path = NULL;

    *fpp = NULL;
    DB_BACKUP *backup = env->env_backup_handle;
    *handlep = NULL;

    if (backup != NULL && backup->dbb_open != NULL)
        ret = backup->dbb_open(env->env_dbenv, dbfile, target, handlep);
    else {
        size_t len = strlen(target) + strlen(dbfile) + 2;
        ret = __os_malloc(env, len, &path);
        if (ret != 0) {
            __db_err(env, ret, DB_STR_A("0703", "Cannot allocate space for path: %s", "%s"),
                     target);
            goto err;
        }

        ret = __os_concat_path(path, len, target, dbfile);
        if (ret != 0)
            goto err;

        uint32_t oflags = DB_OSO_CREATE | DB_OSO_TRUNC;
        if (flags_isset(flags, DB_EXCL))
            fld_set(&(oflags), DB_OSO_EXCL);
        if (backup != NULL && backup_isset_flags(backup, BACKUP_WRITE_DIRECT))
            fld_set(&(oflags), DB_OSO_DIRECT);
        ret = __os_open(env, path, 0, oflags, DB_MODE_600, fpp);
    }
    if (ret != 0) {
        __db_err(env, ret, DB_STR_A("0704", "Cannot open target file: %s", "%s"), path);
        goto err;
    }

#ifndef HAVE_ATOMICFILEREAD
    mfp = mpf->mfp;

    /*
     * Need to register thread with fail check.
     */
    if ((mfp->mtx_write) != MUTEX_INVALID && mutex_lock(env, mfp->mtx_write, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if (mfp->backup_in_progress) {
        __db_err(env, ret, DB_STR_A("0712", "%s is already in a backup", "%s"), dbfile);
        if ((mfp->mtx_write) != MUTEX_INVALID && mutex_unlock(env, mfp->mtx_write) != 0)
            return DB_RUNRECOVERY;
        goto err;
    }
    mfp->backup_in_progress = 1;
    env->env_dbenv->thread_id(env->env_dbenv, &mfp->pid, &mfp->tid);
    if ((mfp->mtx_write) != MUTEX_INVALID && mutex_unlock(env, mfp->mtx_write) != 0)
        return DB_RUNRECOVERY;
#else
#endif
err:
    free(path);
    if (ret != 0) {
        if (*fpp != NULL)
            (void)__os_closehandle(env, *fpp);
        if (backup != NULL && backup->dbb_close != NULL)
            (void)backup->dbb_close(env->env_dbenv, dbfile, *handlep);
    }
    return ret;
}

/*
 *	Copy a database file while maintaining synchronization with
 * mpool write activity.
 */
int __memp_backup_mpf(struct __env *env, DB_MPOOLFILE *mpf, DB_THREAD_INFO *ip, db_pgno_t first_pgno,
    db_pgno_t last_pgno, DB_FH *fp, void *handle, uint32_t flags __attribute__((unused)))
{
    db_pgno_t high_pgno, pgno;
    uint32_t read_count = 0, write_size;
    uint32_t gigs = 0, off = 0;
    size_t len, nr, nw;
    uint8_t *buf = NULL;
    int ret;

    DB_BACKUP *backup = env->env_backup_handle;
    MPOOLFILE *mfp = mpf->mfp;

    if (backup == NULL || (len = backup->dbb_size) == 0)
        len = MEGABYTE;
    ret = __os_malloc(env, len, &buf);
    if (ret != 0)
        return ret;
    write_size = (uint32_t)(len / mfp->pagesize);

    if (first_pgno > 0) {
        off_t t_off = (off_t)first_pgno * mfp->pagesize;
        gigs = (uint32_t)(t_off / GIGABYTE);
        off = (uint32_t)(t_off - (off_t)gigs * GIGABYTE);
    }

    for (pgno = first_pgno; pgno <= last_pgno; pgno = high_pgno + 1) {
        high_pgno = pgno + write_size - 1;
        if (high_pgno > last_pgno)
            high_pgno = last_pgno;
        len = ((high_pgno - pgno) + 1) * mfp->pagesize;
#ifndef HAVE_ATOMICFILEREAD
        if (ip != NULL)
            ip->dbth_state = THREAD_ACTIVE;
        if ((mfp->mtx_write) != MUTEX_INVALID && mutex_lock(env, mfp->mtx_write, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;

        /* Eventually the writers will drain and block on the mutex. */
        while (atomic_read(&mfp->writers) != 0) {
            STAT_INC_VERB(env, mpool, backup_spins, mfp->stat.st_backup_spins, __memp_fn(mpf),
                          pgno);
            __os_yield(env, 0, 1000);
        }

        mfp->low_pgno = pgno;
        mfp->high_pgno = high_pgno;
        if ((mfp->mtx_write) != MUTEX_INVALID && mutex_unlock(env, mfp->mtx_write) != 0)
            return DB_RUNRECOVERY;
        if (ip != NULL)
            ip->dbth_state = THREAD_OUT;
#endif

        if ((ret = __os_io(env, DB_IO_READ, mpf->fhp, pgno, mfp->pagesize, 0, (uint32_t)len, buf,
                           &nr)) != 0)
            break;

        if (nr == 0)
            break;

        if (backup != NULL && backup->dbb_write != NULL) {
            ret = backup->dbb_write(env->env_dbenv, gigs, off, (uint32_t)nr, buf, handle);
            if (ret != 0)
                break;
        } else {
            if ((ret = __os_io(env, DB_IO_WRITE, fp, pgno, mfp->pagesize, 0, (uint32_t)nr, buf,
                               &nw)) != 0)
                break;
            if (nr != nw) {
                ret = EIO;
                break;
            }
        }

        off += (uint32_t)nr;
        if (off >= GIGABYTE) {
            gigs++;
            off -= GIGABYTE;
        }

        if (backup != NULL && backup->dbb_read_count != 0) {
            if ((read_count += write_size) >= backup->dbb_read_count)
                __os_yield(env, 0, backup->dbb_read_sleep);
        }

        /*
         * There may be pages not written to the file yet.  The
         * next read will probably see the end of file.
         */
        if (nr != len)
            high_pgno = pgno + (db_pgno_t)(nr / mfp->pagesize);
    }
    DB_ASSERT(env, ret == 0);
    free(buf);

#ifndef HAVE_ATOMICFILEREAD
    if (ip != NULL)
        ip->dbth_state = THREAD_ACTIVE;
    if ((mfp->mtx_write) != MUTEX_INVALID && mutex_lock(env, mfp->mtx_write, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    mfp->low_pgno = PGNO_INVALID;
    mfp->high_pgno = PGNO_INVALID;
    if ((mfp->mtx_write) != MUTEX_INVALID && mutex_unlock(env, mfp->mtx_write) != 0)
        return DB_RUNRECOVERY;
#else
#endif

    return ret;
}

/*
 *	Close backup file.
 */
int __memp_backup_close(struct __env *env, DB_MPOOLFILE *mpf, const char *dbfile, DB_FH *fp, void *handle)
{
    DB_BACKUP *backup;
#ifndef HAVE_ATOMICFILEREAD
    MPOOLFILE *mfp;
#endif
    int ret, t_ret;

    backup = env->env_backup_handle;
    ret = t_ret = 0;

#ifndef HAVE_ATOMICFILEREAD
    mfp = mpf->mfp;
    if ((mfp->mtx_write) != MUTEX_INVALID && mutex_lock(env, mfp->mtx_write, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    mfp->backup_in_progress = 0;
    if ((mfp->mtx_write) != MUTEX_INVALID && mutex_unlock(env, mfp->mtx_write) != 0)
        return DB_RUNRECOVERY;
#else
#endif
    if (fp != NULL)
        ret = __os_closehandle(env, fp);
    if (backup != NULL && backup->dbb_close != NULL)
        t_ret = backup->dbb_close(env->env_dbenv, dbfile, handle);
    return ret == 0 ? t_ret : ret;
}

#ifndef HAVE_ATOMICFILEREAD
/*
 *	check for a dead thread backing up a mp file.
 */
static int __memp_check_backup(struct __env *env, MPOOLFILE *mfp, void *arg __attribute__((unused)), uint32_t *countp __attribute__((unused)),
    uint32_t flags __attribute__((unused)))
{
    char buf[DB_THREADID_STRLEN];

    DB_ENV *dbenv = env->env_dbenv;

    if (mfp->backup_in_progress == 0 || dbenv->is_alive(dbenv, mfp->pid, mfp->tid, 0))
        return 0;

    __db_msg(env, DB_STR_A("3042", "Releasing backup of %s for %s.", "%s %s"),
             (char *)R_ADDR(env->env_mp_handle->reginfo, mfp->path_off),
             dbenv->thread_id_string(dbenv, mfp->pid, mfp->tid, buf));
    mfp->backup_in_progress = 0;
    return 0;
}
#endif

/*
 *	Remove in process database backups.
 */
int __memp_failchk(struct __env *env)
{
#ifdef HAVE_ATOMICFILEREAD
    return 0;
#else
    DB_MPOOL *dbmp = env->env_mp_handle;
    MPOOL *mp = dbmp->reginfo[0].primary;

    return (__memp_walk_files(env, mp, __memp_check_backup, NULL, NULL, 0));
#endif
}
