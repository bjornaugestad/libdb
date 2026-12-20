#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _dbreg_ext_h_
#define _dbreg_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __dbreg_setup(struct db *, const char *, const char *, uint32_t);
int __dbreg_teardown(struct db *);
int __dbreg_teardown_int(struct __env *, FNAME *);
int __dbreg_new_id(struct db *, DB_TXN *);
int __dbreg_get_id(struct db *, DB_TXN *, int32_t *);
int __dbreg_assign_id(struct db *, int32_t, int);
int __dbreg_revoke_id(struct db *, int, int32_t);
int __dbreg_revoke_id_int(struct __env *, FNAME *, int, int, int32_t);
int __dbreg_close_id(struct db *, DB_TXN *, uint32_t);
int __dbreg_close_id_int(struct __env *, FNAME *, uint32_t, int);
int __dbreg_failchk(struct __env *);
int __dbreg_log_close(struct __env *, FNAME *, DB_TXN *, uint32_t);
int __dbreg_log_id(struct db *, DB_TXN *, int32_t, int);
int __dbreg_init_recover(struct __env *, DB_DISTAB *);
int __dbreg_register_print(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __dbreg_init_print(struct __env *, DB_DISTAB *);
int __dbreg_register_recover(struct __env *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __dbreg_stat_print(struct __env *, uint32_t);
void __dbreg_print_fname(struct __env *, FNAME *);
int __dbreg_add_dbentry(struct __env *, DB_LOG *, struct db *, int32_t);
int __dbreg_rem_dbentry(DB_LOG *, int32_t);
int __dbreg_log_files(struct __env *, uint32_t);
int __dbreg_log_nofiles(struct __env *);
int __dbreg_close_files(struct __env *, int);
int __dbreg_close_file(struct __env *, FNAME *);
int __dbreg_mark_restored(struct __env *);
int __dbreg_invalidate_files(struct __env *, int);
int __dbreg_id_to_db(struct __env *, DB_TXN *, struct db **, int32_t, int);
int __dbreg_id_to_fname(DB_LOG *, int32_t, int, FNAME **);
int __dbreg_fid_to_fname(DB_LOG *, uint8_t *, int, FNAME **);
int __dbreg_get_name(struct __env *, uint8_t *, char **, char **);
int __dbreg_get_name_locked(struct __env *, uint8_t *, char **, char **, int);
int __dbreg_do_open(struct __env *, DB_TXN *, DB_LOG *, uint8_t *, char *, DBTYPE, int32_t, db_pgno_t,
                    void *, uint32_t, uint32_t);
int __dbreg_lazy_id(struct db *);

#if defined(__cplusplus)
}
#endif
#endif /* !_dbreg_ext_h_ */
