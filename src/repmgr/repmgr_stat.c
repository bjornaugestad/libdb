#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_repmgr_site.h"
#include "dbinc/db_env.h"
#include "dbinc/db_msgbuf.h"

#ifdef HAVE_STATISTICS
static int __repmgr_print_all(struct __env *, uint32_t);
static int __repmgr_print_sites(struct __env *);
static int __repmgr_print_stats(struct __env *, uint32_t);
static int __repmgr_stat(struct __env *, struct db_repmgr_stat **, uint32_t);

/*
 *	DB_ENV->repmgr_stat pre/post processing.
 */
int __repmgr_stat_pp(DB_ENV *dbenv, struct db_repmgr_stat **statp, uint32_t flags)
{
    int ret;

    struct __env *env = dbenv->env;

    if (!env_rep_on(env))
        return __env_not_config(env, "DB_ENV->repmgr_stat", DB_INIT_REP);

    if ((ret = __db_fchk(env, "DB_ENV->repmgr_stat", flags, DB_STAT_CLEAR)) != 0)
        return ret;

    return (__repmgr_stat(env, statp, flags));
}

/*
 *	struct __env->repmgr_stat.
 */
static int __repmgr_stat(struct __env *env, struct db_repmgr_stat **statp, uint32_t flags)
{
    uintmax_t tmp;

    DB_REP *db_rep = env->env_rep_handle;
    struct db_repmgr_stat *stats = &db_rep->region->mstat;

    *statp = NULL;

    /* Allocate a stat struct to return to the user. */
    struct db_repmgr_stat *copy = malloc(sizeof(struct db_repmgr_stat));
    int ret = copy == NULL ? ENOMEM : 0;
    if (ret != 0)
        return ret;

    memcpy(copy, stats, sizeof(*stats));
    if (flags_isset(flags, DB_STAT_CLEAR)) {
        tmp = stats->st_max_elect_threads;
        memset(stats, 0, sizeof(struct db_repmgr_stat));
        stats->st_max_elect_threads = tmp;
    }

    *statp = copy;
    return 0;
}

/*
 *	DB_ENV->repmgr_stat_print pre/post processing.
 */
int __repmgr_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    int ret;

    struct __env *env = dbenv->env;

    if (!env_rep_on(env))
        return __env_not_config(env, "DB_ENV->repmgr_stat_print", DB_INIT_REP);

    if ((ret = __db_fchk(env, "DB_ENV->repmgr_stat_print", flags, DB_STAT_ALL | DB_STAT_CLEAR)) !=
        0)
        return ret;

    return (__repmgr_stat_print(env, flags));
}

int __repmgr_stat_print(struct __env *env, uint32_t flags)
{
    int ret;

    uint32_t orig_flags = flags;
    flags_clear(&flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM);
    if (flags == 0 || flags_isset(flags, DB_STAT_ALL)) {
        ret = __repmgr_print_stats(env, orig_flags);
        if (ret == 0)
            ret = __repmgr_print_sites(env);
        if (flags == 0 || ret != 0)
            return ret;
    }

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __repmgr_print_all(env, orig_flags)) != 0)
        return ret;

    return 0;
}

static int __repmgr_print_stats(struct __env *env, uint32_t flags)
{
    struct db_repmgr_stat *sp;
    int ret;

    ret = __repmgr_stat(env, &sp, flags);
    if (ret != 0)
        return ret;

    __db_dl(env, "Number of PERM messages not acknowledged", (unsigned long)sp->st_perm_failed);
    __db_dl(env, "Number of messages queued due to network delay", (unsigned long)sp->st_msgs_queued);
    __db_dl(env, "Number of messages discarded due to queue length", (unsigned long)sp->st_msgs_dropped);
    __db_dl(env, "Number of existing connections dropped", (unsigned long)sp->st_connection_drop);
    __db_dl(env, "Number of failed new connection attempts", (unsigned long)sp->st_connect_fail);
    __db_dl(env, "Number of currently active election threads", (unsigned long)sp->st_elect_threads);
    __db_dl(env, "Election threads for which space is reserved", (unsigned long)sp->st_max_elect_threads);

    free(sp);

    return 0;
}

