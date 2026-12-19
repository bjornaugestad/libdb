#include <stddef.h>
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
 *	Return the current process ID.
 */
void __os_id(DB_ENV *dbenv, pid_t *pidp, db_threadid_t *tidp)
{
    /*
     * We can't depend on dbenv not being NULL, this routine is called
     * from places where there's no DB_ENV handle.
     *
     * We cache the pid in the ENV handle, getting the process ID is a
     * fairly slow call on lots of systems.
     */
    if (pidp != NULL) {
        if (dbenv == NULL) {
            *pidp = getpid();
        } else
            *pidp = dbenv->env->env_pid_cache;
    }

    if (tidp != NULL) {
        *tidp = pthread_self();
    }
}
