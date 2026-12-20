#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
/* Do not edit: automatically built by gen_rec.awk. */

#include "db_config.h"

#ifdef HAVE_HEAP
#include "db_int.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/heap.h"
#include "dbinc/txn.h"

int __heap_addrem_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__heap_addrem", __heap_addrem_desc, info));
}

int __heap_pg_alloc_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__heap_pg_alloc", __heap_pg_alloc_desc, info));
}

int __heap_trunc_meta_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__heap_trunc_meta", __heap_trunc_meta_desc, info));
}

int __heap_trunc_page_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{
    return (__log_print_record(env, dbtp, lsnp, "__heap_trunc_page", __heap_trunc_page_desc, info));
}

int __heap_init_print(struct __env *env, DB_DISTAB *dtabp)
{
    int ret;

    if ((ret = __db_add_recovery_int(env, dtabp, __heap_addrem_print, DB___heap_addrem)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __heap_pg_alloc_print, DB___heap_pg_alloc)) != 0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __heap_trunc_meta_print, DB___heap_trunc_meta)) !=
        0)
        return ret;
    if ((ret = __db_add_recovery_int(env, dtabp, __heap_trunc_page_print, DB___heap_trunc_page)) !=
        0)
        return ret;
    return 0;
}
#endif /* HAVE_HEAP */
