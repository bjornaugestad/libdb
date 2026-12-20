#include "dbinc/db_dbt.h"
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
#include "dbinc/db_env.h"
#include "dbinc/log.h"
#include "dbinc/mp.h"

static int __memp_get_clear_len(DB_MPOOLFILE *, uint32_t *);
static int __memp_get_lsn_offset(DB_MPOOLFILE *, int32_t *);
static int __memp_get_maxsize(DB_MPOOLFILE *, uint32_t *, uint32_t *);
static int __memp_set_maxsize(DB_MPOOLFILE *, uint32_t, uint32_t);
static int __memp_set_priority(DB_MPOOLFILE *, DB_CACHE_PRIORITY);
static int __memp_get_last_pgno_pp(DB_MPOOLFILE *, db_pgno_t *);

/*
 *	struct __env->memp_fcreate pre/post processing.
 */
int __memp_fcreate_pp(DB_ENV *dbenv, DB_MPOOLFILE **retp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    /* Validate arguments. */
    if ((ret = __db_fchk(env, "DB_ENV->memp_fcreate", flags, DB_VERIFY)) != 0)
        return ret;

    /* We look the other way on mpool operations if we're verifying. */
    if (env_rep_on(env) && !flags_isset(flags, DB_VERIFY)) {
        __db_errx(
            env,
            DB_STR("3029",
                   "DB_ENV->memp_fcreate: method not permitted when replication is configured"));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __memp_fcreate(env, retp);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->memp_fcreate.
 */
int __memp_fcreate(struct __env *env, DB_MPOOLFILE **retp)
{
    DB_MPOOLFILE *dbmfp;
    int ret;

    /* Allocate and initialize the per-process structure. */
    dbmfp = calloc(1, sizeof(DB_MPOOLFILE));
    ret = 0;
    if (dbmfp == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(DB_MPOOLFILE)));
        return ret;
    }

    dbmfp->ref = 1;
    dbmfp->lsn_offset = DB_LSN_OFF_NOTSET;
    dbmfp->env = env;
    dbmfp->mfp = INVALID_ROFF;

    dbmfp->close = __memp_fclose_pp;
    dbmfp->get = __memp_fget_pp;
    dbmfp->get_clear_len = __memp_get_clear_len;
    dbmfp->get_fileid = __memp_get_fileid;
    dbmfp->get_flags = __memp_get_flags;
    dbmfp->get_ftype = __memp_get_ftype;
    dbmfp->get_last_pgno = __memp_get_last_pgno_pp;
    dbmfp->get_lsn_offset = __memp_get_lsn_offset;
    dbmfp->get_maxsize = __memp_get_maxsize;
    dbmfp->get_pgcookie = __memp_get_pgcookie;
    dbmfp->get_priority = __memp_get_priority;
    dbmfp->open = __memp_fopen_pp;
    dbmfp->put = __memp_fput_pp;
    dbmfp->set_clear_len = __memp_set_clear_len;
    dbmfp->set_fileid = __memp_set_fileid;
    dbmfp->set_flags = __memp_set_flags;
    dbmfp->set_ftype = __memp_set_ftype;
    dbmfp->set_lsn_offset = __memp_set_lsn_offset;
    dbmfp->set_maxsize = __memp_set_maxsize;
    dbmfp->set_pgcookie = __memp_set_pgcookie;
    dbmfp->set_priority = __memp_set_priority;
    dbmfp->sync = __memp_fsync_pp;

    *retp = dbmfp;
    return 0;
}

/*
 *	Get the clear length.
 */
static int __memp_get_clear_len(DB_MPOOLFILE *dbmfp, uint32_t *clear_lenp)
{
    *clear_lenp = dbmfp->clear_len;
    return 0;
}

/*
 *	DB_MPOOLFILE->set_clear_len.
 */
int __memp_set_clear_len(DB_MPOOLFILE *dbmfp, uint32_t clear_len)
{
    MPF_ILLEGAL_AFTER_OPEN(dbmfp, "DB_MPOOLFILE->set_clear_len");

    dbmfp->clear_len = clear_len;
    return 0;
}

/*
 *	DB_MPOOLFILE->get_fileid.
 */
int __memp_get_fileid(DB_MPOOLFILE *dbmfp, uint8_t *fileid)
{
    if (!f_isset(dbmfp->flags, MP_FILEID_SET)) {
        __db_errx(dbmfp->env, DB_STR("3030", "get_fileid: file ID not set"));
        return EINVAL;
    }

    memcpy(fileid, dbmfp->fileid, DB_FILE_ID_LEN);
    return 0;
}

/*
 *	DB_MPOOLFILE->set_fileid.
 */
int __memp_set_fileid(DB_MPOOLFILE *dbmfp, uint8_t *fileid)
{
    MPF_ILLEGAL_AFTER_OPEN(dbmfp, "DB_MPOOLFILE->set_fileid");

    memcpy(dbmfp->fileid, fileid, DB_FILE_ID_LEN);
    f_set(&dbmfp->flags, MP_FILEID_SET);

    return 0;
}

