#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
/* Do not edit: automatically built by gen_rec.awk. */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/db_dispatch.h"
#include "dbinc/db_am.h"
#include "dbinc/lock.h"
#include "dbinc/txn.h"

int __txn_regop_42_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_regop_42", __txn_regop_42_desc, info));
}

int __txn_regop_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_regop", __txn_regop_desc, info));
}

int __txn_ckp_42_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_ckp_42", __txn_ckp_42_desc, info));
}

int __txn_ckp_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_ckp", __txn_ckp_desc, info));
}

int __txn_child_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_child", __txn_child_desc, info));
}

int __txn_xa_regop_42_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_xa_regop_42", __txn_xa_regop_42_desc, info));
}

int __txn_prepare_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_prepare", __txn_prepare_desc, info));
}

int __txn_recycle_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__txn_recycle", __txn_recycle_desc, info));
}

int __txn_init_print(struct __env *env, DB_DISTAB *dtabp)
{
    int ret;

    if ((ret = __db_add_recovery_int(env, dtabp, __txn_regop_print, DB___txn_regop)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __txn_ckp_print, DB___txn_ckp)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __txn_child_print, DB___txn_child)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __txn_prepare_print, DB___txn_prepare)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __txn_recycle_print, DB___txn_recycle)) != 0)
        return ret;
    return 0;
}
