#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
/* Do not edit: automatically built by gen_rec.awk. */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/txn.h"
#include "dbinc/fop.h"

int __fop_create_42_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_create_42", __fop_create_42_desc, info));
}

int __fop_create_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_create", __fop_create_desc, info));
}

int __fop_remove_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_remove", __fop_remove_desc, info));
}

int __fop_write_42_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_write_42", __fop_write_42_desc, info));
}

int __fop_write_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_write", __fop_write_desc, info));
}

int __fop_rename_42_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_rename_42", __fop_rename_42_desc, info));
}

int __fop_rename_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_rename", __fop_rename_desc, info));
}

int __fop_file_remove_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__fop_file_remove", __fop_file_remove_desc, info));
}

int __fop_init_print( struct __env *env, DB_DISTAB *dtabp)
{
    int ret;

    if ((ret = __db_add_recovery_int(env, dtabp, __fop_create_print, DB___fop_create)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __fop_remove_print, DB___fop_remove)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __fop_write_print, DB___fop_write)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __fop_rename_print, DB___fop_rename)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __fop_rename_print, DB___fop_rename_noundo)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __fop_file_remove_print, DB___fop_file_remove)) !=
        0)
        return ret;
    return 0;
}
