#include "dbinc/db_dbt.h"
#include <errno.h>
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
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/qam.h"
#include "dbinc/txn.h"

/*
 * LSNs in queue data pages are advisory.  They do not have to be accurate
 * as all operations are idempotent on records.  They should not be rolled
 * forward during recovery as committed transaction may obscure updates from
 * an incomplete transaction that updates the same page.  The incomplete
 * transaction may be completed during a later hot backup cycle.
 */

/* Queue version of REC_DIRTY -- needs to probe the correct file. */
#define QAM_DIRTY(dbc, pgno, pagep)                                                                \
    if ((ret = __qam_dirty((dbc), pgno, pagep, (dbc)->priority)) != 0) {                           \
        ret = __db_pgerr((dbc)->dbp, (pgno), ret);                                                 \
        goto out;                                                                                  \
    }

static int __qam_adjust_first(struct db *file_dbp, DBC *dbc, QMETA *meta, db_recno_t recno)
{
    uint32_t rec_ext;
    int exact, ret;

    ret = 0;
    if (meta->page_ext == 0)
        rec_ext = 0;
    else
        rec_ext = meta->page_ext * meta->rec_page;
    QUEUE_CURSOR *cp = (QUEUE_CURSOR *)dbc->internal;
    if (meta->first_recno == RECNO_OOB)
        meta->first_recno++;
    while (meta->first_recno != meta->cur_recno && !QAM_BEFORE_FIRST(meta, recno)) {
        ret = __qam_position(dbc, &meta->first_recno, 0, &exact);
        if (ret != 0)
            return ret;
        if (cp->common.page != NULL && (ret = __qam_fput(dbc, cp->common.pgno, cp->common.page, dbc->priority)) != 0)
            return ret;

        if (exact == 1)
            break;
        if (cp->common.page != NULL && rec_ext != 0 && meta->first_recno % rec_ext == 0)
            if ((ret = __qam_fremove(file_dbp, cp->common.pgno)) != 0)
                return ret;
        if ((ret = __memp_dirty(file_dbp->mpf, &meta, dbc->thread_info, NULL, dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
            goto out;
        }
        QAM_INC_RECNO(meta->first_recno);
    }
out:
    return ret;
}

static inline int rec_read_qam_incfirst(struct __env *env, struct rec_state *s,
    void *td, void *data, __qam_incfirst_args **args)
{
    int ret = rec_read(env, s, td, data,
        __qam_incfirst_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_qam_mvptr(struct __env *env, struct rec_state *s,
    void *td, void *data, __qam_mvptr_args **args)
{
    int ret = rec_read(env, s, td, data,
        __qam_mvptr_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_qam_del(struct __env *env, struct rec_state *s,
    void *td, void *data, __qam_del_args **args)
{
    int ret = rec_read(env, s, td, data,
        __qam_del_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_qam_delext(struct __env *env, struct rec_state *s,
    void *td, void *data, __qam_delext_args **args)
{
    int ret = rec_read(env, s, td, data,
        __qam_delext_desc, sizeof(**args));
    *args = s->args;
    return ret;
}

static inline int rec_read_qam_add(struct __env *env, struct rec_state *s,
    void *td, void *data, __qam_add_args **args)
{
    int ret = rec_read(env, s, td, data,
        __qam_add_desc, sizeof(**args));
    *args = s->args;
    return ret;
}


/*
 *	Recovery function for incfirst.
 */
int __qam_incfirst_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __qam_incfirst_args *argp;
    struct rec_state rec;
    struct db_lsn trunc_lsn;
    QMETA *meta;


    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__qam_incfirst_print);
    int ret = rec_read_qam_incfirst(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    db_pgno_t metapg = ((QUEUE *)file_dbp->q_internal)->q_meta;

    /* Allocate our own cursor without DB_RECOVER as we need a locker. */
    if ((ret = __db_cursor_int(file_dbp, ip, NULL, DB_QUEUE, PGNO_INVALID, 0, NULL, &rec.dbc)) != 0)
        goto out;
    f_set(&(rec.dbc)->flags, DBC_RECOVER);

    if ((ret = __memp_fget(rec.mpf, &metapg, ip, NULL, 0, &meta)) != 0) {
        if (DB_REDO(op)) {
            if ((ret = __memp_fget(rec.mpf, &metapg, ip, NULL, DB_MPOOL_CREATE, &meta)) != 0)
                goto out;
            meta->dbmeta.pgno = metapg;
            meta->dbmeta.type = P_QAMMETA;
        } else {
            *lsnp = argp->prev_lsn;
            goto out;
        }
    }

    /*
     * Only move first_recno backwards so we pick up the aborted delete.
     * When going forward we need to be careful since
     * we may have bumped over a locked record.
     */
    if (DB_UNDO(op)) {
        if (QAM_BEFORE_FIRST(meta, argp->recno)) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            meta->first_recno = argp->recno;
        }

        trunc_lsn = ((DB_TXNHEAD *)info)->trunc_lsn;
        /* if we are truncating, update the LSN */
        if (!lsn_is_zero(trunc_lsn) && log_compare(dbmeta_lsn_ref(&meta->dbmeta), &trunc_lsn) > 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            dbmeta_set_lsn(&meta->dbmeta, trunc_lsn);
        }
    } else {
        if (log_compare(dbmeta_lsn_ref(&meta->dbmeta), lsnp) < 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            dbmeta_set_lsn(&meta->dbmeta, *lsnp);
        }
        ret = __qam_adjust_first(file_dbp, rec.dbc, meta, argp->recno + 1);
        if (ret != 0)
            goto err;
    }

    ret = __memp_fput(rec.mpf, ip, meta, rec.dbc->priority);
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

    if (0) {
err:
        (void)__memp_fput(rec.mpf, ip, meta, rec.dbc->priority);
    }

out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for mvptr.
 */
int __qam_mvptr_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __qam_mvptr_args *argp;
    struct rec_state rec;
    struct db_lsn trunc_lsn;
    QMETA *meta;
    QUEUE_CURSOR *cp;
    int cmp_n, cmp_p, exact, ret;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__qam_mvptr_print);
    ret = rec_read_qam_mvptr(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /* Allocate our own cursor without DB_RECOVER as we need a locker. */
    if ((ret = __db_cursor_int(file_dbp, ip, NULL, DB_QUEUE, PGNO_INVALID, 0, NULL, &rec.dbc)) != 0)
        goto out;
    f_set(&(rec.dbc)->flags, DBC_RECOVER);

    db_pgno_t metapg = ((QUEUE *)file_dbp->q_internal)->q_meta;

    if ((ret = __memp_fget(rec.mpf, &metapg, ip, NULL, 0, &meta)) != 0) {
        if (DB_REDO(op)) {
            if ((ret = __memp_fget(rec.mpf, &metapg, ip, NULL, DB_MPOOL_CREATE, &meta)) != 0) {
                goto out;
            }
            meta->dbmeta.pgno = metapg;
            meta->dbmeta.type = P_QAMMETA;
        } else {
            *lsnp = argp->prev_lsn;
            goto out;
        }
    }

    cmp_n = log_compare(lsnp, dbmeta_lsn_ref(&meta->dbmeta));
    cmp_p = log_compare(dbmeta_lsn_ref(&meta->dbmeta), &argp->metalsn);

    /*
     * Under normal circumstances, we never undo a movement of one of
     * the pointers.  Just move them along regardless of abort/commit.
     * When going forward we need to verify that this is really where
     * the pointer belongs.  A transaction may roll back and reinsert
     * a record that was missing at the time of this action.
     *
     * If we're undoing a truncate, we need to reset the pointers to
     * their state before the truncate.
     */
    if (DB_UNDO(op)) {
        if ((argp->opcode & QAM_TRUNCATE) && cmp_n <= 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            meta->first_recno = argp->old_first;
            meta->cur_recno = argp->old_cur;
            dbmeta_set_lsn(&meta->dbmeta, argp->metalsn);
        }
        /* If the page lsn is beyond the truncate point, move it back */
        trunc_lsn = ((DB_TXNHEAD *)info)->trunc_lsn;
        if (!lsn_is_zero(trunc_lsn) && log_compare(&trunc_lsn, dbmeta_lsn_ref(&meta->dbmeta)) < 0) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            dbmeta_set_lsn(&meta->dbmeta, argp->metalsn);
        }
    } else if (op == DB_TXN_APPLY || cmp_p == 0) {
        if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
            ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
            goto out;
        }
        cp = (QUEUE_CURSOR *)rec.dbc->internal;
        if ((argp->opcode & QAM_SETFIRST) && meta->first_recno == argp->old_first) {
            if (argp->old_first > argp->new_first)
                meta->first_recno = argp->new_first;
            else {
                ret = __qam_position(rec.dbc, &meta->first_recno, 0, &exact);
                if (ret != 0)
                    goto err;
                if (!exact)
                    meta->first_recno = argp->new_first;
                if (cp->common.page != NULL &&
                    (ret = __qam_fput(rec.dbc, cp->common.pgno, cp->common.page, rec.dbc->priority)) != 0)
                    goto err;
            }
        }

        if ((argp->opcode & QAM_SETCUR) && meta->cur_recno == argp->old_cur) {
            if (argp->old_cur < argp->new_cur)
                meta->cur_recno = argp->new_cur;
            else {
                ret = __qam_position(rec.dbc, &meta->cur_recno, 0, &exact);
                if (ret != 0)
                    goto err;
                if (!exact)
                    meta->cur_recno = argp->new_cur;
                if (cp->common.page != NULL &&
                    (ret = __qam_fput(rec.dbc, cp->common.pgno, cp->common.page, rec.dbc->priority)) != 0)
                    goto err;
            }
        }

        meta->dbmeta.lsn = *lsnp;
    }

    ret = __memp_fput(rec.mpf, ip, meta, rec.dbc->priority);
    if (ret != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

    if (0) {
err:
        (void)__memp_fput(rec.mpf, ip, meta, rec.dbc->priority);
    }

out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for del.
 *		Non-extent version or if there is no data (zero len).
 */
int __qam_del_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __qam_del_args *argp;
    struct rec_state rec;
    QAMDATA *qp;
    int cmp_n, ret, t_ret;

    QMETA *meta = NULL;
    QPAGE *pagep = NULL;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__qam_del_print);
    ret = rec_read_qam_del(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /* Allocate our own cursor without DB_RECOVER as we need a locker. */
    if ((ret = __db_cursor_int(file_dbp, ip, NULL, DB_QUEUE, PGNO_INVALID, 0, NULL, &rec.dbc)) != 0)
        goto out;
    f_set(&(rec.dbc)->flags, DBC_RECOVER);

    /* Get the meta page before latching the page. */
    db_pgno_t metapg = ((QUEUE *)file_dbp->q_internal)->q_meta;
    if ((ret = __memp_fget(rec.mpf, &metapg, ip, NULL, DB_MPOOL_EDIT, &meta)) != 0)
        goto err;

    if ((ret = __qam_fget(rec.dbc, &argp->pgno, DB_MPOOL_CREATE, &pagep)) != 0)
        goto err;

    if (pagep->pgno == PGNO_INVALID) {
        QAM_DIRTY(rec.dbc, argp->pgno, &pagep);
        pagep->pgno = argp->pgno;
        pagep->type = P_QAMDATA;
    }

    cmp_n = log_compare(lsnp, qpage_lsn_ref(pagep));

    if (DB_UNDO(op)) {
        /* make sure first is behind us */
        if (meta->first_recno == RECNO_OOB ||
            (QAM_BEFORE_FIRST(meta, argp->recno) &&
             (meta->first_recno <= meta->cur_recno ||
              meta->first_recno - argp->recno < argp->recno - meta->cur_recno))) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            meta->first_recno = argp->recno;
        }

        /* Need to undo delete - mark the record as present */
        QAM_DIRTY(rec.dbc, pagep->pgno, &pagep);
        qp = QAM_GET_RECORD(file_dbp, pagep, argp->indx);
        f8_set(&(qp)->flags, QAM_VALID);

        /*
         * Move the LSN back to this point;  do not move it forward.
         * If we're in an abort, because we don't hold a page lock,
         * we could foul up a concurrent put.  Having too late an
         * LSN * is harmless in queue except when we're determining
         * what we need to roll forward during recovery.  [#2588]
         */
        if (cmp_n <= 0 && op == DB_TXN_BACKWARD_ROLL)
            qpage_set_lsn(pagep, argp->lsn);

        if (op == DB_TXN_ABORT)
            QAM_WAKEUP(rec.dbc, ret);

    } else if (op == DB_TXN_APPLY || (cmp_n > 0 && DB_REDO(op))) {
        /* Need to redo delete - clear the valid bit */
        QAM_DIRTY(rec.dbc, pagep->pgno, &pagep);
        qp = QAM_GET_RECORD(file_dbp, pagep, argp->indx);
        f8_clear(&(qp)->flags, QAM_VALID);

        /*
         * We only move the LSN forward during replication.
         * During recovery we could obscure an update from
         * a partially completed transaction while processing
         * a hot backup.  [#13823]
         */
        if (op == DB_TXN_APPLY)
            qpage_set_lsn(pagep, *lsnp);
        if ((ret = __qam_fput(rec.dbc, argp->pgno, pagep, rec.dbc->priority)) != 0)
            goto err;
        pagep = NULL;
        ret = __qam_adjust_first(file_dbp, rec.dbc, meta, argp->recno);
        if (ret != 0)
            goto err;
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

err:
    if (pagep != NULL && (t_ret = __qam_fput(rec.dbc, argp->pgno, pagep, rec.dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;
    if (meta != NULL && (t_ret = __memp_fput(rec.mpf, ip, meta, rec.dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for del in an extent based queue.
 */
int __qam_delext_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __qam_delext_args *argp;
    struct rec_state rec;
    QAMDATA *qp;
    int cmp_n, ret, t_ret;

    QMETA *meta = NULL;
    QPAGE *pagep = NULL;

    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__qam_delext_print);
    ret = rec_read_qam_delext(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;

    /* Allocate our own cursor without DB_RECOVER as we need a locker. */
    if ((ret = __db_cursor_int(file_dbp, ip, NULL, DB_QUEUE, PGNO_INVALID, 0, NULL, &rec.dbc)) != 0)
        goto out;
    f_set(&(rec.dbc)->flags, DBC_RECOVER);

    db_pgno_t metapg = ((QUEUE *)file_dbp->q_internal)->q_meta;
    if ((ret = __memp_fget(rec.mpf, &metapg, ip, NULL, DB_MPOOL_EDIT, &meta)) != 0)
        goto err;

    if ((ret = __qam_fget(rec.dbc, &argp->pgno, DB_REDO(op) ? 0 : DB_MPOOL_CREATE, &pagep)) != 0) {
        /*
         * If we are redoing a delete and the page is not there
         * we are done.
         */
        if (DB_REDO(op) && (ret == DB_PAGE_NOTFOUND || ret == ENOENT))
            goto done;
        goto out;
    }

    if (pagep->pgno == PGNO_INVALID) {
        QAM_DIRTY(rec.dbc, argp->pgno, &pagep);
        pagep->pgno = argp->pgno;
        pagep->type = P_QAMDATA;
    }

    cmp_n = log_compare(lsnp, qpage_lsn_ref(pagep));

    if (DB_UNDO(op)) {
        /* make sure first is behind us */
        if (meta->first_recno == RECNO_OOB ||
            (QAM_BEFORE_FIRST(meta, argp->recno) &&
             (meta->first_recno <= meta->cur_recno ||
              meta->first_recno - argp->recno < argp->recno - meta->cur_recno))) {
            meta->first_recno = argp->recno;
        }

        QAM_DIRTY(rec.dbc, pagep->pgno, &pagep);
        ret = __qam_pitem(rec.dbc, pagep, argp->indx, argp->recno, &argp->data);
        if (ret != 0)
            goto err;

        /*
         * Move the LSN back to this point;  do not move it forward.
         * If we're in an abort, because we don't hold a page lock,
         * we could foul up a concurrent put.  Having too late an
         * LSN is harmless in queue except when we're determining
         * what we need to roll forward during recovery.  [#2588]
         */
        if (cmp_n <= 0 && op == DB_TXN_BACKWARD_ROLL)
            qpage_set_lsn(pagep, argp->lsn);

        if (op == DB_TXN_ABORT)
            QAM_WAKEUP(rec.dbc, ret);

    } else if (op == DB_TXN_APPLY || (cmp_n > 0 && DB_REDO(op))) {
        QAM_DIRTY(rec.dbc, pagep->pgno, &pagep);
        /* Need to redo delete - clear the valid bit */
        qp = QAM_GET_RECORD(file_dbp, pagep, argp->indx);
        f8_clear(&(qp)->flags, QAM_VALID);
        /*
         * We only move the LSN forward during replication.
         * During recovery we could obscure an update from
         * a partially completed transaction while processing
         * a hot backup.  [#13823]
         */
        if (op == DB_TXN_APPLY)
            qpage_set_lsn(pagep, *lsnp);
        if ((ret = __qam_fput(rec.dbc, argp->pgno, pagep, rec.dbc->priority)) != 0)
            goto err;
        pagep = NULL;
        ret = __qam_adjust_first(file_dbp, rec.dbc, meta, argp->recno);
        if (ret != 0)
            goto err;
    }

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

err:
    if (pagep != NULL && (t_ret = __qam_fput(rec.dbc, argp->pgno, pagep, rec.dbc->priority)) != 0 &&
        ret == 0)
        ret = t_ret;
    if (meta != NULL && (t_ret = __memp_fput(rec.mpf, ip, meta, rec.dbc->priority)) != 0 && ret == 0)
        ret = t_ret;

out:
    return rec_close(rec.args, rec.dbc, ret);
}

/*
 *	Recovery function for add.
 */
int __qam_add_recover(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp, db_recops op, void *info)
{
    __qam_add_args *argp;
    struct rec_state rec;
    QAMDATA *qp;
    QMETA *meta;
    QPAGE *pagep;
    db_pgno_t metapg;


    DB_THREAD_INFO *ip = ((DB_TXNHEAD *)info)->thread_info;
    REC_PRINT(__qam_add_print);
    int ret = rec_read_qam_add(env, &rec,
        info != NULL ? ((DB_TXNHEAD *)info)->td : NULL,
        dbtp->data, &argp);
    struct db *file_dbp = rec.dbp;
    if (ret == DB_DELETED) {
        ret = 0;
        goto done;
    }
    if (ret != 0)
        goto out;
    ret = rec_open_cursor(&rec, ip);
    if (ret != 0)
        goto out;

    if ((ret = __qam_fget(rec.dbc, &argp->pgno, DB_UNDO(op) ? 0 : DB_MPOOL_CREATE, &pagep)) != 0) {
        /*
         * If we are undoing an append and the page is not there
         * we are done.
         */
        if (DB_UNDO(op) && (ret == DB_PAGE_NOTFOUND || ret == ENOENT))
            goto done;
        goto out;
    }

    if (pagep->pgno == PGNO_INVALID) {
        QAM_DIRTY(rec.dbc, argp->pgno, &pagep);
        pagep->pgno = argp->pgno;
        pagep->type = P_QAMDATA;
    }

    int cmp_n = log_compare(lsnp, qpage_lsn_ref(pagep));

    if (DB_REDO(op)) {
        /* Fix meta-data page. */
        metapg = ((QUEUE *)file_dbp->q_internal)->q_meta;
        if ((ret = __memp_fget(rec.mpf, &metapg, ip, NULL, 0, &meta)) != 0)
            goto err;
        if (QAM_BEFORE_FIRST(meta, argp->recno)) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            meta->first_recno = argp->recno;
        }
        if (argp->recno == meta->cur_recno || QAM_AFTER_CURRENT(meta, argp->recno)) {
            if ((ret = __memp_dirty(rec.mpf, &meta, ip, NULL, rec.dbc->priority, DB_MPOOL_EDIT)) != 0) {
                ret = __db_pgerr(file_dbp, dbmeta_get_pgno(&meta->dbmeta), ret);
                goto out;
            }
            meta->cur_recno = argp->recno + 1;
        }
        ret = __memp_fput(rec.mpf, ip, meta, rec.dbc->priority);
        if (ret != 0)
            goto err;

        /* Now update the actual page if necessary. */
        if (op == DB_TXN_APPLY || cmp_n > 0) {
            QAM_DIRTY(rec.dbc, pagep->pgno, &pagep);
            /* Need to redo add - put the record on page */
            ret = __qam_pitem(rec.dbc, pagep, argp->indx, argp->recno, &argp->data);
            if (ret != 0)
                goto err;
            /*
             * We only move the LSN forward during replication.
             * During recovery we could obscure an update from
             * a partially completed transaction while processing
             * a hot backup.  [#13823]
             */
            if (op == DB_TXN_APPLY) {
                qpage_set_lsn(pagep, *lsnp);
                QAM_WAKEUP(rec.dbc, ret);
            }
        }
    } else if (DB_UNDO(op)) {
        /*
         * Need to undo add
         *	If this was an overwrite, put old record back.
         *	Otherwise just clear the valid bit
         */
        if (argp->olddata.size != 0) {
            QAM_DIRTY(rec.dbc, pagep->pgno, &pagep);
            ret = __qam_pitem(rec.dbc, pagep, argp->indx, argp->recno, &argp->olddata);
            if (ret != 0)
                goto err;

            if (!(argp->vflag & QAM_VALID)) {
                qp = QAM_GET_RECORD(file_dbp, pagep, argp->indx);
                f8_clear(&(qp)->flags, QAM_VALID);
            }
        } else {
            QAM_DIRTY(rec.dbc, pagep->pgno, &pagep);
            qp = QAM_GET_RECORD(file_dbp, pagep, argp->indx);
            qp->flags = 0;
        }

        /*
         * Move the LSN back to this point;  do not move it forward.
         * If we're in an abort, because we don't hold a page lock,
         * we could foul up a concurrent put.  Having too late an
         * LSN is harmless in queue except when we're determining
         * what we need to roll forward during recovery.  [#2588]
         */
        if (cmp_n <= 0 && op == DB_TXN_BACKWARD_ROLL)
            qpage_set_lsn(pagep, argp->lsn);
    }

    if ((ret = __qam_fput(rec.dbc, argp->pgno, pagep, rec.dbc->priority)) != 0)
        goto out;

done:
    *lsnp = argp->prev_lsn;
    ret = 0;

    if (0) {
err:
        (void)__qam_fput(rec.dbc, argp->pgno, pagep, rec.dbc->priority);
    }

out:
    return rec_close(rec.args, rec.dbc, ret);
}
