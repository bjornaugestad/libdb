#include "dbinc/db_dbt.h"
#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_lockreq.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/lock.h"

/*
 * If the library wasn't compiled with locking support, various routines
 * aren't available.  Stub them here, returning an appropriate error.
 */

/*
 *	Error when a Berkeley struct db build doesn't include the locking subsystem.
 */
static int __db_nolocking(env)
ENV *env;
{
    __db_errx(env, DB_STR("2054", "library build did not include support for locking"));
    return DB_OPNOTSUP;
}

int __lock_env_create(dbenv)
DB_ENV *dbenv;
{
    return 0;
}

void __lock_env_destroy(dbenv) DB_ENV *dbenv;
{
}

int __lock_get_lk_conflicts(dbenv, lk_conflictsp, lk_modesp)
DB_ENV *dbenv;
const uint8_t **lk_conflictsp;
int *lk_modesp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_detect(dbenv, lk_detectp)
DB_ENV *dbenv;
uint32_t *lk_detectp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_init_lockers(dbenv, lk_initp)
DB_ENV *dbenv;
uint32_t *lk_initp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_init_locks(dbenv, lk_initp)
DB_ENV *dbenv;
uint32_t *lk_initp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_init_objects(dbenv, lk_initp)
DB_ENV *dbenv;
uint32_t *lk_initp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_max_lockers(dbenv, lk_maxp)
DB_ENV *dbenv;
uint32_t *lk_maxp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_max_locks(dbenv, lk_maxp)
DB_ENV *dbenv;
uint32_t *lk_maxp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_max_objects(dbenv, lk_maxp)
DB_ENV *dbenv;
uint32_t *lk_maxp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_partitions(dbenv, lk_maxp)
DB_ENV *dbenv;
uint32_t *lk_maxp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_tablesize(dbenv, lk_tablesizep)
DB_ENV *dbenv;
uint32_t *lk_tablesizep;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_tablesize(dbenv, lk_tablesize)
DB_ENV *dbenv;
uint32_t lk_tablesize;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_lk_priority(dbenv, lockid, priorityp)
DB_ENV *dbenv;
uint32_t lockid, *priorityp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_priority(dbenv, lockid, priority)
DB_ENV *dbenv;
uint32_t lockid, priority;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_env_timeout(dbenv, timeoutp, flag)
DB_ENV *dbenv;
db_timeout_t *timeoutp;
uint32_t flag;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_detect_pp(dbenv, flags, atype, abortp)
DB_ENV *dbenv;
uint32_t flags, atype;
int *abortp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_get_pp(dbenv, locker, flags, obj, lock_mode, lock)
DB_ENV *dbenv;
uint32_t locker, flags;
struct db_dbt *obj;
db_lockmode_t lock_mode;
struct db_lock *lock;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_id_pp(dbenv, idp)
DB_ENV *dbenv;
uint32_t *idp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_id_free_pp(dbenv, id)
DB_ENV *dbenv;
uint32_t id;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_put_pp(dbenv, lock)
DB_ENV *dbenv;
struct db_lock *lock;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_stat_pp(dbenv, statp, flags)
DB_ENV *dbenv;
struct db_lock_stat **statp;
uint32_t flags;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_stat_print_pp(dbenv, flags)
DB_ENV *dbenv;
uint32_t flags;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_vec_pp(dbenv, locker, flags, list, nlist, elistp)
DB_ENV *dbenv;
uint32_t locker, flags;
int nlist;
struct db_lockreq *list, **elistp;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_conflicts(dbenv, lk_conflicts, lk_modes)
DB_ENV *dbenv;
uint8_t *lk_conflicts;
int lk_modes;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_detect(dbenv, lk_detect)
DB_ENV *dbenv;
uint32_t lk_detect;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_max_locks(dbenv, lk_max)
DB_ENV *dbenv;
uint32_t lk_max;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_max_lockers(dbenv, lk_max)
DB_ENV *dbenv;
uint32_t lk_max;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_max_objects(dbenv, lk_max)
DB_ENV *dbenv;
uint32_t lk_max;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_lk_partitions(dbenv, lk_max)
DB_ENV *dbenv;
uint32_t lk_max;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_set_env_timeout(dbenv, timeout, flags)
DB_ENV *dbenv;
db_timeout_t timeout;
uint32_t flags;
{
    return (__db_nolocking(dbenv->env));
}

