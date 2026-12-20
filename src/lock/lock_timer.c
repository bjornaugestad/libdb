#include <errno.h>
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
#include "dbinc/lock.h"

/*
 *	Set timeout values in shared memory.
 *
 * This is called from the transaction system.  We either set the time that
 * this transaction expires or the amount of time a lock for this transaction
 * is permitted to wait.
 */
int __lock_set_timeout(struct __env *env, DB_LOCKER *locker, db_timeout_t timeout, uint32_t op)
{

    if (locker == NULL)
        return 0;
    LOCK_REGION_LOCK(env);
    int ret = __lock_set_timeout_internal(env, locker, timeout, op);
    LOCK_REGION_UNLOCK(env);
    return ret;
}

/*
 *		-- set timeout values in shared memory.
 *
 * This is the internal version called from the lock system.  We either set
 * the time that this transaction expires or the amount of time that a lock
 * for this transaction is permitted to wait.
 */
int __lock_set_timeout_internal(struct __env *env, DB_LOCKER *sh_locker, db_timeout_t timeout, uint32_t op)
{
    DB_LOCKREGION *region = env->env_lk_handle->reginfo.primary;

    if (op == DB_SET_TXN_TIMEOUT) {
        if (timeout == 0)
            timespecclear(&sh_locker->tx_expire);
        else
            __clock_set_expires(env, &sh_locker->tx_expire, timeout);
    } else if (op == DB_SET_LOCK_TIMEOUT) {
        sh_locker->lk_timeout = timeout;
        f_set(&sh_locker->flags, DB_LOCKER_TIMEOUT);
    } else if (op == DB_SET_TXN_NOW) {
        timespecclear(&sh_locker->tx_expire);
        __clock_set_expires(env, &sh_locker->tx_expire, 0);
        sh_locker->lk_expire = sh_locker->tx_expire;
        if (!timespecisset(&region->next_timeout) ||
            timespec_cmp(&region->next_timeout, &sh_locker->lk_expire) > 0)
            region->next_timeout = sh_locker->lk_expire;
    } else
        return EINVAL;

    return 0;
}

/*
 *		-- inherit timeout values from parent locker.
 * This is called from the transaction system.  This will
 * return EINVAL if the parent does not exist or did not
 * have a current txn timeout set.
 */
int __lock_inherit_timeout(struct __env *env, DB_LOCKER *parent, DB_LOCKER *locker)
{

    int ret = 0;
    LOCK_REGION_LOCK(env);

    /*
     * If the parent is not there yet, that's ok.  If it
     * does not have any timouts set, then avoid creating
     * the child locker at this point.
     */
    if (parent == NULL ||
        (timespecisset(&parent->tx_expire) && !f_isset(parent->flags, DB_LOCKER_TIMEOUT))) {
        ret = EINVAL;
        goto err;
    }

    locker->tx_expire = parent->tx_expire;

    if (f_isset(parent->flags, DB_LOCKER_TIMEOUT)) {
        locker->lk_timeout = parent->lk_timeout;
        f_set(&locker->flags, DB_LOCKER_TIMEOUT);
        if (!timespecisset(&parent->tx_expire))
            ret = EINVAL;
    }

err:
    LOCK_REGION_UNLOCK(env);
    return ret;
}
