#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdint.h>
/* Do not edit: automatically built by gen_msg.awk. */

#ifndef __rep_AUTOMSG_H
#define __rep_AUTOMSG_H

/*
 * Message sizes are simply the sum of field sizes (not
 * counting variable size parts, when DBTs are present),
 * and may be different from struct sizes due to padding.
 */
#define __REP_BULK_SIZE 16
typedef struct ___rep_bulk_args {
    uint32_t len;
    struct db_lsn lsn;
    struct db_dbt bulkdata;
} __rep_bulk_args;

#define __REP_CONTROL_SIZE 36
typedef struct ___rep_control_args {
    uint32_t rep_version;
    uint32_t log_version;
    struct db_lsn lsn;
    uint32_t rectype;
    uint32_t gen;
    uint32_t msg_sec;
    uint32_t msg_nsec;
    uint32_t flags;
} __rep_control_args;

#define __REP_EGEN_SIZE 4
typedef struct ___rep_egen_args {
    uint32_t egen;
} __rep_egen_args;

#define __REP_FILEINFO_SIZE 40
typedef struct ___rep_fileinfo_args {
    uint32_t pgsize;
    db_pgno_t pgno;
    db_pgno_t max_pgno;
    uint32_t filenum;
    uint32_t finfo_flags;
    uint32_t type;
    uint32_t db_flags;
    struct db_dbt uid;
    struct db_dbt info;
    struct db_dbt dir;
} __rep_fileinfo_args;

#define __REP_FILEINFO_V6_SIZE 36
typedef struct ___rep_fileinfo_v6_args {
    uint32_t pgsize;
    db_pgno_t pgno;
    db_pgno_t max_pgno;
    uint32_t filenum;
    uint32_t finfo_flags;
    uint32_t type;
    uint32_t db_flags;
    struct db_dbt uid;
    struct db_dbt info;
} __rep_fileinfo_v6_args;

#define __REP_GRANT_INFO_SIZE 8
typedef struct ___rep_grant_info_args {
    uint32_t msg_sec;
    uint32_t msg_nsec;
} __rep_grant_info_args;

#define __REP_LOGREQ_SIZE 8
typedef struct ___rep_logreq_args {
    struct db_lsn endlsn;
} __rep_logreq_args;

#define __REP_NEWFILE_SIZE 4
typedef struct ___rep_newfile_args {
    uint32_t version;
} __rep_newfile_args;

#define __REP_UPDATE_SIZE 16
typedef struct ___rep_update_args {
    struct db_lsn first_lsn;
    uint32_t first_vers;
    uint32_t num_files;
} __rep_update_args;

#define __REP_VOTE_INFO_SIZE 28
typedef struct ___rep_vote_info_args {
    uint32_t egen;
    uint32_t nsites;
    uint32_t nvotes;
    uint32_t priority;
    uint32_t spare_pri;
    uint32_t tiebreaker;
    uint32_t data_gen;
} __rep_vote_info_args;

#define __REP_VOTE_INFO_V5_SIZE 20
typedef struct ___rep_vote_info_v5_args {
    uint32_t egen;
    uint32_t nsites;
    uint32_t nvotes;
    uint32_t priority;
    uint32_t tiebreaker;
} __rep_vote_info_v5_args;

#define __REP_LSN_HIST_KEY_SIZE 8
typedef struct ___rep_lsn_hist_key_args {
    uint32_t version;
    uint32_t gen;
} __rep_lsn_hist_key_args;

#define __REP_LSN_HIST_DATA_SIZE 20
typedef struct ___rep_lsn_hist_data_args {
    uint32_t envid;
    struct db_lsn lsn;
    uint32_t hist_sec;
    uint32_t hist_nsec;
} __rep_lsn_hist_data_args;

#define __REP_MAXMSG_SIZE 40
#endif