int __lock_open(env)
ENV *env;
{
    return (__db_nolocking(env));
}

uint32_t __lock_region_mutex_count(env)
ENV *env;
{
    return (__db_nolocking(env));
}

uint32_t __lock_region_mutex_max(env)
ENV *env;
{
    return (__db_nolocking(env));
}

size_t __lock_region_max(env)
ENV *env;
{
    return 0;
}

size_t __lock_region_size(env, other_alloc)
ENV *env;
size_t other_alloc;
{
    return 0;
}

int __lock_id_free(env, sh_locker)
ENV *env;
DB_LOCKER *sh_locker;
{
    return 0;
}

int __lock_env_refresh(env)
ENV *env;
{
    return 0;
}

int __lock_stat_print(env, flags)
ENV *env;
uint32_t flags;
{
    return 0;
}

int __lock_put(env, lock)
ENV *env;
struct db_lock *lock;
{
    return 0;
}

int __lock_vec(env, sh_locker, flags, list, nlist, elistp)
ENV *env;
DB_LOCKER *sh_locker;
uint32_t flags;
int nlist;
struct db_lockreq *list, **elistp;
{
    return 0;
}

int __lock_get(env, locker, flags, obj, lock_mode, lock)
ENV *env;
DB_LOCKER *locker;
uint32_t flags;
const struct db_dbt *obj;
db_lockmode_t lock_mode;
struct db_lock *lock;
{
    return 0;
}

int __lock_id(env, idp, lkp)
ENV *env;
uint32_t *idp;
DB_LOCKER **lkp;
{
    return 0;
}

int __lock_inherit_timeout(env, parent, locker)
ENV *env;
DB_LOCKER *parent, *locker;
{
    return 0;
}

int __lock_set_timeout(env, locker, timeout, op)
ENV *env;
DB_LOCKER *locker;
db_timeout_t timeout;
uint32_t op;
{
    return 0;
}

int __lock_addfamilylocker(env, pid, id, is_family)
ENV *env;
uint32_t pid, id, is_family;
{
    return 0;
}

int __lock_sireap_lockers(env)
ENV *env;
{
    return 0;
}

int __lock_sicleanup(env)
ENV *env;
{
    return 0;
}

int __lock_sicommit(env, sh_locker, is_commit)
ENV *env;
DB_LOCKER *sh_locker;
int is_commit;
{
    return 0;
}

int __lock_freelocker(lt, sh_locker)
DB_LOCKTAB *lt;
DB_LOCKER *sh_locker;
{
    return 0;
}

int __lock_familyremove(lt, sh_locker)
DB_LOCKTAB *lt;
DB_LOCKER *sh_locker;
{
    return 0;
}

int __lock_downgrade(env, lock, new_mode, flags)
ENV *env;
struct db_lock *lock;
db_lockmode_t new_mode;
uint32_t flags;
{
    return 0;
}

int __lock_locker_same_family(env, locker1, locker2, retp)
ENV *env;
DB_LOCKER *locker1;
DB_LOCKER *locker2;
int *retp;
{

    *retp = 1;
    return 0;
}

void __lock_set_thread_id(lref, pid, tid) void *lref;
pid_t pid;
db_threadid_t tid;
{
}

int __lock_failchk(env)
ENV *env;
{
    return 0;
}

int __lock_get_list(env, locker, flags, lock_mode, list)
ENV *env;
DB_LOCKER *locker;
uint32_t flags;
db_lockmode_t lock_mode;
struct db_dbt *list;
{
    return 0;
}

void __lock_list_print(env, mbp, list) ENV *env;
struct db_msgbuf *mbp;
struct db_dbt *list;
{
}

int __lock_getlocker(lt, locker, create, retp)
DB_LOCKTAB *lt;
uint32_t locker;
int create;
DB_LOCKER **retp;
{
    return (__db_nolocking(lt->env));
}

int __lock_id_set(env, cur_id, max_id)
ENV *env;
uint32_t cur_id, max_id;
{
    return 0;
}

int __lock_wakeup(env, obj)
ENV *env;
const struct db_dbt *obj;
{
    return (__db_nolocking(env));
}

int __lock_change(env, old_lock, new_lock)
ENV *env;
struct db_lock *old_lock, *new_lock;
{
}
