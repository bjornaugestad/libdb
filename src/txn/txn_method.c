#include <stdint.h>
#include <time.h>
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
#include "dbinc/txn.h"

/*
 *	Transaction specific initialization of the DB_ENV structure.
 */
int __txn_env_create(DB_ENV *dbenv)
{
    /*
     * !!!
     * Our caller has not yet had the opportunity to reset the panic
     * state or turn off mutex locking, and so we can neither check
     * the panic state or acquire a mutex in the DB_ENV create path.
     */
    dbenv->tx_max = 0;

    return 0;
}

/*
 *	Transaction specific destruction of the DB_ENV structure.
 */
void __txn_env_destroy(DB_ENV *dbenv __attribute__((unused)))
{
}

int __txn_get_tx_max(DB_ENV *dbenv, uint32_t *tx_maxp)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env) && !env_txn_on(env))
        return __env_not_config(env, "DB_ENV->get_tx_max", DB_INIT_TXN);

    if (env_txn_on(env)) {
        /* Cannot be set after open, no lock required to read. */
        *tx_maxp = ((DB_TXNREGION *)env->env_tx_handle->reginfo.primary)->maxtxns;
    } else
        *tx_maxp = dbenv->tx_max;
    return 0;
}

/*
 *	DB_ENV->set_tx_max.
 */
int __txn_set_tx_max(DB_ENV *dbenv, uint32_t tx_max)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_tx_max", 1);

    dbenv->tx_max = tx_max;
    return 0;
}

int __txn_get_tx_timestamp(DB_ENV *dbenv, time_t *timestamp)
{
    *timestamp = dbenv->tx_timestamp;
    return 0;
}

/*
 *	Set the transaction recovery timestamp.
 */
int __txn_set_tx_timestamp(DB_ENV *dbenv, time_t *timestamp)
{

    struct __env *env = dbenv->env;

    if (env_open_called(env))
        return __db_mi_open(env, "DB_ENV->set_tx_timestamp", 1);

    dbenv->tx_timestamp = *timestamp;
    return 0;
}
