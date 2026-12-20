#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _fileops_ext_h_
#define _fileops_ext_h_

#include "dbinc/db_lock.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __fop_init_recover(struct __env *, DB_DISTAB *);
int __fop_create_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_create_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_remove_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_write_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_write_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_42_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_file_remove_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_init_print(struct __env *, DB_DISTAB *);
int __fop_create(struct __env *, DB_TXN *, DB_FH **, const char *, const char **, APPNAME, int, uint32_t);
int __fop_remove(struct __env *, DB_TXN *, uint8_t *, const char *, const char **, APPNAME, uint32_t);
int __fop_write(struct __env *, DB_TXN *, const char *, const char *, APPNAME, DB_FH *, uint32_t, db_pgno_t,
                uint32_t, void *, uint32_t, uint32_t, uint32_t);
int __fop_rename(struct __env *, DB_TXN *, const char *, const char *, const char **, uint8_t *, APPNAME,
                 int, uint32_t);
int __fop_create_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_create_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_remove_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_write_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_write_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_noundo_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_42_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_rename_noundo_46_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_file_remove_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __fop_lock_handle(struct __env *, struct db *, DB_LOCKER *, db_lockmode_t, struct db_lock *, uint32_t);
int __fop_file_setup(struct db *, DB_THREAD_INFO *ip, DB_TXN *, const char *, int, uint32_t, uint32_t *);
int __fop_subdb_setup(struct db *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, int, uint32_t);
int __fop_remove_setup(struct db *, DB_TXN *, const char *, uint32_t);
int __fop_read_meta(struct __env *, const char *, uint8_t *, size_t, DB_FH *, int, size_t *);
int __fop_dummy(struct db *, DB_TXN *, const char *, const char *);
int __fop_dbrename(struct db *, const char *, const char *);

#if defined(__cplusplus)
}
#endif
#endif /* !_fileops_ext_h_ */
