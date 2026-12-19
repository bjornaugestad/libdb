#ifndef DB_TYPEDEFS_H
#define DB_TYPEDEFS_H

#include "shqueue.h"

/*
 * TXNINFO_HANDLER --
 *	Callback function pointer type for __iterate_txninfo.
 */
typedef int (*TXNINFO_HANDLER) (DB_LOG_VRFY_INFO *, VRFY_TXN_INFO *, void *);

typedef SH_TAILQ_HEAD(__hash_head) DB_HASHTAB;

#endif // guard
