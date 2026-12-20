#include "dbinc/db_dbt.h"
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
#include "dbinc/db_log_cursor.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/log.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"

static int __absname(struct __env *, char *, char *, char **);
static int __build_data(struct __env *, char *, char ***);
static int __cmpfunc(const void *, const void *);
static int __usermem(struct __env *, char ***);

/*
 *	struct __env->log_archive pre/post processing.
 */
int __log_archive_pp(DB_ENV *dbenv, char ***listp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_archive", DB_INIT_LOG);

#undef OKFLAGS
#define OKFLAGS (DB_ARCH_ABS | DB_ARCH_DATA | DB_ARCH_LOG | DB_ARCH_REMOVE)
    if (flags != 0) {
        if ((ret = __db_fchk(env, "DB_ENV->log_archive", flags, OKFLAGS)) != 0)
            return ret;
        if ((ret = __db_fcchk(env, "DB_ENV->log_archive", flags, DB_ARCH_DATA, DB_ARCH_LOG)) != 0)
            return ret;
        if ((ret = __db_fcchk(env, "DB_ENV->log_archive", flags, DB_ARCH_REMOVE,
                              DB_ARCH_ABS | DB_ARCH_DATA | DB_ARCH_LOG)) != 0)
            return ret;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__log_archive(env, listp, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->log_archive.  Internal.
 */
int __log_archive(struct __env *env, char ***listp, uint32_t flags)
{
    struct db_dbt rec;
    DB_LOG *dblp;
    struct db_log_cursor *logc;
    struct db_lsn stable_lsn;
    LOG *lp;
    unsigned int array_size, n;
    uint32_t fnum;
    int handle_check, ret, t_ret;
    char **array, **arrayp, *name, *p, *pref;
    char path[DB_MAXPATHLEN];

    dblp = env->env_lg_handle;
    lp = (LOG *)dblp->reginfo.primary;
    array = NULL;
    name = NULL;
    ret = 0;

    if (flags != DB_ARCH_REMOVE)
        *listp = NULL;

    /* There are no log files if logs are in memory. */
    if (lp->db_log_inmemory) {
        flags_clear(&flags, ~DB_ARCH_DATA);
        if (flags == 0)
            return 0;
    }

    /*
     * Check if the user wants the list of log files to remove and we're
     * at a bad time in replication initialization.
     */
    handle_check = 0;
    if (!flags_isset(flags, DB_ARCH_DATA) && !flags_isset(flags, DB_ARCH_LOG)) {
        /*
         * If we're locked out, just return success.  No files
         * can be archived right now.  Any other error pass back
         * to the caller.
         */
        handle_check = IS_ENV_REPLICATED(env);
        if (handle_check && (ret = __archive_rep_enter(env)) != 0) {
            if (ret == DB_REP_LOCKOUT)
                ret = 0;
            return ret;
        }
    }

    /*
     * Prepend the original absolute pathname if the user wants an
     * absolute path to the database environment directory.
     */
    if (flags_isset(flags, DB_ARCH_ABS)) {
        if (getcwd(path, sizeof(path)) == NULL) {
            ret = errno;
            __db_err(env, ret, DB_STR("2570", "no absolute path for the current directory"));
            goto err;
        }
        pref = path;
    } else
        pref = NULL;

    flags_clear(&flags, DB_ARCH_ABS);
    switch (flags) {
    case DB_ARCH_DATA:
        ret = __build_data(env, pref, listp);
        goto err;
    case DB_ARCH_LOG:
        memset(&rec, 0, sizeof(rec));
        ret = __log_cursor(env, &logc);
        if (ret != 0)
            goto err;
        lsn_set_zero(&stable_lsn);
        ret = __logc_get(logc, &stable_lsn, &rec, DB_LAST);
        if ((t_ret = __logc_close(logc)) != 0 && ret == 0)
            ret = t_ret;
        if (ret != 0)
            goto err;
        fnum = stable_lsn.file;
        break;
    case DB_ARCH_REMOVE:
        __log_autoremove(env);
        goto err;
    case 0:

        ret = __log_get_stable_lsn(env, &stable_lsn, 1);
        /*
         * A return of DB_NOTFOUND means the checkpoint LSN
         * is before the beginning of the log files we have.
         * This is not an error; it just means we're done.
         */
        if (ret != 0) {
            if (ret == DB_NOTFOUND)
                ret = 0;
            goto err;
        }
        /* Remove any log files before the last stable LSN. */
        fnum = stable_lsn.file - 1;
        break;
    default:
        ret = __db_unknown_path(env, "__log_archive");
        goto err;
    }

#define LIST_INCREMENT 64
    /* Get some initial space. */
    array_size = 64;
    ret = __os_malloc(env, sizeof(char *) * array_size, &array);
    if (ret != 0)
        goto err;
    array[0] = NULL;

    /* Build an array of the file names. */
    for (n = 0; fnum > 0; --fnum) {
        if ((ret = __log_name(dblp, fnum, &name, NULL, 0)) != 0) {
            free(name);
            goto err;
        }
        if (__os_exists(env, name, NULL) != 0) {
            free(name);
            name = NULL;
            if (flags_isset(flags, DB_ARCH_LOG) && fnum == stable_lsn.file)
                continue;
            break;
        }

        if (n >= array_size - 2) {
            array_size += LIST_INCREMENT;
            ret = __os_realloc(env, sizeof(char *) * array_size, &array);
            if (ret != 0)
                goto err;
        }

        if (pref != NULL) {
            ret = __absname(env, pref, name, &array[n]);
            if (ret != 0)
                goto err;
            free(name);
        } else if ((p = __db_rpath(name)) != NULL) {
            ret = __os_strdup(env, p + 1, &array[n]);
            if (ret != 0)
                goto err;
            free(name);
        } else
            array[n] = name;

        name = NULL;
        array[++n] = NULL;
    }

    /* If there's nothing to return, we're done. */
    if (n == 0)
        goto err;

    /* Sort the list. */
    qsort(array, (size_t)n, sizeof(char *), __cmpfunc);

    /* Rework the memory. */
    ret = __usermem(env, &array);
    if (ret != 0)
        goto err;

    if (listp != NULL)
        *listp = array;

    if (0) {
err:
        if (array != NULL) {
            for (arrayp = array; *arrayp != NULL; ++arrayp)
                free(*arrayp);
            free(array);
        }
        free(name);
    }
    if (handle_check && (t_ret = __archive_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Get the stable lsn based on where checkpoints are.
 */
int __log_get_stable_lsn(struct __env *env, struct db_lsn *stable_lsn, int group_wide)
{
    struct db_dbt rec;
    struct db_log_cursor *logc;
    __txn_ckp_args *ckp_args;
    int ret, t_ret;

    LOG *lp = env->env_lg_handle->reginfo.primary;

    ret = 0;
    memset(&rec, 0, sizeof(rec));
    if (!env_txn_on(env)) {
        ret = __log_get_cached_ckp_lsn(env, stable_lsn);
        if (ret != 0)
            goto err;
        /*
         * No need to check for a return value of DB_NOTFOUND;
         * __txn_findlastckp returns 0 if no checkpoint record
         * is found.  Instead of checking the return value, we
         * check to see if the return LSN has been filled in.
         */
        if (lsn_is_zero(*stable_lsn) && (ret = __txn_findlastckp(env, stable_lsn, NULL)) != 0)
            goto err;
        /*
         * If the LSN has not been filled in return DB_NOTFOUND
         * so that the caller knows it may be done.
         */
        if (lsn_is_zero(*stable_lsn)) {
            ret = DB_NOTFOUND;
            goto err;
        }
    } else if ((ret = __txn_getckp(env, stable_lsn)) != 0)
        goto err;
    ret = __log_cursor(env, &logc);
    if (ret != 0)
        goto err;
    /*
     * Read checkpoint records until we find one that is on disk,
     * then copy the ckp_lsn to the stable_lsn;
     */
    while ((ret = __logc_get(logc, stable_lsn, &rec, DB_SET)) == 0 &&
           (ret = __txn_ckp_read(env, rec.data, &ckp_args)) == 0) {
        if (stable_lsn->file < lp->s_lsn.file ||
            (stable_lsn->file == lp->s_lsn.file && stable_lsn->offset < lp->s_lsn.offset)) {
            *stable_lsn = ckp_args->ckp_lsn;
            free(ckp_args);
            break;
        }
        *stable_lsn = ckp_args->last_ckp;
        free(ckp_args);
    }
    if ((t_ret = __logc_close(logc)) != 0 && ret == 0)
        ret = t_ret;
#ifdef HAVE_REPLICATION_THREADS
    /*
     * If we have RepMgr, get the minimum group-aware LSN.
     */
    if (group_wide && ret == 0 && env_rep_on(env) && APP_IS_REPMGR(env) &&
        (t_ret = __repmgr_stable_lsn(env, stable_lsn)) != 0)
        ret = t_ret;
#else
#endif
err:
    return ret;
}

/*
 *	Delete any non-essential log files.
 */
void __log_autoremove(struct __env *env)
{
    int ret;
    char **begin, **list;

    /*
     * Complain if there's an error, but don't return the error to our
     * caller.  Auto-remove is done when writing a log record, and we
     * don't want to fail a write, which could fail the corresponding
     * committing transaction, for a permissions error.
     */
    if ((ret = __log_archive(env, &list, DB_ARCH_ABS)) != 0) {
        if (ret != DB_NOTFOUND)
            __db_err(env, ret, DB_STR("2571", "log file auto-remove"));
        return;
    }

    /* Remove the files. */
    if (list != NULL) {
        for (begin = list; *list != NULL; ++list)
            (void)__os_unlink(env, *list, 0);
        free(begin);
    }
}

/*
 *	Build a list of datafiles for return.
 */
static int __build_data(struct __env *env, char *pref, char ***listp)
{
    struct db_dbt rec;
    struct db_log_cursor *logc;
    struct db_lsn lsn;
    __dbreg_register_args *argp;
    unsigned int array_size, last, n, nxt;
    uint32_t rectype;
    int ret, t_ret;
    char **array, **arrayp, **list, **lp, *p, *real_name;

    /* Get some initial space. */
    array_size = 64;
    ret = __os_malloc(env, sizeof(char *) * array_size, &array);
    if (ret != 0)
        return ret;
    array[0] = NULL;

    memset(&rec, 0, sizeof(rec));
    ret = __log_cursor(env, &logc);
    if (ret != 0)
        return ret;
    for (n = 0; (ret = __logc_get(logc, &lsn, &rec, DB_PREV)) == 0;) {
        if (rec.size < sizeof(rectype)) {
            ret = EINVAL;
            __db_errx(env, DB_STR("2572", "DB_ENV->log_archive: bad log record"));
            break;
        }

        LOGCOPY_32(env, &rectype, rec.data);
        if (rectype != DB___dbreg_register)
            continue;
        ret = __dbreg_register_read(env, rec.data, &argp);
        if (ret != 0) {
            ret = EINVAL;
            __db_errx(env, DB_STR("2573", "DB_ENV->log_archive: unable to read log record"));
            break;
        }

        if (n >= array_size - 2) {
            array_size += LIST_INCREMENT;
            ret = __os_realloc(env, sizeof(char *) * array_size, &array);
            if (ret != 0)
                goto free_continue;
        }

        ret = __os_strdup(env, argp->name.data, &array[n++]);
        if (ret != 0)
            goto free_continue;
        array[n] = NULL;

        if (argp->ftype == DB_QUEUE) {
            ret = __qam_extent_names(env, argp->name.data, &list);
            if (ret != 0)
                goto q_err;
            for (lp = list; lp != NULL && *lp != NULL; lp++) {
                if (n >= array_size - 2) {
                    array_size += LIST_INCREMENT;
                    ret = __os_realloc(env, sizeof(char *) * array_size, &array);
                    if (ret != 0)
                        goto q_err;
                }
                ret = __os_strdup(env, *lp, &array[n++]);
                if (ret != 0)
                    goto q_err;
                array[n] = NULL;
            }
q_err:
            free(list);
        }
free_continue:
        free(argp);
        if (ret != 0)
            break;
    }
    if (ret == DB_NOTFOUND)
        ret = 0;
    if ((t_ret = __logc_close(logc)) != 0 && ret == 0)
        ret = t_ret;
    if (ret != 0)
        goto err1;

    /* If there's nothing to return, we're done. */
    if (n == 0) {
        ret = 0;
        *listp = NULL;
        goto err1;
    }

    /* Sort the list. */
    qsort(array, (size_t)n, sizeof(char *), __cmpfunc);

    /*
     * Build the real pathnames, discarding nonexistent files and
     * duplicates.
     */
    for (last = nxt = 0; nxt < n;) {
        /*
         * Discard duplicates.  Last is the next slot we're going
         * to return to the user, nxt is the next slot that we're
         * going to consider.
         */
        if (last != nxt) {
            array[last] = array[nxt];
            array[nxt] = NULL;
        }
        for (++nxt; nxt < n && strcmp(array[last], array[nxt]) == 0; ++nxt) {
            free(array[nxt]);
            array[nxt] = NULL;
        }

        /* Get the real name. */
        if ((ret = __db_appname(env, DB_APP_DATA, array[last], NULL, &real_name)) != 0)
            goto err2;

        /* If the file doesn't exist, ignore it. */
        if (__os_exists(env, real_name, NULL) != 0) {
            free(real_name);
            free(array[last]);
            array[last] = NULL;
            continue;
        }

        /* Rework the name as requested by the user. */
        free(array[last]);
        array[last] = NULL;
        if (pref != NULL) {
            ret = __absname(env, pref, real_name, &array[last]);
            free(real_name);
            if (ret != 0)
                goto err2;
        } else if ((p = __db_rpath(real_name)) != NULL) {
            ret = __os_strdup(env, p + 1, &array[last]);
            free(real_name);
            if (ret != 0)
                goto err2;
        } else
            array[last] = real_name;
        ++last;
    }

    /* NULL-terminate the list. */
    array[last] = NULL;

    /* Rework the memory. */
    ret = __usermem(env, &array);
    if (ret != 0)
        goto err1;

    *listp = array;
    return 0;

err2: /*
     * XXX
     * We've possibly inserted NULLs into the array list, so clean up a
     * bit so that the other error processing works.
     */
    if (array != NULL)
        for (; nxt < n; ++nxt)
            free(array[nxt]);
    /* FALLTHROUGH */

err1:
    if (array != NULL) {
        for (arrayp = array; *arrayp != NULL; ++arrayp)
            free(*arrayp);
        free(array);
    }
    return ret;
}

/*
 *	Return an absolute path name for the file.
 */
static int __absname(struct __env *env, char *pref, char *name, char **newnamep)
{
    int isabspath, ret;
    char *newname;

    size_t l_name = strlen(name);
    isabspath = path_is_absolute(name);
    size_t l_pref = isabspath ? 0 : strlen(pref);

    /* Malloc space for concatenating the two. */
    ret = __os_malloc(env, l_pref + l_name + 2, &newname);
    if (ret != 0)
        return ret;
    *newnamep = newname;

    /* Build the name.  If `name' is an absolute path, ignore any prefix. */
    if (!isabspath) {
        memcpy(newname, pref, l_pref);
        if (newname[l_pref - 1] != '/')
            newname[l_pref++] = '/';
    }
    memcpy(newname + l_pref, name, l_name + 1);

    return 0;
}

/*
 *	Create a single chunk of memory that holds the returned information.
 *	If the user has their own malloc routine, use it.
 */
static int __usermem(struct __env *env, char ***listp)
{
    size_t len;
    int ret;
    char **array, **arrayp, **orig, *strp;

    /* Find out how much space we need. */
    for (len = 0, orig = *listp; *orig != NULL; ++orig)
        len += sizeof(char *) + strlen(*orig) + 1;
    len += sizeof(char *);

    /* Allocate it and set up the pointers. */
    ret = __os_umalloc(env, len, &array);
    if (ret != 0)
        return ret;

    strp = (char *)(array + (orig - *listp) + 1);

    /* Copy the original information into the new memory. */
    for (orig = *listp, arrayp = array; *orig != NULL; ++orig, ++arrayp) {
        len = strlen(*orig);
        memcpy(strp, *orig, len + 1);
        *arrayp = strp;
        strp += len + 1;

        free(*orig);
    }

    /* NULL-terminate the list. */
    *arrayp = NULL;

    free(*listp);
    *listp = array;

    return 0;
}

static int __cmpfunc(const void *p1, const void *p2)
{
    return (strcmp(*((char *const *)p1), *((char *const *)p2)));
}
