#include <stddef.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _xa_ext_h_
#define _xa_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __db_rmid_to_env(int, struct __env **);
int __db_xid_to_txn(struct __env *, XID *, TXN_DETAIL **);
void __db_map_rmid(int, struct __env *);
int __db_unmap_rmid(int);
void __db_unmap_xid(struct __env *, XID *, size_t);

DB_TXN *xa_resolve_txn(struct __env *env, DB_THREAD_INFO *ip, DB_TXN *txn);
int xa_require_no_txn(DB_THREAD_INFO *ip);

#if defined(__cplusplus)
}
#endif
#endif /* !_xa_ext_h_ */
