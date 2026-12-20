#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include <inttypes.h>
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_seq_record.h"
#include "dbinc/db_sequence.h"
#include "dbinc/db_stat_print.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc_auto/sequence_ext.h"

#ifdef HAVE_STATISTICS
static int __seq_print_all(struct db_sequence *, uint32_t);
static int __seq_print_stats(struct db_sequence *, uint32_t);

/*
 *	Get statistics from the sequence.
 */
int __seq_stat(struct db_sequence *seq, struct db_sequence_stat **spp, uint32_t flags)
{
    struct db_dbt data;
    struct db_sequence_stat *sp;
    struct db_seq_record record;
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct db *dbp = seq->seq_dbp;
    ENV *env = dbp->env;

    if (!db_sequence_is_open(seq))
        return __db_mi_open(seq->seq_dbp->env, "DB_SEQUENCE->stat", 0);

    switch (flags) {
    case DB_STAT_CLEAR:
    case DB_STAT_ALL:
    case 0:
        break;
    default:
        return (__db_ferr(env, "DB_SEQUENCE->stat", 0));
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, 0)) != 0) {
        handle_check = 0;
        goto err;
    }

    /* Allocate and clear the structure. */
    ret = __os_umalloc(env, sizeof(*sp), &sp);
    if (ret != 0)
        goto err;
    memset(sp, 0, sizeof(*sp));

    if (seq->mtx_seq != MUTEX_INVALID) {
        __mutex_set_wait_info(env, seq->mtx_seq, &sp->st_wait, &sp->st_nowait);

        if (flags_isset(flags, DB_STAT_CLEAR))
            __mutex_clear(env, seq->mtx_seq);
    }
    memset(&data, 0, sizeof(data));
    data.data = &record;
    data.ulen = sizeof(record);
    data.flags = DB_DBT_USERMEM;
retry:
    if ((ret = __db_get(dbp, ip, NULL, &seq->seq_key, &data, 0)) != 0) {
        if (ret == DB_BUFFER_SMALL && data.size > sizeof(seq->seq_record)) {
            ret = __os_malloc(env, data.size, &data.data);
            if (ret != 0)
                goto err;
            data.ulen = data.size;
            goto retry;
        }
        goto err;
    }

    if (data.data != &record)
        memcpy(&record, data.data, sizeof(record));
    sp->st_current = record.seq_value;
    sp->st_value = seq->seq_record.seq_value;
    sp->st_last_value = seq->seq_last_value;
    sp->st_min = seq->seq_record.seq_min;
    sp->st_max = seq->seq_record.seq_max;
    sp->st_cache_size = seq->seq_cache_size;
    sp->st_flags = seq->seq_record.flags;

    *spp = sp;
    if (data.data != &record)
        free(data.data);

    /* Release replication block. */
err:
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;
    env_leave(env, ip);
    return ret;
}

/*
 *	Print statistics from the sequence.
 */
int __seq_stat_print(struct db_sequence *seq, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int handle_check, ret, t_ret;

    struct db *dbp = seq->seq_dbp;
    ENV *env = dbp->env;

    if (!db_sequence_is_open(seq))
        return __db_mi_open(seq->seq_dbp->env, "DB_SEQUENCE->stat_print", 0);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /* Check for replication block. */
    handle_check = IS_ENV_REPLICATED(env);
    if (handle_check && (ret = __db_rep_enter(dbp, 1, 0, 0)) != 0) {
        handle_check = 0;
        goto err;
    }

    ret = __seq_print_stats(seq, flags);
    if (ret != 0)
        goto err;

    if (flags_isset(flags, DB_STAT_ALL) && (ret = __seq_print_all(seq, flags)) != 0)
        goto err;

    /* Release replication block. */
err:
    if (handle_check && (t_ret = __env_db_rep_exit(env)) != 0 && ret == 0)
        ret = t_ret;

    env_leave(env, ip);
    return ret;
}

static const FN __db_seq_flags_fn[] = {{DB_SEQ_DEC, "decrement"},
                                       {DB_SEQ_INC, "increment"},
                                       {DB_SEQ_RANGE_SET, "range set (internal)"},
                                       {DB_SEQ_WRAP, "wraparound at end"},
                                       {0, NULL}};

/*
 *	Return the __db_seq_flags_fn array.
 */
const FN *__db_get_seq_flags_fn(void)
{
    return __db_seq_flags_fn;
}

/*
 *	Display sequence stat structure.
 */
static int __seq_print_stats(struct db_sequence *seq, uint32_t flags)
{
    struct db_sequence_stat *sp;
    int ret;

    ENV *env = seq->seq_dbp->env;

    ret = __seq_stat(seq, &sp, flags);
    if (ret != 0)
        return ret;
    __db_dl_pct(env, "The number of sequence locks that required waiting", (unsigned long)sp->st_wait,
                DB_PCT(sp->st_wait, sp->st_wait + sp->st_nowait), NULL);
    stat_print_int64(env, "The current sequence value", (int64_t)sp->st_current);
    stat_print_int64(env, "The cached sequence value", (int64_t)sp->st_value);
    stat_print_int64(env, "The last cached sequence value", (int64_t)sp->st_last_value);
    stat_print_int64(env, "The minimum sequence value", (int64_t)sp->st_min);
    stat_print_int64(env, "The maximum sequence value", (int64_t)sp->st_max);
    stat_print_ulong(env, "The cache size", (unsigned long)sp->st_cache_size);
    __db_prflags(env, NULL, sp->st_flags, __db_seq_flags_fn, NULL, "\tSequence flags");
    free(sp);
    return 0;
}

/*
 *	Display sequence debugging information - none for now.
 *	(The name seems a bit strange, no?)
 */
static int __seq_print_all(struct db_sequence *seq __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return 0;
}

#else  /* !HAVE_STATISTICS */

int __seq_stat( struct db_sequence *seq, struct db_sequence_stat **statp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(seq->seq_dbp->env));
}

int __seq_stat_print( struct db_sequence *seq, uint32_t flags __attribute__((unused)))
{

    return (__db_stat_not_built(seq->seq_dbp->env));
}

/*
 *	Return the __db_seq_flags_fn array.
 */
const FN *__db_get_seq_flags_fn(void)
{
    static const FN __db_seq_flags_fn[] = {{0, NULL}};

    /*
     * !!!
     * The Tcl API uses this interface, stub it off.
     */
    return __db_seq_flags_fn;
}
#endif /* !HAVE_STATISTICS */
