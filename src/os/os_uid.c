/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2001, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Return a unique 32-bit value.
 */
void __os_unique_id(ENV *env, uint32_t *idp)
{
    DB_ENV *dbenv;
    struct timespec v;
    pid_t pid;
    uint32_t id;

    *idp = 0;

    dbenv = env == NULL ? NULL : env->env_dbenv;

    /*
     * Our randomized value is comprised of our process ID, the current
     * time of day and a stack address, all XOR'd together.
     */
    __os_id(dbenv, &pid, NULL);
    __os_gettime(env, &v, CLOCK_MONOTONIC);

    id = (uint32_t)pid ^ (uint32_t)v.tv_sec ^ (uint32_t)v.tv_nsec ^ P_TO_UINT32(&pid);

    /*
     * We could try and find a reasonable random-number generator, but
     * that's not all that easy to do.  Seed and use srand()/rand(), if
     * we can find them.
     */
    if (DB_GLOBAL(gl_uid_init) == 0) {
        DB_GLOBAL(gl_uid_init) = 1;
        srand((u_int)id);
    }
    id ^= (u_int)rand();

    *idp = id;
}