static int __repmgr_print_sites(struct __env *env)
{
    struct db_repmgr_site *list;
    struct db_msgbuf mb;
    unsigned int count, i;
    int ret;

    ret = __repmgr_site_list(env->env_dbenv, &count, &list);
    if (ret != 0)
        return ret;

    if (count == 0)
        return 0;

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "DB_REPMGR site information:");

    db_msgbuf_init(&mb);
    for (i = 0; i < count; ++i) {
        __db_msgadd(env, &mb, "%s (eid: %d, port: %u", list[i].host, list[i].eid, list[i].port);
        if (list[i].status != 0)
            __db_msgadd(env, &mb, ", %sconnected",
                        list[i].status == DB_REPMGR_CONNECTED ? "" : "dis");
        __db_msgadd(env, &mb, ", %speer", f_isset((&list[i])->flags, DB_REPMGR_ISPEER) ? "" : "non-");
        __db_msgadd(env, &mb, ")");
        db_msgbuf_flush(env, &mb);
    }

    free(list);

    return 0;
}

/*
 *	Display debugging replication manager statistics.
 */
static int __repmgr_print_all(struct __env *env __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return 0;
}

#else /* !HAVE_STATISTICS */

int __repmgr_stat_pp(DB_ENV *dbenv, struct db_repmgr_stat **statp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}

int __repmgr_stat_print_pp(DB_ENV *dbenv, uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}
#endif

int __repmgr_site_list(DB_ENV *dbenv, unsigned int *countp, struct db_repmgr_site **listp)
{
    REP *rep;
    DB_THREAD_INFO *ip;
    REPMGR_SITE *site;
    size_t array_size, total_size;
    int eid, locked, ret;
    unsigned int count, i;

    struct __env *env = dbenv->env;
    DB_REP *db_rep = env->env_rep_handle;
    ret = 0;

    if (env_open_called(env) && db_rep->region == NULL)
        return __env_not_config(env, "DB_ENV->repmgr_site_list", DB_INIT_REP);

    if (env_rep_on(env)) {
        rep = db_rep->region;
        LOCK_MUTEX(db_rep->mutex);
        locked = TRUE;

        int enter_ret = env_enter(env, &ip);
        if (enter_ret != 0)
            return enter_ret;
        if (rep->rep_siteinfo_seq > db_rep->siteinfo_seq)
            ret = __repmgr_sync_siteaddr(env);
        env_leave(env, ip);
        if (ret != 0)
            goto err;
    } else {
        rep = NULL;
        locked = FALSE;
    }

    /* Initialize for empty list or error return. */
    *countp = 0;
    *listp = NULL;

    /*
     * First, add up how much memory we need for the host names, excluding
     * the local site.
     */
    for (i = 0, count = 0, total_size = 0; i < db_rep->site_cnt; i++) {
        site = &db_rep->sites[i];

        if ((int)i == db_rep->self_eid || site->membership == 0)
            continue;

        /* Make room for the NUL terminating byte. */
        total_size += strlen(site->net_addr.host) + 1;
        count++;
    }
    if (count == 0)
        goto err;
    array_size = sizeof(struct db_repmgr_site) * count;
    total_size += array_size;

    struct db_repmgr_site *status = malloc(total_size);
    ret = status == NULL ? ENOMEM : 0;
    if (ret != 0)
        goto err;

    /*
     * Put the storage for the host names after the array of structs.  This
     * way, the caller can free the whole thing in one single operation.
     */
    char *name = (char *)((uint8_t *)status + array_size);
    for (eid = 0, i = 0; eid < (int)db_rep->site_cnt; eid++) {
        site = &db_rep->sites[eid];
        if (eid == db_rep->self_eid || site->membership == 0)
            continue;

        /* If we don't have rep, we can't really know EID yet. */
        status[i].eid = rep ? eid : DB_EID_INVALID;

        status[i].host = name;
        (void)strcpy(name, site->net_addr.host);
        name += strlen(name) + 1;

        status[i].port = site->net_addr.port;

        status[i].flags = 0;

        if (fld_isset(site->config, DB_REPMGR_PEER))
            f_set(&(&status[i])->flags, DB_REPMGR_ISPEER);

        /*
         * If we haven't started a communications thread, connection
         * status is kind of meaningless.  This distinction is useful
         * for calls from the db_stat utility: it could be useful for
         * db_stat to display known sites with EID; but would be
         * confusing for it to display "disconnected" if another process
         * does indeed have a connection established (db_stat can't know
         * that).
         */
        if (db_rep->selector == NULL)
            status[i].status = 0;
        else if (site->state != SITE_CONNECTED)
            status[i].status = DB_REPMGR_DISCONNECTED;
        else if ((site->ref.conn.in != NULL && IS_READY_STATE(site->ref.conn.in->state)) ||
                 (site->ref.conn.out != NULL && IS_READY_STATE(site->ref.conn.out->state)))
            status[i].status = DB_REPMGR_CONNECTED;
        else
            status[i].status = DB_REPMGR_DISCONNECTED;

        i++;
    }

    *countp = count;
    *listp = status;

err:
    if (locked)
        UNLOCK_MUTEX(db_rep->mutex);
    return ret;
}
