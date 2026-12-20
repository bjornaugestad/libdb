#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
/* Do not edit: automatically built by gen_rec.awk. */

#include "db_config.h"

#ifdef HAVE_REPLICATION_THREADS
#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_dispatch.h"
#include "dbinc/db_am.h"
#include "dbinc_auto/repmgr_auto.h"

int __repmgr_member_print(struct __env *env, struct db_dbt *dbtp, struct db_lsn *lsnp,
    db_recops notused2 __attribute__((unused)), void *info)
{

    return (__log_print_record(env, dbtp, lsnp, "__repmgr_member", __repmgr_member_desc, info));
}

int __repmgr_init_print(struct __env *env, DB_DISTAB *dtabp)
{
    int ret;

    if ((ret = __db_add_recovery_int(env, dtabp, __repmgr_member_print, DB___repmgr_member)) != 0)
        return ret;
    return 0;
}
#endif /* HAVE_REPLICATION_THREADS */
