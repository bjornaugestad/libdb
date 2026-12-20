#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <errno.h>
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"

static int __log_printf_int(struct __env *, DB_TXN *, const char *, va_list);

/*
 *	Write a printf-style format string into the struct db log.
 */
int
__log_printf_capi(DB_ENV *dbenv, DB_TXN *txnid, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    int ret = __log_printf_pp(dbenv, txnid, fmt, ap);
    va_end(ap);

    return ret;
}

/*
 *	Handle the arguments and call an internal routine to do the work.
 *
 *	The reason this routine isn't just folded into __log_printf_capi
 *	is because the C++ API has to call a C API routine, and you can
 *	only pass variadic arguments to a single routine.
 */
int __log_printf_pp(DB_ENV *dbenv, DB_TXN *txnid, const char *fmt, va_list ap)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_printf", DB_INIT_LOG);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__log_printf_int(env, txnid, fmt, ap)), 0, ret);
    va_end(ap);
    env_leave(env, ip);
    return ret;
}

/*
 *	Write a printf-style format string into the struct db log.
 */
int
__log_printf(struct __env *env, DB_TXN *txnid, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    int ret = __log_printf_int(env, txnid, fmt, ap);
    va_end(ap);

    return ret;
}

/*
 *	Write a printf-style format string into the struct db log (internal).
 */
static int __log_printf_int(struct __env *env, DB_TXN *txnid, const char *fmt, va_list ap)
{
    struct db_dbt opdbt, msgdbt;
    struct db_lsn lsn;
    char __logbuf[2048]; /* !!!: END OF THE STACK DON'T TRUST SPRINTF. */

    if (!DBENV_LOGGING(env)) {
        __db_errx(env, DB_STR("2510", "Logging not currently permitted"));
        return EAGAIN;
    }

    memset(&opdbt, 0, sizeof(opdbt));
    opdbt.data = "DIAGNOSTIC";
    opdbt.size = sizeof("DIAGNOSTIC") - 1;

    memset(&msgdbt, 0, sizeof(msgdbt));
    msgdbt.data = __logbuf;
    msgdbt.size = (uint32_t)vsnprintf(__logbuf, sizeof(__logbuf), fmt, ap);

    return (__db_debug_log(env, txnid, &lsn, 0, &opdbt, -1, &msgdbt, NULL, 0));
}
