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
 * __os_id --
 *	Return the current process ID.
 *
 * PUBLIC: void __os_id (DB_ENV *, pid_t *, db_threadid_t*);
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
            *pidp = dbenv->env->pid_cache;
    }

    if (tidp != NULL) {
#if defined(HAVE_PTHREAD_SELF)
        *tidp = pthread_self();
#else
        /*
         * Default to just getpid.
         */
        DB_THREADID_INIT(*tidp);
#endif
    }
}
