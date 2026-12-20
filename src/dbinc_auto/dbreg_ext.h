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
int __dbreg_teardown_int(ENV *, FNAME *);
int __dbreg_new_id(struct db *, DB_TXN *);
int __dbreg_get_id(struct db *, DB_TXN *, int32_t *);
int __dbreg_assign_id(struct db *, int32_t, int);
int __dbreg_revoke_id(struct db *, int, int32_t);
int __dbreg_revoke_id_int(ENV *, FNAME *, int, int, int32_t);
int __dbreg_close_id(struct db *, DB_TXN *, uint32_t);
int __dbreg_close_id_int(ENV *, FNAME *, uint32_t, int);
int __dbreg_failchk(ENV *);
int __dbreg_log_close(ENV *, FNAME *, DB_TXN *, uint32_t);
int __dbreg_log_id(struct db *, DB_TXN *, int32_t, int);
int __dbreg_init_recover(ENV *, DB_DISTAB *);
int __dbreg_register_print(ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __dbreg_init_print(ENV *, DB_DISTAB *);
int __dbreg_register_recover(ENV *, struct db_dbt *, struct db_lsn *, db_recops, void *);
int __dbreg_stat_print(ENV *, uint32_t);
void __dbreg_print_fname(ENV *, FNAME *);
int __dbreg_add_dbentry(ENV *, DB_LOG *, struct db *, int32_t);
int __dbreg_rem_dbentry(DB_LOG *, int32_t);
int __dbreg_log_files(ENV *, uint32_t);
int __dbreg_log_nofiles(ENV *);
int __dbreg_close_files(ENV *, int);
int __dbreg_close_file(ENV *, FNAME *);
int __dbreg_mark_restored(ENV *);
int __dbreg_invalidate_files(ENV *, int);
int __dbreg_id_to_db(ENV *, DB_TXN *, struct db **, int32_t, int);
int __dbreg_id_to_fname(DB_LOG *, int32_t, int, FNAME **);
int __dbreg_fid_to_fname(DB_LOG *, uint8_t *, int, FNAME **);
int __dbreg_get_name(ENV *, uint8_t *, char **, char **);
int __dbreg_get_name_locked(ENV *, uint8_t *, char **, char **, int);
int __dbreg_do_open(ENV *, DB_TXN *, DB_LOG *, uint8_t *, char *, DBTYPE, int32_t, db_pgno_t,
                    void *, uint32_t, uint32_t);
int __dbreg_lazy_id(struct db *);

#if defined(__cplusplus)
}
#endif
#endif /* !_dbreg_ext_h_ */
