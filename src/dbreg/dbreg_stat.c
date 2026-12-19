#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_stat_print.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/txn.h"

#ifdef HAVE_STATISTICS
static int __dbreg_print_all(ENV *, uint32_t);

/*
 *	Print the dbreg statistics.
 */
int __dbreg_stat_print(ENV *env, uint32_t flags)
{
    int ret;

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __dbreg_print_all(env, flags)) != 0)
        return ret;

    return 0;
}

/*
 *	Display the contents of an FNAME structure.
 */
void __dbreg_print_fname(ENV *env, FNAME *fnp)
{
    static const FN fn[] = {{DB_FNAME_DURABLE, "DB_FNAME_DURABLE"},
                            {DB_FNAME_NOTLOGGED, "DB_FNAME_NOTLOGGED"},
                            {DB_FNAME_CLOSED, "DB_FNAME_CLOSED"},
                            {DB_FNAME_RECOVER, "DB_FNAME_RECOVER"},
                            {0, NULL}};

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "struct db handle FNAME contents:");
    stat_print_long(env, "log ID", (long)fnp->id);
    stat_print_ulong(env, "Meta pgno", (unsigned long)fnp->meta_pgno);
    __db_print_fileid(env, fnp->ufid, "\tFile ID");
    stat_print_ulong(env, "create txn", (unsigned long)fnp->create_txnid);
    stat_print_ulong(env, "refcount", (unsigned long)fnp->txn_ref);
    __db_prflags(env, NULL, fnp->flags, fn, NULL, "\tFlags");
}

/*
 *	Display the ENV's list of files.
 */
static int __dbreg_print_all(ENV *env, uint32_t flags)
{
    struct db *dbp;
    FNAME *fnp;
    int32_t *stack;
    int del, first;
    uint32_t i;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    __db_msg(env, "LOG FNAME list:");
    __mutex_print_debug_single(env, "File name mutex", lp->mtx_filelist, flags);

    stat_print_long(env, "Fid max", (long)lp->fid_max);
    stat_print_long(env, "Log buffer size", (long)lp->buffer_size);

    if ((lp->mtx_filelist) != MUTEX_INVALID && mutex_lock(env, lp->mtx_filelist, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    first = 1;
    SH_TAILQ_FOREACH(fnp, &lp->fq, q, __fname)
    {
        if (first) {
            first = 0;
            __db_msg(env, "ID\tName\t\tType\tPgno\tPid\tTxnid\tFlags\tRef\tDBP-info");
        }
        dbp = fnp->id >= dblp->dbentry_cnt ? NULL : dblp->dbentry[fnp->id].dbp;
        del = fnp->id >= dblp->dbentry_cnt ? 0 : dblp->dbentry[fnp->id].deleted;
        __db_msg(
            env, "%ld\t%-8s%s%-8s%s\t%lu\t%lu\t%lx\t%lx\t%lx\t%s", (long)fnp->id,
            fnp->fname_off == INVALID_ROFF ? "" : (char *)R_ADDR(&dblp->reginfo, fnp->fname_off),
            fnp->dname_off == INVALID_ROFF ? "" : ":",
            fnp->dname_off == INVALID_ROFF ? "" : (char *)R_ADDR(&dblp->reginfo, fnp->dname_off),
            __db_dbtype_to_string(fnp->s_type), (unsigned long)fnp->meta_pgno, (unsigned long)fnp->pid,
            (unsigned long)fnp->create_txnid, (unsigned long)fnp->flags, (unsigned long)fnp->txn_ref,
            dbp == NULL ? "No DBP" : "DBP");
        if (dbp != NULL)
            __db_msg(env, " (%d %lx %lx)", del, P_TO_ULONG(dbp),
                     (unsigned long)(dbp == NULL ? 0 : dbp->flags));
    }
    if ((lp->mtx_filelist) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_filelist) != 0)
        return DB_RUNRECOVERY;

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "LOG region list of free IDs.");
    if (lp->free_fid_stack == INVALID_ROFF)
        __db_msg(env, "Free id stack is empty.");
    else {
        stat_print_ulong(env, "Free id array size", (unsigned long)lp->free_fids_alloced);
        stat_print_ulong(env, "Number of ids on the free stack", (unsigned long)lp->free_fids);
        stack = R_ADDR(&dblp->reginfo, lp->free_fid_stack);
        for (i = 0; i < lp->free_fids; i++)
            stat_print_long(env, "fid", (long)(stack[i]));
    }

    return 0;
}
#endif
