/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef	_fileops_ext_h_
#define	_fileops_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __fop_init_recover (ENV *, DB_DISTAB *);
int __fop_create_42_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_create_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_remove_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_write_42_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_write_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_rename_42_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_rename_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_file_remove_print (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_init_print (ENV *, DB_DISTAB *);
int __fop_create (ENV *, DB_TXN *, DB_FH **, const char *, const char **, APPNAME, int, u_int32_t);
int __fop_remove (ENV *, DB_TXN *, u_int8_t *, const char *, const char **, APPNAME, u_int32_t);
int __fop_write (ENV *, DB_TXN *, const char *, const char *, APPNAME, DB_FH *, u_int32_t, db_pgno_t, u_int32_t, void *, u_int32_t, u_int32_t, u_int32_t);
int __fop_rename (ENV *, DB_TXN *, const char *, const char *, const char **, u_int8_t *, APPNAME, int, u_int32_t);
int __fop_create_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_create_42_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_remove_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_write_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_write_42_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_rename_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_rename_noundo_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_rename_42_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_rename_noundo_46_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_file_remove_recover (ENV *, DBT *, DB_LSN *, db_recops, void *);
int __fop_lock_handle (ENV *, DB *, DB_LOCKER *, db_lockmode_t, DB_LOCK *, u_int32_t);
int __fop_file_setup (DB *, DB_THREAD_INFO *ip, DB_TXN *, const char *, int, u_int32_t, u_int32_t *);
int __fop_subdb_setup (DB *, DB_THREAD_INFO *, DB_TXN *, const char *, const char *, int, u_int32_t);
int __fop_remove_setup (DB *, DB_TXN *, const char *, u_int32_t);
int __fop_read_meta (ENV *, const char *, u_int8_t *, size_t, DB_FH *, int, size_t *);
int __fop_dummy (DB *, DB_TXN *, const char *, const char *);
int __fop_dbrename (DB *, const char *, const char *);

#if defined(__cplusplus)
}
#endif
#endif /* !_fileops_ext_h_ */
