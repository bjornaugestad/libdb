/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_REPMGR_CONN_ERR_H
#define DB_REPMGR_CONN_ERR_H

struct db_repmgr_conn_err {
    int		eid;		/* Replication Environment ID. */
    int		error;		/* System networking error code. */
};

#endif
