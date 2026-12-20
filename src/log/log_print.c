#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/lock.h"

static int __log_print_dbregister(struct __env *, struct db_dbt *, DB_LOG *);

/*
 * Log record arguments are 32-bit values.  Match the variadic argument
 * type to each supported descriptor format.
 */
static int log_print_uint32(struct __env *env, struct db_msgbuf *msgbuf,
    const char *fmt, uint32_t value)
{
    if (strcmp(fmt, "%lu") == 0)
        __db_msgadd(env, msgbuf, "%lu", (unsigned long)value);
    else if (strcmp(fmt, "%ld") == 0)
        __db_msgadd(env, msgbuf, "%ld", (long)(int32_t)value);
    else if (strcmp(fmt, "%lx") == 0)
        __db_msgadd(env, msgbuf, "%lx", (unsigned long)value);
    else if (strcmp(fmt, "%o") == 0)
        __db_msgadd(env, msgbuf, "%o", (unsigned int)value);
    else if (strcmp(fmt, "%u") == 0)
        __db_msgadd(env, msgbuf, "%u", (unsigned int)value);
    else if (strcmp(fmt, "%d") == 0)
        __db_msgadd(env, msgbuf, "%d", (int)(int32_t)value);
    else if (strcmp(fmt, "%x") == 0)
        __db_msgadd(env, msgbuf, "%x", (unsigned int)value);
    else
        return EINVAL;
    return 0;
}

