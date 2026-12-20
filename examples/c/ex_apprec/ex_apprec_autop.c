#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <stddef.h>
#include <stdint.h>
/* Do not edit: automatically built by gen_rec.awk. */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/log.h"
#include "ex_apprec.h"
int
ex_apprec_mkdir_print(dbenv, dbtp, lsnp, notused2)
    DB_ENV *dbenv;
    struct db_dbt *dbtp;
    struct db_lsn *lsnp;
    db_recops notused2;
{
    notused2 = DB_TXN_PRINT;

    return (__log_print_record(dbenv->env, dbtp, lsnp, "ex_apprec_mkdir", ex_apprec_mkdir_desc, NULL));
}

int
ex_apprec_init_print(dbenv, dtabp)
    DB_ENV *dbenv;
    DB_DISTAB *dtabp;
{
    int __db_add_recovery __P((DB_ENV *, DB_DISTAB *,
        int (*)(DB_ENV *, struct db_dbt *, struct db_lsn *, db_recops), uint32_t));
    int ret;

    if ((ret = __db_add_recovery(dbenv, dtabp,
        ex_apprec_mkdir_print, DB_ex_apprec_mkdir)) != 0)
        return ret;
    return 0;
}