/*
 *	Get the DB_MPOOLFILE flags;
 */
int __memp_get_flags(DB_MPOOLFILE *dbmfp, uint32_t *flagsp)
{

    MPOOLFILE *mfp = dbmfp->mfp;

    *flagsp = 0;

    if (mfp == NULL)
        *flagsp = fld_isset(dbmfp->config_flags, DB_MPOOL_NOFILE | DB_MPOOL_UNLINK);
    else {
        if (mfp->no_backing_file)
            fld_set(&(*flagsp), DB_MPOOL_NOFILE);
        if (mfp->unlink_on_close)
            fld_set(&(*flagsp), DB_MPOOL_UNLINK);
    }
    return 0;
}

/*
 *	Set the DB_MPOOLFILE flags;
 */
int __memp_set_flags(DB_MPOOLFILE *dbmfp, uint32_t flags, int onoff)
{
    int ret;

    struct __env *env = dbmfp->env;
    MPOOLFILE *mfp = dbmfp->mfp;

    switch (flags) {
    case DB_MPOOL_NOFILE:
        if (mfp == NULL)
            if (onoff)
                fld_set(&(dbmfp->config_flags), DB_MPOOL_NOFILE);
            else
                fld_clear(&(dbmfp->config_flags), DB_MPOOL_NOFILE);
        else
            mfp->no_backing_file = onoff;
        break;
    case DB_MPOOL_UNLINK:
        if (mfp == NULL)
            if (onoff)
                fld_set(&(dbmfp->config_flags), DB_MPOOL_UNLINK);
            else
                fld_clear(&(dbmfp->config_flags), DB_MPOOL_UNLINK);
        else
            mfp->unlink_on_close = onoff;
        break;
    default:
        if ((ret = __db_fchk(env, "DB_MPOOLFILE->set_flags", flags,
                             DB_MPOOL_NOFILE | DB_MPOOL_UNLINK)) != 0)
            return ret;
        break;
    }
    return 0;
}

/*
 *	Get the file type (as registered).
 */
int __memp_get_ftype(DB_MPOOLFILE *dbmfp, int *ftypep)
{
    *ftypep = dbmfp->ftype;
    return 0;
}

/*
 *	DB_MPOOLFILE->set_ftype.
 */
int __memp_set_ftype(DB_MPOOLFILE *dbmfp, int ftype)
{
    MPF_ILLEGAL_AFTER_OPEN(dbmfp, "DB_MPOOLFILE->set_ftype");

    dbmfp->ftype = ftype;
    return 0;
}

/*
 *	Get the page's LSN offset.
 */
static int __memp_get_lsn_offset(DB_MPOOLFILE *dbmfp, int32_t *lsn_offsetp)
{
    *lsn_offsetp = dbmfp->lsn_offset;
    return 0;
}

/*
 *	Set the page's LSN offset.
 */
int __memp_set_lsn_offset(DB_MPOOLFILE *dbmfp, int32_t lsn_offset)
{
    MPF_ILLEGAL_AFTER_OPEN(dbmfp, "DB_MPOOLFILE->set_lsn_offset");

    dbmfp->lsn_offset = lsn_offset;
    return 0;
}

/*
 *	Get the file's maximum size.
 */
static int __memp_get_maxsize(DB_MPOOLFILE *dbmfp, uint32_t *gbytesp, uint32_t *bytesp)
{
    DB_THREAD_INFO *ip;
    struct __env *env;
    MPOOLFILE *mfp;

    if ((mfp = dbmfp->mfp) == NULL) {
        *gbytesp = dbmfp->gbytes;
        *bytesp = dbmfp->bytes;
    } else {
        env = dbmfp->env;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;

        if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        *gbytesp = (uint32_t)(mfp->maxpgno / (GIGABYTE / mfp->pagesize));
        *bytesp = (uint32_t)((mfp->maxpgno % (GIGABYTE / mfp->pagesize)) * mfp->pagesize);
        if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
            return DB_RUNRECOVERY;

        env_leave(env, ip);
    }

    return 0;
}

/*
 *	Set the file's maximum size.
 */
static int __memp_set_maxsize(DB_MPOOLFILE *dbmfp, uint32_t gbytes, uint32_t bytes)
{
    DB_THREAD_INFO *ip;
    struct __env *env;
    MPOOLFILE *mfp;

    if ((mfp = dbmfp->mfp) == NULL) {
        dbmfp->gbytes = gbytes;
        dbmfp->bytes = bytes;
    } else {
        env = dbmfp->env;
        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;

        if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        mfp->maxpgno = (db_pgno_t)(gbytes * (GIGABYTE / mfp->pagesize));
        mfp->maxpgno += (db_pgno_t)((bytes + mfp->pagesize - 1) / mfp->pagesize);
        if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
            return DB_RUNRECOVERY;

        env_leave(env, ip);
    }

    return 0;
}

/*
 *	Get the pgin/pgout cookie.
 */
