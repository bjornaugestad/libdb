/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef	_dbreg_ext_h_
#define	_dbreg_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __dbreg_setup (DB *, const char *, const char *, u_int32_t);
int __dbreg_teardown (DB *);
int __dbreg_teardown_int (ENV *, FNAME *);
int __dbreg_new_id (DB *, DB_TXN *);
int __dbreg_get_id (DB *, DB_TXN *, int32_t *);
int __dbreg_assign_id (DB *, int32_t, int);
int __dbreg_revoke_id (DB *, int, int32_t);
int __dbreg_revoke_id_int (ENV *, FNAME *, int, int, int32_t);
int __dbreg_close_id (DB *, DB_TXN *, u_int32_t);
int __dbreg_close_id_int (ENV *, FNAME *, u_int32_t, int);
int __dbreg_failchk (ENV *);
int __dbreg_log_close (ENV *, FNAME *, DB_TXN *, u_int32_t);
int __dbreg_log_id (DB *, DB_TXN *, int32_t, int);
int __dbreg_init_recover (ENV *, DB_DISTAB *);
int __dbreg_register_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __dbreg_init_print (ENV *, DB_DISTAB *);
int __dbreg_register_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __dbreg_stat_print (ENV *, u_int32_t);
void __dbreg_print_fname (ENV *, FNAME *);
int __dbreg_add_dbentry (ENV *, DB_LOG *, DB *, int32_t);
int __dbreg_rem_dbentry (DB_LOG *, int32_t);
int __dbreg_log_files (ENV *, u_int32_t);
int __dbreg_log_nofiles (ENV *);
int __dbreg_close_files (ENV *, int);
int __dbreg_close_file (ENV *, FNAME *);
int __dbreg_mark_restored (ENV *);
int __dbreg_invalidate_files (ENV *, int);
int __dbreg_id_to_db (ENV *, DB_TXN *, DB **, int32_t, int);
int __dbreg_id_to_fname (DB_LOG *, int32_t, int, FNAME **);
int __dbreg_fid_to_fname (DB_LOG *, u_int8_t *, int, FNAME **);
int __dbreg_get_name (ENV *, u_int8_t *, char **, char **);
int __dbreg_get_name_locked (ENV *, u_int8_t *, char **, char **, int);
int __dbreg_do_open (ENV *, DB_TXN *, DB_LOG *, u_int8_t *, char *, DBTYPE, int32_t, db_pgno_t, void *, u_int32_t, u_int32_t);
int __dbreg_lazy_id (DB *);

#if defined(__cplusplus)
}
#endif
#endif /* !_dbreg_ext_h_ */
