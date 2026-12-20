/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_TXN_ACTIVE_H
#define DB_TXN_ACTIVE_H

#include <stdint.h>
#include <sys/types.h>

#include "dbinc/db_limits.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_types.h"

/* Active transaction statistics. */
struct db_txn_active {
    uint32_t txnid;		/* Transaction ID */
    uint32_t parentid;		/* Transaction ID of parent */
    pid_t     pid;			/* Process owning txn ID */
    db_threadid_t tid;		/* Thread owning txn ID */

    struct db_lsn	  lsn;			/* LSN when transaction began */

    struct db_lsn	  read_lsn;		/* Read LSN for MVCC */
    uint32_t mvcc_ref;		/* MVCC reference count */

    uint32_t priority;		/* Deadlock resolution priority */

    uint32_t status;		/* Status of the transaction */

    uint32_t xa_status;		/* XA status */

    uint8_t  gid[DB_GID_SIZE];	/* Global transaction ID */
    char	  name[51];		/* 50 bytes of name, nul termination */
};

#endif