int __memp_get_pgcookie(DB_MPOOLFILE *dbmfp, struct db_dbt *pgcookie)
{
    if (dbmfp->pgcookie == NULL) {
        pgcookie->size = 0;
        pgcookie->data = "";
    } else
        memcpy(pgcookie, dbmfp->pgcookie, sizeof(struct db_dbt));
    return 0;
}

/*
 *	Set the pgin/pgout cookie.
 */
int __memp_set_pgcookie(DB_MPOOLFILE *dbmfp, struct db_dbt *pgcookie)
{
    struct db_dbt *cookie;
    int ret;

    MPF_ILLEGAL_AFTER_OPEN(dbmfp, "DB_MPOOLFILE->set_pgcookie");
    struct __env *env = dbmfp->env;

    cookie = calloc(1, sizeof(*cookie));
    ret = 0;
    if (cookie == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(*cookie)));
        return ret;
    }
    ret = __os_malloc(env, pgcookie->size, &cookie->data);
    if (ret != 0) {
        free(cookie);
        return ret;
    }

    memcpy(cookie->data, pgcookie->data, pgcookie->size);
    cookie->size = pgcookie->size;

    dbmfp->pgcookie = cookie;
    return 0;
}

/*
 *	Set the cache priority for pages from this file.
 */
int __memp_get_priority(DB_MPOOLFILE *dbmfp, DB_CACHE_PRIORITY *priorityp)
{
    switch (dbmfp->priority) {
    case MPOOL_PRI_VERY_LOW:
        *priorityp = DB_PRIORITY_VERY_LOW;
        break;
    case MPOOL_PRI_LOW:
        *priorityp = DB_PRIORITY_LOW;
        break;
    case MPOOL_PRI_DEFAULT:
        *priorityp = DB_PRIORITY_DEFAULT;
        break;
    case MPOOL_PRI_HIGH:
        *priorityp = DB_PRIORITY_HIGH;
        break;
    case MPOOL_PRI_VERY_HIGH:
        *priorityp = DB_PRIORITY_VERY_HIGH;
        break;
    default:
        __db_errx(dbmfp->env,
                  DB_STR_A("3031", "DB_MPOOLFILE->get_priority: unknown priority value: %d", "%d"),
                  dbmfp->priority);
        return EINVAL;
    }

    return 0;
}

/*
 *	Set the cache priority for pages from this file.
 */
static int __memp_set_priority(DB_MPOOLFILE *dbmfp, DB_CACHE_PRIORITY priority)
{
    switch (priority) {
    case DB_PRIORITY_VERY_LOW:
        dbmfp->priority = MPOOL_PRI_VERY_LOW;
        break;
    case DB_PRIORITY_LOW:
        dbmfp->priority = MPOOL_PRI_LOW;
        break;
    case DB_PRIORITY_DEFAULT:
        dbmfp->priority = MPOOL_PRI_DEFAULT;
        break;
    case DB_PRIORITY_HIGH:
        dbmfp->priority = MPOOL_PRI_HIGH;
        break;
    case DB_PRIORITY_VERY_HIGH:
        dbmfp->priority = MPOOL_PRI_VERY_HIGH;
        break;
    default:
        __db_errx(dbmfp->env,
                  DB_STR_A("3032", "DB_MPOOLFILE->set_priority: unknown priority value: %d", "%d"),
                  priority);
        return EINVAL;
    }

    /* Update the underlying file if we've already opened it. */
    if (dbmfp->mfp != NULL)
        dbmfp->mfp->priority = dbmfp->priority;

    return 0;
}

/*
 *	Return the page number of the last page in the file.
 *
 * !!!
 * The method is undocumented, but the handle is exported, users occasionally
 * ask for it.
 */
int __memp_get_last_pgno(DB_MPOOLFILE *dbmfp, db_pgno_t *pgnoaddr)
{

    struct __env *env = dbmfp->env;
    MPOOLFILE *mfp = dbmfp->mfp;

    if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    *pgnoaddr = mfp->last_pgno;
    if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
        return DB_RUNRECOVERY;

    return 0;
}

/*
 *	pre/post processing for __memp_get_last_pgno.
 */
static int __memp_get_last_pgno_pp(DB_MPOOLFILE *dbmfp, db_pgno_t *pgnoaddr)
{
    DB_THREAD_INFO *ip;

    int ret = 0;
    int enter_ret = env_enter(dbmfp->env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    ret = __memp_get_last_pgno(dbmfp, pgnoaddr);

    env_leave(dbmfp->env, ip);
    return ret;
}

/*
 *	On errors we print whatever is available as the file name.
 */
char *__memp_fn(DB_MPOOLFILE *dbmfp)
{
    return (__memp_fns(dbmfp->env->env_mp_handle, dbmfp->mfp));
}

/*
 *	On errors we print whatever is available as the file name.
 */
char *__memp_fns(DB_MPOOL *dbmp, MPOOLFILE *mfp)
{
    if (mfp == NULL || mfp->path_off == 0)
        return ((char *)"unknown");

    return ((char *)R_ADDR(dbmp->reginfo, mfp->path_off));
}