int __log_print_record(struct __env *env, struct db_dbt *recbuf, struct db_lsn *lsnp, char *name, DB_LOG_RECSPEC *spec,
    void *info)
{
    struct db *dbp;
    struct db_dbt dbt;
    DB_LOG_RECSPEC *sp, *np;
    DB_LOG *dblp;
    struct db_lsn prev_lsn;
    struct db_msgbuf msgbuf;
    LOG *lp;
    void *hdrstart = NULL;
    PAGE *hdrtmp;
    int32_t inttmp;
    uint32_t hdrsize = 0, op = 0, uinttmp;
    uint32_t type, txnid;
    uint8_t *bp, *datatmp;
    int has_data = 0, have_op = 0, ret, downrev;
    struct tm *lt;
    time_t timeval;
    char time_buf[CTIME_BUFLEN], *s;
    const char *hdrname = NULL;


    bp = recbuf->data;
    dblp = info;
    dbp = NULL;
    lp = env->env_lg_handle->reginfo.primary;
    downrev = lp->persist.version < DB_LOGVERSION_50;
    db_msgbuf_init(&msgbuf);

    /*
     * The first three fields are always the same in every arg
     * struct so we know their offsets.
     */
    /* type */
    LOGCOPY_32(env, &type, bp);
    bp += sizeof(uint32_t);

    /* txnp */
    LOGCOPY_32(env, &txnid, bp);
    bp += sizeof(txnid);

    /* Previous LSN */
    LOGCOPY_TOLSN(env, &prev_lsn, bp);
    bp += sizeof(struct db_lsn);
    __db_msgadd(env, &msgbuf, "[%lu][%lu]%s%s: rec: %lu txnp %lx prevlsn [%lu][%lu]\n",
                (unsigned long)lsnp->file, (unsigned long)lsnp->offset, name,
                (type & DB_debug_FLAG) ? "_debug" : "", (unsigned long)type, (unsigned long)txnid,
                (unsigned long)prev_lsn.file, (unsigned long)prev_lsn.offset);

    for (sp = spec; sp->type != LOGREC_Done; sp++) {
        switch (sp->type) {
        case LOGREC_OP:
            LOGCOPY_32(env, &op, bp);
            have_op = 1;
            __db_msgadd(env, &msgbuf, "\t%s: ", sp->name);
            if (log_print_uint32(env, &msgbuf, sp->fmt, OP_MODE_GET(op)) != 0)
                goto invalid_record;
            __db_msgadd(env, &msgbuf, " ptype: %s\n", __db_pagetype_to_string(OP_PAGE_GET(op)));
            bp += sizeof(uinttmp);
            break;
        case LOGREC_DB:
            LOGCOPY_32(env, &inttmp, bp);
            __db_msgadd(env, &msgbuf, "\t%s: %lu\n", sp->name, (unsigned long)inttmp);
            bp += sizeof(inttmp);
            if (dblp != NULL && inttmp < dblp->dbentry_cnt)
                dbp = dblp->dbentry[inttmp].dbp;
            break;

        case LOGREC_DBOP:
            /* Special op for dbreg_register records. */
            if (dblp != NULL && (ret = __log_print_dbregister(env, recbuf, dblp)) != 0)
                return ret;
            LOGCOPY_32(env, &uinttmp, bp);
            switch (fld_isset(uinttmp, DBREG_OP_MASK)) {
            case DBREG_CHKPNT:
                s = "CHKPNT";
                break;
            case DBREG_CLOSE:
                s = "CLOSE";
                break;
            case DBREG_OPEN:
                s = "OPEN";
                break;
            case DBREG_PREOPEN:
                s = "PREOPEN";
                break;
            case DBREG_RCLOSE:
                s = "RCLOSE";
                break;
            case DBREG_REOPEN:
                s = "REOPEN";
                break;
            case DBREG_XCHKPNT:
                s = "XCHKPNT";
                break;
            case DBREG_XOPEN:
                s = "XOPEN";
                break;
            case DBREG_XREOPEN:
                s = "XREOPEN";
                break;
            default:
                s = "UNKNOWN";
                break;
            }
            __db_msgadd(env, &msgbuf, "\t%s: %s %lx\n", sp->name, s,
                        (unsigned long)(uinttmp & ~DBREG_OP_MASK));
            bp += sizeof(uinttmp);
            break;
        case LOGREC_ARG:
            LOGCOPY_32(env, &uinttmp, bp);
            __db_msgadd(env, &msgbuf, "\t%s: ", sp->name);
            if (log_print_uint32(env, &msgbuf, sp->fmt, uinttmp) != 0)
                goto invalid_record;
            __db_msgadd(env, &msgbuf, "\n");
            bp += sizeof(uinttmp);
            break;
        case LOGREC_TIME:
            /* time_t is long but we only store 32 bits. */
            LOGCOPY_32(env, &uinttmp, bp);
            timeval = uinttmp;
            lt = localtime(&timeval);
            __db_msgadd(env, &msgbuf, "\t%s: %ld (%.24s, 20%02lu%02lu%02lu%02lu%02lu.%02lu)\n",
                        sp->name, (long)timeval, __os_ctime(&timeval, time_buf),
                        (unsigned long)lt->tm_year - 100, (unsigned long)lt->tm_mon + 1, (unsigned long)lt->tm_mday,
                        (unsigned long)lt->tm_hour, (unsigned long)lt->tm_min, (unsigned long)lt->tm_sec);
            bp += sizeof(uinttmp);
            break;
        case LOGREC_PGDBT:
        case LOGREC_PGDDBT:
        case LOGREC_PGLIST:
        case LOGREC_LOCKS:
        case LOGREC_HDR:
        case LOGREC_DATA:
        case LOGREC_DBT:
            LOGCOPY_32(env, &uinttmp, bp);
            bp += sizeof(uint32_t);
            switch (sp->type) {
            case LOGREC_HDR:
                has_data = 0;
                for (np = sp + 1; np->type != LOGREC_Done; np++)
                    if (np->type == LOGREC_DATA) {
                        has_data = 1;
                        break;
                    }

                hdrstart = bp;
                hdrsize = uinttmp;
                hdrname = sp->name;
                if (has_data == 1)
                    break;
                /* FALLTHROUGH */
            case LOGREC_DATA:
                if (hdrsize != 0) {
                    if (hdrname == NULL)
                        goto invalid_record;
                    if (downrev ? LOG_SWAPPED(env) : (dbp != NULL && f_isset(dbp->flags, DB_AM_SWAP))) {
                        if (!have_op)
                            goto invalid_record;
                        __db_recordswap(op, hdrsize, hdrstart, (has_data && uinttmp != 0) ? bp : NULL, 1);
                    }
                    __db_msgadd(env, &msgbuf, "\t%s: ", hdrname);
                    __db_prbytes(env, &msgbuf, hdrstart, hdrsize);
                }
                hdrstart = NULL;
                hdrsize = 0;
                hdrname = NULL;
                if (has_data == 0 || uinttmp == 0) {
                    has_data = 0;
                    break;
                }
                /* FALLTHROUGH */
            default:
                __db_msgadd(env, &msgbuf, "\t%s: ", sp->name);
pr_data:
                __db_prbytes(env, &msgbuf, bp, uinttmp);
                has_data = 0;
                break;
            case LOGREC_PGDBT:
                has_data = 0;
                for (np = sp + 1; np->type != LOGREC_Done; np++)
                    if (np->type == LOGREC_PGDDBT) {
                        has_data = 1;
                        break;
                    }

                hdrstart = bp;
                hdrsize = uinttmp;
                if (has_data == 1)
                    break;
                /* FALLTHROUGH */
            case LOGREC_PGDDBT:
                if (hdrsize == 0) {
                    if (uinttmp != 0)
                        goto invalid_record;
                    has_data = 0;
                    break;
                }
                if (dbp != NULL && (downrev ? LOG_SWAPPED(env) : f_isset(dbp->flags, DB_AM_SWAP))) {
                    dbt.data = bp;
                    dbt.size = uinttmp;
                    if ((ret = __db_pageswap(env, dbp, hdrstart, hdrsize,
                                             has_data == 0 ? NULL : &dbt, 1)) != 0)
                        return ret;
                }
                if (downrev) {
                    hdrstart = NULL;
                    hdrsize = 0;
                    goto pr_data;
                }
                if (ALIGNP_INC(hdrstart, sizeof(uint32_t)) != hdrstart) {
                    ret = __os_malloc(env, hdrsize, &hdrtmp);
                    if (ret != 0)
                        return ret;
                    memcpy(hdrtmp, hdrstart, hdrsize);
                } else
                    hdrtmp = hdrstart;
                if (has_data == 1 && ALIGNP_INC(bp, sizeof(uint32_t)) != bp) {
                    ret = __os_malloc(env, uinttmp, &datatmp);
                    if (ret != 0)
                        return ret;
                    memcpy(datatmp, bp, uinttmp);
                } else if (has_data == 1)
                    datatmp = bp;
                else
                    datatmp = NULL;
                if ((ret = __db_prpage_int(env, &msgbuf, dbp, "\t", hdrtmp, uinttmp, datatmp,
                                           DB_PR_PAGE)) != 0)
                    return ret;
                has_data = 0;
                if (hdrtmp != hdrstart)
                    free(hdrtmp);
                if (datatmp != bp && datatmp != NULL)
                    free(datatmp);
                hdrstart = NULL;
                hdrsize = 0;
                break;
            case LOGREC_PGLIST:
                dbt.data = bp;
                dbt.size = uinttmp;
                __db_pglist_print(env, &msgbuf, &dbt);
                break;
            case LOGREC_LOCKS:
                dbt.data = bp;
                dbt.size = uinttmp;
                __lock_list_print(env, &msgbuf, &dbt);
                break;
            }
            bp += uinttmp;
            break;

        case LOGREC_POINTER:
            LOGCOPY_TOLSN(env, &prev_lsn, bp);
            __db_msgadd(env, &msgbuf, "\t%s: [%lu][%lu]\n", sp->name, (unsigned long)prev_lsn.file,
                        (unsigned long)prev_lsn.offset);
            bp += sizeof(struct db_lsn);
            break;
        case LOGREC_Done:
            DB_ASSERT(env, sp->type != LOGREC_Done);
        }
    }
    if (db_msgbuf_get_buf(&msgbuf) != NULL)
        db_msgbuf_flush(env, &msgbuf);
    else
        __db_msg(env, "%s", "");
    return 0;

invalid_record:
    db_msgbuf_clear(&msgbuf);
    return EINVAL;
}

