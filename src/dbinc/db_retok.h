#ifndef DB_RETURN_CODE_H
#define DB_RETURN_CODE_H

#include <stdbool.h>

#if defined(__cplusplus)
extern "C" {
#endif

/* Whether a return code is expected for the given class of operation. */
/* Database/cursor get, delete and exists. */
bool db_retok_key_op(int ret);
bool db_retok_dbcput(int ret);
bool db_retok_dbput(int ret);
/* Log get and replication manager local-site lookup. */
bool db_retok_notfound(int ret);
bool db_retok_mpget(int ret);
bool db_retok_reppmsg(int ret);
bool db_retok_repmgr_start(int ret);
bool db_retok_txnapplied(int ret);

#if defined(__cplusplus)
}
#endif

#endif
