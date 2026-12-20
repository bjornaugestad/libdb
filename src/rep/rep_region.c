#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2001, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"

static int __rep_egen_init(struct __env *, REP *);
static int __rep_gen_init(struct __env *, REP *);

/*
 *	Initialize the shared memory state for the replication system.
 */
int __rep_open(struct __env *env)
{
    DB_REP *db_rep;
    REGENV *renv;
    REGINFO *infop;
    REP *rep;
    int i, ret;
    char *p;
    char fname[sizeof(REP_DIAGNAME) + 3];

    db_rep = env->env_rep_handle;
    infop = env->env_reginfo;
    renv = infop->primary;
    ret = 0;
    DB_ASSERT(env, DBREP_DIAG_FILES < 100);

    if (renv->rep_off == INVALID_ROFF) {
        /* Must create the region. */
        ret = __env_alloc(infop, sizeof(REP), &rep);
        if (ret != 0)
            return ret;
        memset(rep, 0, sizeof(*rep));
        atomic_init(&rep->rep_flags, 0);
        atomic_init(&rep->rep_master_id, DB_EID_INVALID);
        atomic_init(&rep->rep_gen, 0);
        rep_statistics_init(&rep->rep_stat);

        /*
         * We have the region; fill in the values.  Some values may
         * have been configured before we open the region, and those
         * are taken from the DB_REP structure.
         */
        if ((ret = __mutex_alloc(env, MTX_REP_REGION, 0, &rep->rep_mtx_region)) != 0)
            return ret;
        /*
         * Because we have no way to prevent deadlocks and cannot log
         * changes made to it, we single-thread access to the client
         * bookkeeping database.  This is suboptimal, but it only gets
         * accessed when messages arrive out-of-order, so it should
         * stay small and not be used in a high-performance app.
         */
        if ((ret = __mutex_alloc(env, MTX_REP_DATABASE, 0, &rep->rep_mtx_clientdb)) != 0)
            return ret;

        if ((ret = __mutex_alloc(env, MTX_REP_CHKPT, 0, &rep->rep_mtx_ckp)) != 0)
            return ret;

        if ((ret = __mutex_alloc(env, MTX_REP_DIAG, 0, &rep->rep_mtx_diag)) != 0)
            return ret;

        if ((ret = __mutex_alloc(env, MTX_REP_EVENT, 0, &rep->rep_mtx_event)) != 0)
            return ret;

        if ((ret = __mutex_alloc(env, MTX_REP_START, 0, &rep->rep_mtx_repstart)) != 0)
            return ret;

        rep->rep_diag_off = 0;
        rep->rep_diag_index = 0;
        rep->rep_newmaster_event_gen = 0;
        rep->rep_notified_egen = 0;
        rep->rep_curinfo_off = INVALID_ROFF;
        rep->rep_lease_off = INVALID_ROFF;
        rep->rep_originfo_off = INVALID_ROFF;
        rep->rep_tally_off = INVALID_ROFF;
        rep->rep_v2tally_off = INVALID_ROFF;
        rep->rep_eid = db_rep->eid;
        rep->rep_version = DB_REPVERSION;

        SH_TAILQ_INIT(&rep->waiters);
        SH_TAILQ_INIT(&rep->free_waiters);

        rep->rep_config = db_rep->config;
        /*
         * In-memory replication files must be set before we open
         * the env, so we know if it is in memory here.
         */
        if (fld_isset(rep->rep_config, REP_C_INMEM))
            fld_clear(&(env->env_dbenv->verbose), DB_VERB_REP_SYSTEM);

        ret = __rep_gen_init(env, rep);
        if (ret != 0)
            return ret;
        ret = __rep_egen_init(env, rep);
        if (ret != 0)
            return ret;
        rep->rep_gbytes = db_rep->gbytes;
        rep->rep_bytes = db_rep->bytes;
        rep->rep_request_gap = db_rep->request_gap;
        rep->rep_max_gap = db_rep->max_gap;
        rep->rep_config_nsites = db_rep->config_nsites;
        rep->rep_elect_timeout = db_rep->elect_timeout;
        rep->rep_full_elect_timeout = db_rep->full_elect_timeout;
        rep->rep_lease_timeout = db_rep->lease_timeout;
        rep->rep_clock_skew = db_rep->clock_skew;
        rep->rep_clock_base = db_rep->clock_base;
        timespecclear(&rep->rep_lease_duration);
        timespecclear(&rep->rep_grant_expire);
        rep->rep_chkpt_delay = db_rep->chkpt_delay;
        rep->rep_priority = db_rep->my_priority;

        ret = __rep_lockout_archive(env, rep);
        if (ret != 0)
            return ret;

        /* Copy application type flags if set before env open. */
        if (f_isset(db_rep->flags, DBREP_APP_REPMGR))
            f_atomic_set(&rep->rep_flags, REP_F_APP_REPMGR);
        if (f_isset(db_rep->flags, DBREP_APP_BASEAPI))
            f_atomic_set(&rep->rep_flags, REP_F_APP_BASEAPI);

        /* Initialize encapsulating region. */
        renv->rep_off = R_OFFSET(infop, rep);
        (void)time(&renv->rep_timestamp);
        renv->op_timestamp = 0;
        f_clear(&renv->flags, DB_REGENV_REPLOCKED);

#ifdef HAVE_REPLICATION_THREADS
        ret = __repmgr_open(env, rep);
        if (ret != 0)
            return ret;
#endif
    } else {
        rep = R_ADDR(infop, renv->rep_off);
        /*
         * Prevent an application type mismatch between a process
         * and the environment it is trying to join.
         */
        if ((f_isset(db_rep->flags, DBREP_APP_REPMGR) && f_isset(rep->rep_flags, REP_F_APP_BASEAPI)) ||
            (f_isset(db_rep->flags, DBREP_APP_BASEAPI) && f_isset(rep->rep_flags, REP_F_APP_REPMGR))) {
            __db_errx(env, DB_STR("3535", "Application type mismatch for a replication "
                                          "process joining the environment"));
            return EINVAL;
        }
#ifdef HAVE_REPLICATION_THREADS
        ret = __repmgr_join(env, rep);
        if (ret != 0)
            return ret;
#endif
    }

    db_rep->region = rep;
    /*
     * Open the diagnostic message files for this env handle.  We do
     * this no matter if we created the environment or not.
     */
    if (fld_isset(rep->rep_config, REP_C_INMEM))
        goto out;
    for (i = 0; i < DBREP_DIAG_FILES; i++) {
        db_rep->diagfile[i] = NULL;
        (void)snprintf(fname, sizeof(fname), REP_DIAGNAME, i);
        if ((ret = __db_appname(env, DB_APP_NONE, fname, NULL, &p)) != 0)
            goto err;
        ret = __os_open(env, p, 0, DB_OSO_CREATE, DB_MODE_600, &db_rep->diagfile[i]);
        free(p);
        if (ret != 0)
            goto err;
    }

out:
    return 0;

err:
    (void)__rep_close_diagfiles(env);
    return ret;
}

