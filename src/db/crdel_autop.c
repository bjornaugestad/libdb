#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
/* Do not edit: automatically built by gen_rec.awk. */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/db_dispatch.h"
#include "dbinc/db_am.h"
#include "dbinc/txn.h"

int __crdel_metasub_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__crdel_metasub", __crdel_metasub_desc, info));
}

int __crdel_inmem_create_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__crdel_inmem_create", __crdel_inmem_create_desc,
                               info));
}

int __crdel_inmem_rename_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__crdel_inmem_rename", __crdel_inmem_rename_desc,
                               info));
}

int __crdel_inmem_remove_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__crdel_inmem_remove", __crdel_inmem_remove_desc,
                               info));
}

int __crdel_init_print(struct __env *env, DB_DISTAB *dtabp)
{
    int ret;

    if ((ret = __db_add_recovery_int(env, dtabp, __crdel_metasub_print, DB___crdel_metasub)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __crdel_inmem_create_print,
                                     DB___crdel_inmem_create)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __crdel_inmem_rename_print,
                                     DB___crdel_inmem_rename)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __crdel_inmem_remove_print,
                                     DB___crdel_inmem_remove)) != 0)
        return ret;
    return 0;
}
