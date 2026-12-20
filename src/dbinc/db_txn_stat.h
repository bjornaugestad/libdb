/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_TXN_STAT_H
#define DB_TXN_STAT_H

#include <stdint.h>
#include <time.h>

#include "dbinc/db_lsn.h"
#include "dbinc/db_txn_active.h"
#include "dbinc/db_types.h"

/* Transaction statistics. */
struct db_txn_stat {
    uint32_t st_nrestores;		/* number of restored transactions
                       after recovery. */
#ifndef __TEST_DB_NO_STATISTICS
    struct db_lsn	  st_last_ckp;		/* lsn of the last checkpoint */
    time_t	  st_time_ckp;		/* time of last checkpoint */
    uint32_t st_last_txnid;	/* last transaction id given out */
    uint32_t st_inittxns;		/* inital txns allocated */
    uint32_t st_maxtxns;		/* maximum txns possible */
    uintmax_t st_naborts;		/* number of aborted transactions */
    uintmax_t st_nbegins;		/* number of begun transactions */
    uintmax_t st_ncommits;		/* number of committed transactions */
    uint32_t st_nactive;		/* number of active transactions */
    uint32_t st_nsnapshot;		/* number of snapshot transactions */
    uint32_t st_maxnactive;	/* maximum active transactions */
    uint32_t st_maxnsnapshot;	/* maximum snapshot transactions */
    uintmax_t st_region_wait;	/* Region lock granted after wait. */
    uintmax_t st_region_nowait;	/* Region lock granted without wait. */
    roff_t	  st_regsize;		/* Region size. */
    struct db_txn_active *st_txnarray;	/* array of active transactions */
#endif
};

#endif
