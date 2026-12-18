/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Initialize crypto.
 *
 *
 * !!!
 * We don't put this stub file in the crypto/ directory of the distribution
 * because that entire directory is removed for non-crypto distributions.
 */
int __crypto_region_init(env)
ENV *env;
{
    REGENV *renv;
    REGINFO *infop;
    int ret;

    infop = env->reginfo;
    renv = infop->primary;
    if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_lock(env, renv->mtx_regenv, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    ret = !(renv->cipher_off == INVALID_ROFF);
    if ((renv->mtx_regenv) != MUTEX_INVALID && mutex_unlock(env, renv->mtx_regenv) != 0)
        return DB_RUNRECOVERY;

    if (ret == 0)
        return 0;

    __db_errx(env,
              DB_STR("0040",
                     "Encrypted environment: library build did not include cryptography support"));
    return DB_OPNOTSUP;
}