/*
 *	Close any diag message files that are open.
 */
int __rep_close_diagfiles(struct __env *env)
{
    int i, ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;
    ret = t_ret = 0;

    for (i = 0; i < DBREP_DIAG_FILES; i++) {
        if (db_rep->diagfile[i] != NULL &&
            (t_ret = __os_closehandle(env, db_rep->diagfile[i])) != 0 && ret == 0)
            ret = t_ret;
        db_rep->diagfile[i] = NULL;
    }
    return ret;
}

/*
 *	Replication-specific refresh of the struct __env structure.
 */
int __rep_env_refresh(struct __env *env)
{
    struct __rep_waiter *waiter;
    int ret, t_ret;

    DB_REP *db_rep = env->env_rep_handle;
    REP *rep = db_rep->region;
    REGINFO *infop = env->env_reginfo;
    REGENV *renv = infop->primary;
    ret = 0;

    /*
     * If we are the last reference closing the env, clear our knowledge of
     * belonging to a group and that there is a valid handle where
     * rep_start had already been called.
     */
    if (renv->refcnt == 1) {
        f_atomic_clear(&rep->rep_flags, REP_F_GROUP_ESTD);
        f_atomic_clear(&rep->rep_flags, REP_F_START_CALLED);
    }

#ifdef HAVE_REPLICATION_THREADS
    ret = __repmgr_env_refresh(env);
#endif

    /*
     * If a private region, return the memory to the heap.  Not needed for
     * filesystem-backed or system shared memory regions, that memory isn't
     * owned by any particular process.
     */
    if (env_isset_flags(env, ENV_PRIVATE)) {
        if (rep != NULL) {
            if ((t_ret = __mutex_free(env, &rep->rep_mtx_region)) != 0 && ret == 0)
                ret = t_ret;
            if ((t_ret = __mutex_free(env, &rep->rep_mtx_clientdb)) != 0 && ret == 0)
                ret = t_ret;
            if ((t_ret = __mutex_free(env, &rep->rep_mtx_ckp)) != 0 && ret == 0)
                ret = t_ret;
            if ((t_ret = __mutex_free(env, &rep->rep_mtx_diag)) != 0 && ret == 0)
                ret = t_ret;
            if ((t_ret = __mutex_free(env, &rep->rep_mtx_event)) != 0 && ret == 0)
                ret = t_ret;
            if ((t_ret = __mutex_free(env, &rep->rep_mtx_repstart)) != 0 && ret == 0)
                ret = t_ret;

            /* Discard commit queue elements. */
            DB_ASSERT(env, SH_TAILQ_EMPTY(&rep->waiters));
            while ((waiter = SH_TAILQ_FIRST(&rep->free_waiters, __rep_waiter)) != NULL) {
                SH_TAILQ_REMOVE(&rep->free_waiters, waiter, links, __rep_waiter);
                __env_alloc_free(env->env_reginfo, waiter);
            }

            if (rep->rep_curinfo_off != INVALID_ROFF)
                __env_alloc_free(infop, R_ADDR(infop, rep->rep_curinfo_off));
            if (rep->rep_lease_off != INVALID_ROFF)
                __env_alloc_free(infop, R_ADDR(infop, rep->rep_lease_off));
            if (rep->rep_originfo_off != INVALID_ROFF)
                __env_alloc_free(infop, R_ADDR(infop, rep->rep_originfo_off));
            if (rep->rep_tally_off != INVALID_ROFF)
                __env_alloc_free(infop, R_ADDR(infop, rep->rep_tally_off));
            if (rep->rep_v2tally_off != INVALID_ROFF)
                __env_alloc_free(infop, R_ADDR(infop, rep->rep_v2tally_off));
        }

        if (renv->rep_off != INVALID_ROFF)
            __env_alloc_free(infop, R_ADDR(infop, renv->rep_off));
    }
    if ((t_ret = __rep_close_diagfiles(env)) != 0 && ret == 0)
        ret = t_ret;

    env->env_rep_handle->region = NULL;
    return ret;
}

