/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_REP_STAT_H
#define DB_REP_STAT_H

#include <stdint.h>
#include <sys/types.h>

#include "dbinc/db_types.h"
#include "dbinc/db_lsn.h"

/* Replication statistics. */
struct db_rep_stat { /* SHARED */
    /* !!!
     * Many replication statistics fields cannot be protected by a mutex
     * without an unacceptable performance penalty, since most message
     * processing is done without the need to hold a region-wide lock.
     * Fields whose comments end with a '+' may be updated without holding
     * the replication or log mutexes (as appropriate), and thus may be
     * off somewhat (or, on unreasonable architectures under unlucky
     * circumstances, garbaged).
     */
    uint32_t st_startup_complete;	/* Site completed client sync-up. */
#ifndef __TEST_DB_NO_STATISTICS
    uintmax_t st_log_queued;	/* Log records currently queued.+ */
    uint32_t st_status;		/* Current replication status. */
    struct db_lsn st_next_lsn;		/* Next LSN to use or expect. */
    struct db_lsn st_waiting_lsn;		/* LSN we're awaiting, if any. */
    struct db_lsn st_max_perm_lsn;		/* Maximum permanent LSN. */
    db_pgno_t st_next_pg;		/* Next pg we expect. */
    db_pgno_t st_waiting_pg;	/* pg we're awaiting, if any. */

    uint32_t st_dupmasters;	/* # of times a duplicate master
                       condition was detected.+ */
    ssize_t st_env_id;		/* Current environment ID. */
    uint32_t st_env_priority;	/* Current environment priority. */
    uintmax_t st_bulk_fills;	/* Bulk buffer fills. */
    uintmax_t st_bulk_overflows;	/* Bulk buffer overflows. */
    uintmax_t st_bulk_records;	/* Bulk records stored. */
    uintmax_t st_bulk_transfers;	/* Transfers of bulk buffers. */
    uintmax_t st_client_rerequests;/* Number of forced rerequests. */
    uintmax_t st_client_svc_req;	/* Number of client service requests
                       received by this client. */
    uintmax_t st_client_svc_miss;	/* Number of client service requests
                       missing on this client. */
    uint32_t st_gen;		/* Current generation number. */
    uint32_t st_egen;		/* Current election gen number. */
    uintmax_t st_lease_chk;		/* Lease validity checks. */
    uintmax_t st_lease_chk_misses;	/* Lease checks invalid. */
    uintmax_t st_lease_chk_refresh;	/* Lease refresh attempts. */
    uintmax_t st_lease_sends;	/* Lease messages sent live. */

    uintmax_t st_log_duplicated;	/* Log records received multiply.+ */
    uintmax_t st_log_queued_max;	/* Max. log records queued at once.+ */
    uintmax_t st_log_queued_total;	/* Total # of log recs. ever queued.+ */
    uintmax_t st_log_records;	/* Log records received and put.+ */
    uintmax_t st_log_requested;	/* Log recs. missed and requested.+ */
    ssize_t st_master;		/* Env. ID of the current master. */
    uintmax_t st_master_changes;	/* # of times we've switched masters. */
    uintmax_t st_msgs_badgen;	/* Messages with a bad generation #.+ */
    uintmax_t st_msgs_processed;	/* Messages received and processed.+ */
    uintmax_t st_msgs_recover;	/* Messages ignored because this site
                       was a client in recovery.+ */
    uintmax_t st_msgs_send_failures;/* # of failed message sends.+ */
    uintmax_t st_msgs_sent;	/* # of successful message sends.+ */
    uintmax_t st_newsites;		/* # of NEWSITE msgs. received.+ */
    uint32_t st_nsites;		/* Current number of sites we will
                       assume during elections. */
    uintmax_t st_nthrottles;	/* # of times we were throttled. */
    uintmax_t st_outdated;		/* # of times we detected and returned
                       an OUTDATED condition.+ */
    uintmax_t st_pg_duplicated;	/* Pages received multiply.+ */
    uintmax_t st_pg_records;	/* Pages received and stored.+ */
    uintmax_t st_pg_requested;	/* Pages missed and requested.+ */
    uintmax_t st_txns_applied;	/* # of transactions applied.+ */
    uintmax_t st_startsync_delayed;/* # of STARTSYNC msgs delayed.+ */

    /* Elections generally. */
    uintmax_t st_elections;	/* # of elections held.+ */
    uintmax_t st_elections_won;	/* # of elections won by this site.+ */

    /* Statistics about an in-progress election. */
    ssize_t st_election_cur_winner;	/* Current front-runner. */
    uint32_t st_election_gen;	/* Election generation number. */
    uint32_t st_election_datagen;	/* Election data generation number. */
    struct db_lsn st_election_lsn;		/* Max. LSN of current winner. */
    uint32_t st_election_nsites;	/* # of "registered voters". */
    uint32_t st_election_nvotes;	/* # of "registered voters" needed. */
    uint32_t st_election_priority;	/* Current election priority. */
    int32_t   st_election_status;	/* Current election status. */
    uint32_t st_election_tiebreaker;/* Election tiebreaker value. */
    uint32_t st_election_votes;	/* Votes received in this round. */
    uint32_t st_election_sec;	/* Last election time seconds. */
    uint32_t st_election_usec;	/* Last election time useconds. */
    uint32_t st_max_lease_sec;	/* Maximum lease timestamp seconds. */
    uint32_t st_max_lease_usec;	/* Maximum lease timestamp useconds. */

    /* Undocumented statistics only used by the test system. */
#ifdef	CONFIG_TEST
    uint32_t st_filefail_cleanups;	/* # of FILE_FAIL cleanups done. */
#endif
#endif
};

#endif
