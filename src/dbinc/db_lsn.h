#ifndef DB_LSN_H
#define DB_LSN_H

#include <stdbool.h>
#include "dbinc/db_forwards.h"

#if defined(__cplusplus)
extern "C" {
#endif

void lsn_set_zero(DB_LSN *lsn);
void lsn_set_init(DB_LSN *lsn);
void lsn_set_max(DB_LSN *lsn);
void lsn_set_not_logged(DB_LSN *lsn);

bool lsn_is_zero(DB_LSN lsn);
bool lsn_is_init(DB_LSN lsn);
bool lsn_is_max(DB_LSN lsn);
bool lsn_is_not_logged(DB_LSN lsn);

#if defined(__cplusplus)
}
#endif

#endif
