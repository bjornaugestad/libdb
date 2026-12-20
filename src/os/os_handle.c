#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1998, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

static void fdlist_insert_tail(struct __fdlist *head, DB_FH *fhp)
{
    fhp->q.tqe_next = NULL;
    fhp->q.tqe_prev = head->tqh_last;
    *head->tqh_last = fhp;
    head->tqh_last = &fhp->q.tqe_next;
}

static void fdlist_remove(struct __fdlist *head, DB_FH *fhp)
{
    if (fhp->q.tqe_next != NULL)
        fhp->q.tqe_next->q.tqe_prev = fhp->q.tqe_prev;
    else
        head->tqh_last = fhp->q.tqe_prev;
    *fhp->q.tqe_prev = fhp->q.tqe_next;
}

/*
 *	Open a file, using POSIX 1003.1 open flags.
 */
int __os_openhandle(struct __env *env, const char *name, int flags, int mode, DB_FH **fhpp)
{
    DB_FH *fhp;
    unsigned int nrepeat, retries;
    int fcntl_flags, ret;
    /*
     * Allocate the file handle and copy the file name.  We generally only
     * use the name for verbose or error messages, but on systems where we
     * can't unlink temporary files immediately, we use the name to unlink
     * the temporary file when the file handle is closed.
     *
     * Lock the struct __env handle and insert the new file handle on the list.
     */
    fhp = calloc(1, sizeof(DB_FH));
    ret = 0;
    if (fhp == NULL) {
        ret = errno;
        __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(DB_FH)));
        return ret;
    }
    ret = __os_strdup(env, name, &fhp->name);
    if (ret != 0)
        goto err;
    if (env != NULL) {
        if ((env->env_mtx_env) != MUTEX_INVALID && mutex_lock(env, env->env_mtx_env, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        fdlist_insert_tail(&env->env_fdlist, fhp);
        if ((env->env_mtx_env) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_env) != 0)
            return DB_RUNRECOVERY;
        fh_set_flags(fhp, DB_FH_ENVLINK);
    }

    /* If the application specified an interface, use it. */
    if (DB_GLOBAL(gl_j_open) != NULL) {
        if ((fhp->fd = DB_GLOBAL(gl_j_open)(name, flags, mode)) == -1) {
            ret = errno;
            goto err;
        }
        goto done;
    }

    retries = 0;
    for (nrepeat = 1; nrepeat < 4; ++nrepeat) {
        ret = 0;
#ifdef __VMS
        /*
         * !!!
         * Open with full sharing on VMS.
         *
         * We use these flags because they are the ones set by the VMS
         * CRTL mmap() call when it opens a file, and we have to be
         * able to open files that mmap() has previously opened, e.g.,
         * when we're joining already existing struct db regions.
         */
        fhp->fd = open(name, flags, mode, "shr=get,put,upd,del,upi");
#else
        fhp->fd = open(name, flags, mode);
#endif
        if (fhp->fd != -1) {
            ret = 0;
            break;
        }

        switch (ret = errno) {
        case EMFILE:
        case ENFILE:
        case ENOSPC:
            /*
             * If it's a "temporary" error, we retry up to 3 times,
             * waiting up to 12 seconds.  While it's not a problem
             * if we can't open a database, an inability to open a
             * log file is cause for serious dismay.
             */
            __os_yield(env, nrepeat * 2, 0);
            break;
        case EAGAIN:
        case EBUSY:
        case EINTR:
            /*
             * If an EAGAIN, EBUSY or EINTR, retry immediately for
             * DB_RETRY times.
             */
            if (++retries < DB_RETRY)
                --nrepeat;
            break;
        default:
            /* Open is silent on error. */
            goto err;
        }
    }

    if (ret == 0) {
        /* Deny file descriptor access to any child process. */
        if ((fcntl_flags = fcntl(fhp->fd, F_GETFD)) == -1 ||
            fcntl(fhp->fd, F_SETFD, fcntl_flags | FD_CLOEXEC) == -1) {
            ret = errno;
            __db_syserr(env, ret, DB_STR("0162", "fcntl(F_SETFD)"));
            goto err;
        }

done:
        fh_set_flags(fhp, DB_FH_OPENED);
        *fhpp = fhp;
        return 0;
    }

err:
    (void)__os_closehandle(env, fhp);
    return ret;
}

/*
 *	Close a file.
 */
int __os_closehandle(struct __env *env, DB_FH *fhp)
{
    DB_ENV *dbenv;

    int ret = 0;

    /*
     * If we linked the DB_FH handle into the struct __env, it needs to be
     * unlinked.
     */
    DB_ASSERT(env, env != NULL || !fh_isset_flags(fhp, DB_FH_ENVLINK));

    if (env != NULL) {
        dbenv = env->env_dbenv;
        if (fhp->name != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS | DB_VERB_FILEOPS_ALL))
            __db_msg(env, DB_STR_A("0163", "fileops: close %s", "%s"), fhp->name);

        if (fh_isset_flags(fhp, DB_FH_ENVLINK)) {
            /*
             * Lock the struct __env handle and remove this file
             * handle from the list.
             */
            if ((env->env_mtx_env) != MUTEX_INVALID && mutex_lock(env, env->env_mtx_env, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
            fdlist_remove(&env->env_fdlist, fhp);
            if ((env->env_mtx_env) != MUTEX_INVALID && mutex_unlock(env, env->env_mtx_env) != 0)
                return DB_RUNRECOVERY;
        }
    }

    /* Discard any underlying system file reference. */
    if (fh_isset_flags(fhp, DB_FH_OPENED)) {
        if (DB_GLOBAL(gl_j_close) != NULL)
            ret = DB_GLOBAL(gl_j_close)(fhp->fd);
        else
            RETRY_CHK((close(fhp->fd)), ret);
        if (ret != 0) {
            __db_syserr(env, ret, DB_STR("0164", "close"));
        }
    }

    /* Unlink the file if we haven't already done so. */
    if (fh_isset_flags(fhp, DB_FH_UNLINK))
        (void)__os_unlink(env, fhp->name, 0);

    if (fhp->name != NULL)
        free(fhp->name);
    free(fhp);

    return ret;
}