/*
 *      Shut down all of replication.
 */
int __rep_env_close(struct __env *env)
{
    int ret, t_ret;

    ret = __rep_preclose(env);
    if ((t_ret = __rep_closefiles(env)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

/*
 *	If we are a client, shut down our client database and send
 * any outstanding bulk buffers.
 */
int __rep_preclose(struct __env *env)
{
    struct db *dbp;
    REP_BULK bulk;
    int ret, t_ret;

    ret = 0;

    DB_REP *db_rep = env->env_rep_handle;
    DB_LOG *dblp = env->env_lg_handle;

    /*
     * If we have a rep region, we can preclose.  Otherwise, return.
     * If we're on an error path from env open, we may not have
     * a region, even though we have a handle.
     */
    if (db_rep == NULL || db_rep->region == NULL)
        return ret;

    if ((dbp = db_rep->lsn_db) != NULL) {
        ret = __db_close(dbp, NULL, DB_NOSYNC);
        db_rep->lsn_db = NULL;
    }

    if ((db_rep->region->rep_mtx_clientdb) != MUTEX_INVALID && mutex_lock(env, db_rep->region->rep_mtx_clientdb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if (db_rep->rep_db != NULL) {
        if ((t_ret = __db_close(db_rep->rep_db, NULL, DB_NOSYNC)) != 0 && ret == 0)
            ret = t_ret;
        db_rep->rep_db = NULL;
    }
    /*
     * We could be called early in an env_open error path, so
     * only do this if we have a log region set up.
     */
    if (dblp == NULL)
        goto out;
    LOG *lp = dblp->reginfo.primary;
    /*
     * If we have something in the bulk buffer, send anything in it
     * if we are able to.
     */
    if (lp->bulk_off != 0 && db_rep->send != NULL) {
        memset(&bulk, 0, sizeof(bulk));
        bulk.addr = R_ADDR(&dblp->reginfo, lp->bulk_buf);
        bulk.offp = &lp->bulk_off;
        bulk.len = lp->bulk_len;
        bulk.type = REP_BULK_LOG;
        bulk.eid = DB_EID_BROADCAST;
        bulk.flagsp = &lp->bulk_flags;
        /*
         * Ignore send errors here.  This can be called on the
         * env->close path - make a best attempt to send.
         */
        (void)__rep_send_bulk(env, &bulk, 0);
    }
out:
    do { if ((db_rep->region->rep_mtx_clientdb) != MUTEX_INVALID && mutex_unlock(env, db_rep->region->rep_mtx_clientdb) != 0) return DB_RUNRECOVERY; } while (0);
    return ret;
}

/*
 *	If we were a client and are now a master, close all databases
 *	we've opened while applying messages as a client.  This can
 *	be called from __env_close and we need to check if the env,
 *	handles and regions are set up, or not.
 */
int __rep_closefiles(struct __env *env)
{

    int ret = 0;

    DB_REP *db_rep = env->env_rep_handle;
    DB_LOG *dblp = env->env_lg_handle;

    if (db_rep == NULL || db_rep->region == NULL)
        return ret;
    if (dblp == NULL)
        return ret;
    ret = __dbreg_close_files(env, 0);
    if (ret == 0)
        f_clear(&db_rep->flags, DBREP_OPENFILES);

    return ret;
}

/*
 *	Initialize the value of egen in the region.  Called only from
 *	__rep_region_init, which is guaranteed to be single-threaded
 *	as we create the rep region.  We set the rep->egen field which
 *	is normally protected by db_rep->region->mutex.
 */
static int __rep_egen_init(struct __env *env, REP *rep)
{
    DB_FH *fhp;
    int ret;
    size_t cnt;
    char *p;

    if ((ret = __db_appname(env, DB_APP_META, REP_EGENNAME, NULL, &p)) != 0)
        return ret;
    /*
     * If the file doesn't exist, create it now and initialize with 1.
     */
    if (__os_exists(env, p, NULL) != 0) {
        rep->rep_egen = rep->rep_gen + 1;
        ret = __rep_write_egen(env, rep, rep->rep_egen);
        if (ret != 0)
            goto err;
    } else {
        /*
         * File exists, open it and read in our egen.
         */
        if ((ret = __os_open(env, p, 0, DB_OSO_RDONLY, DB_MODE_600, &fhp)) != 0)
            goto err;
        if ((ret = __os_read(env, fhp, &rep->rep_egen, sizeof(uint32_t), &cnt)) != 0 ||
            cnt != sizeof(uint32_t))
            goto err1;
        RPRINT(env, (env, DB_VERB_REP_MISC, "Read in egen %lu", (unsigned long)rep->rep_egen));
err1:
        (void)__os_closehandle(env, fhp);
    }
err:
    free(p);
    return ret;
}

/*
 *	Write out the egen into the env file.
 *
 *
 * Caller relies on us not dropping the REP_SYSTEM_LOCK.
 */
int __rep_write_egen(struct __env *env, REP *rep, uint32_t egen)
{
    DB_FH *fhp;
    int ret;
    size_t cnt;
    char *p;

    /*
     * If running in-memory replication, return without any file
     * operations.
     */
    if (fld_isset(rep->rep_config, REP_C_INMEM)) {
        return 0;
    }

    if ((ret = __db_appname(env, DB_APP_META, REP_EGENNAME, NULL, &p)) != 0)
        return ret;
    if ((ret = __os_open(env, p, 0, DB_OSO_CREATE | DB_OSO_TRUNC, DB_MODE_600, &fhp)) == 0) {
        if ((ret = __os_write(env, fhp, &egen, sizeof(uint32_t), &cnt)) != 0 ||
            ((ret = __os_fsync(env, fhp)) != 0))
            __db_err(env, ret, "%s", p);
        (void)__os_closehandle(env, fhp);
    }
    free(p);
    return ret;
}

/*
 *	Initialize the value of gen in the region.  Called only from
 *	__rep_region_init, which is guaranteed to be single-threaded
 *	as we create the rep region.  We set the rep->gen field which
 *	is normally protected by db_rep->region->mutex.
 */
static int __rep_gen_init(struct __env *env, REP *rep)
{
    DB_FH *fhp;
    int ret;
    size_t cnt;
    char *p;

    if ((ret = __db_appname(env, DB_APP_META, REP_GENNAME, NULL, &p)) != 0)
        return ret;

    if (__os_exists(env, p, NULL) != 0) {
        /*
         * File doesn't exist, create it now and initialize with 0.
         */
        SET_GEN(0);
        ret = __rep_write_gen(env, rep, rep->rep_gen);
        if (ret != 0)
            goto err;
    } else {
        /*
         * File exists, open it and read in our gen.
         */
        if ((ret = __os_open(env, p, 0, DB_OSO_RDONLY, DB_MODE_600, &fhp)) != 0)
            goto err;
        uint32_t gen;
        ret = __os_read(env, fhp, &gen, sizeof(gen), &cnt);
        if (ret != 0)
            goto err1;
        if (cnt != sizeof(gen)) {
            ret = EIO;
            goto err1;
        }
        SET_GEN(gen);
        RPRINT(env, (env, DB_VERB_REP_MISC, "Read in gen %lu", (unsigned long)gen));
err1:
        (void)__os_closehandle(env, fhp);
    }
err:
    free(p);
    return ret;
}

/*
 *	Write out the gen into the env file.
 */
int __rep_write_gen(struct __env *env, REP *rep, uint32_t gen)
{
    DB_FH *fhp;
    int ret;
    size_t cnt;
    char *p;

    /*
     * If running in-memory replication, return without any file
     * operations.
     */
    if (fld_isset(rep->rep_config, REP_C_INMEM)) {
        return 0;
    }

    if ((ret = __db_appname(env, DB_APP_META, REP_GENNAME, NULL, &p)) != 0)
        return ret;
    if ((ret = __os_open(env, p, 0, DB_OSO_CREATE | DB_OSO_TRUNC, DB_MODE_600, &fhp)) == 0) {
        if ((ret = __os_write(env, fhp, &gen, sizeof(uint32_t), &cnt)) != 0 ||
            ((ret = __os_fsync(env, fhp)) != 0))
            __db_err(env, ret, "%s", p);
        (void)__os_closehandle(env, fhp);
    }
    free(p);
    return ret;
}