/*
 *	So that we can properly swap and print information from databases
 * we generate dummy struct db handles here.  These are real handles that are never
 * opened but their fileid, meta_pgno and some flags are set properly.
 * This code uses parallel structures to those in the dbregister code.
 * The DB_LOG handle passed in must NOT be the real environment handle
 * since this would confuse actual running transactions if printing is
 * done while the environment is active.
 */
static int __log_print_dbregister(struct __env *env, struct db_dbt *recbuf, DB_LOG *dblp)
{
    __dbreg_register_args *argp;
    int ret;

    ret = __dbreg_register_read(env, recbuf->data, &argp);
    if (ret != 0)
        return ret;

    if (dblp->dbentry_cnt <= argp->fileid &&
        (ret = __dbreg_add_dbentry(env, dblp, NULL, argp->fileid)) != 0)
        goto err;
    DB_ENTRY *dbe = &dblp->dbentry[argp->fileid];
    struct db *dbp = dbe->dbp;

    switch (fld_isset(argp->opcode, DBREG_OP_MASK)) {
    case DBREG_CHKPNT:
    case DBREG_OPEN:
    case DBREG_REOPEN:
    case DBREG_XCHKPNT:
    case DBREG_XOPEN:
    case DBREG_XREOPEN:
        if (dbp != NULL) {
            if (memcmp(dbp->fileid, argp->uid.data, DB_FILE_ID_LEN) == 0 &&
                dbp->meta_pgno == argp->meta_pgno)
                goto done;
            if ((__db_close(dbp, NULL, DB_NOSYNC)) != 0)
                goto err;
            dbe->dbp = dbp = NULL;
        }
        ret = __db_create_internal(&dbp, env, 0);
        if (ret != 0)
            goto err;
        memcpy(dbp->fileid, argp->uid.data, DB_FILE_ID_LEN);
        dbp->meta_pgno = argp->meta_pgno;
        f_set(&dbp->flags, DB_AM_RECOVER);
        /*
         * We need to swap bytes if we are on a BIGEND machine XOR
         *	we have a BIGEND database.
         */
        if ((env_isset_flags(env, ENV_LITTLEENDIAN) == 0) ^ (fld_isset(argp->opcode, DBREG_BIGEND) != 0))
            f_set(&dbp->flags, DB_AM_SWAP);
        if (fld_isset(argp->opcode, DBREG_CHKSUM))
            f_set(&dbp->flags, DB_AM_CHKSUM);
        if (fld_isset(argp->opcode, DBREG_ENCRYPT))
            f_set(&dbp->flags, DB_AM_ENCRYPT);
        if (fld_isset(argp->opcode, DBREG_EXCL))
            f2_set(dbp, DB2_AM_EXCL);
        dbe->dbp = dbp;
        break;
    case DBREG_CLOSE:
    case DBREG_RCLOSE:
        if (dbp == NULL)
            goto err;
        if ((__db_close(dbp, NULL, DB_NOSYNC)) != 0)
            goto err;
        dbe->dbp = dbp = NULL;
        break;
    case DBREG_PREOPEN:
        break;
    default:
        DB_ASSERT(env, argp->opcode != argp->opcode);
    }
done:
err:
    free(argp);
    return ret;
}
