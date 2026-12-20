#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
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

/*
 *	Return a unique 32-bit value.
 */
void __os_unique_id(struct __env *env, uint32_t *idp)
{
    struct timespec v;
    pid_t pid;

    *idp = 0;

    DB_ENV *dbenv = env == NULL ? NULL : env->env_dbenv;

    /*
     * Our randomized value is comprised of our process ID, the current
     * time of day and a stack address, all XOR'd together.
     */
    __os_id(dbenv, &pid, NULL);
    __os_gettime(env, &v, CLOCK_MONOTONIC);

    uint32_t id = (uint32_t)pid ^ (uint32_t)v.tv_sec ^ (uint32_t)v.tv_nsec ^ P_TO_UINT32(&pid);

    /*
     * We could try and find a reasonable random-number generator, but
     * that's not all that easy to do.  Seed and use srand()/rand(), if
     * we can find them.
     */
    if (DB_GLOBAL(gl_uid_init) == 0) {
        DB_GLOBAL(gl_uid_init) = 1;
        srand((unsigned int)id);
    }
    id ^= (unsigned int)rand();

    *idp = id;
}
