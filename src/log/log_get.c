#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include <ctype.h>
#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/db_page.h"
#include "dbinc/hmac.h"
#include "dbinc/log.h"
#include "dbinc/hash.h"

/*
 *	Swap the bytes in a log header from machines with different endianness.
 */
void __log_hdrswap(HDR *hdr, int is_hmac)
{
    M_32_SWAP(hdr->prev);
    M_32_SWAP(hdr->len);
    if (!is_hmac)
        P_32_SWAP(hdr->chksum);
}

/*
 *	Swap the bytes in a log file persistent header from machines with
 *	different endianness.
 */
void __log_persistswap(LOGP *persist)
{
    M_32_SWAP(persist->magic);
    M_32_SWAP(persist->version);
    M_32_SWAP(persist->log_size);
    M_32_SWAP(persist->notused);
}

/*
 * Keep the transaction object aligned even when a caller supplies a
 * record size that is not a multiple of its alignment.
 */
static int log_record_size(uint32_t size, size_t *total)
{
    size_t offset = size;
    size_t alignment = _Alignof(DB_TXN);
    size_t padding = (alignment - offset % alignment) % alignment;

    if (offset > SIZE_MAX - padding ||
        offset + padding > SIZE_MAX - sizeof(DB_TXN))
        return EOVERFLOW;
    *total = offset + padding + sizeof(DB_TXN);
    return 0;
}

int __log_read_record_pp(DB_ENV *dbenv, struct db **dbpp, void *td, void *recbuf, DB_LOG_RECSPEC *spec,
    uint32_t size, void **argpp)
{
    DB_THREAD_INFO *ip;
    int ret;

    if (!env_logging_on(dbenv->env))
        return __env_not_config(dbenv->env, "DB_ENV->log_read_record", DB_INIT_LOG);

    *argpp = NULL;
    size_t total;
    ret = log_record_size(size, &total);
    if (ret != 0)
        return ret;

    int enter_ret = env_enter(dbenv->env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __os_umalloc(dbenv->env, total, argpp);
    if (ret != 0)
        goto done;
    REPLICATION_WRAP(dbenv->env,
                     (__log_read_record(dbenv->env, dbpp, td, recbuf, spec, size, argpp)), 0, ret);
    if (ret != 0) {
        free(*argpp);
        *argpp = NULL;
    }
done:
    env_leave(dbenv->env, ip);
    return ret;
}

/* Copy a wire-format LSN without imposing struct alignment on dst. */
static void log_read_lsn(struct __env *env, void *dst, void *src)
{
    struct db_lsn lsn;
    LOGCOPY_TOLSN(env, &lsn, src);
    memcpy(dst, &lsn, sizeof lsn);
}

int __log_read_record(struct __env *env, struct db **dbpp, void *td, void *recbuf, DB_LOG_RECSPEC *spec,
    uint32_t size, void **argpp)
{
    DB_LOG_RECSPEC *sp, *np;
    void *hdrstart = NULL;
    uint32_t hdrsize = 0, op = 0, uinttmp;
    int has_data = 0, have_op = 0, ret, downrev;

    size_t total;
    ret = log_record_size(size, &total);
    if (ret != 0)
        return ret;

    uint8_t *ap = *argpp;
    /* Allocate the record followed by the aligned transaction object. */
    if (ap == NULL && (ret = __os_malloc(env, total, &ap)) != 0)
        return ret;
    void *txn_storage = ap + total - sizeof(DB_TXN);
    DB_TXN *txnp = txn_storage;
    memset(txnp, 0, sizeof *txnp);
    txnp->td = td;
    LOG *lp = env->env_lg_handle->reginfo.primary;
    downrev = lp->persist.version < DB_LOGVERSION_50;

    uint8_t *bp = recbuf;

    /*
     * The first three fields are always the same in every arg
     * struct so we know their offsets.
     */
    /* type */
    LOGCOPY_32(env, ap + SSZ(LOG_REC_HEADER, type), bp);
    bp += sizeof(uint32_t);

    /* txnp */
    LOGCOPY_32(env, &txnp->txnid, bp);
    memcpy(ap + SSZ(LOG_REC_HEADER, txnp), &txnp, sizeof txnp);
    bp += sizeof(txnp->txnid);

    /* Previous LSN */
    log_read_lsn(env, ap + SSZ(LOG_REC_HEADER, prev_lsn), bp);
    bp += sizeof(struct db_lsn);

    ret = 0;
    for (sp = spec; sp->type != LOGREC_Done; sp++) {
        switch (sp->type) {
        case LOGREC_DB:
            LOGCOPY_32(env, &uinttmp, bp);
            memcpy(ap + sp->offset, &uinttmp, sizeof uinttmp);
            bp += sizeof(uinttmp);
            if (dbpp != NULL) {
                *dbpp = NULL;
                ret = __dbreg_id_to_db(env, txnp, dbpp, (int32_t)uinttmp, 1);
            }
            break;

        case LOGREC_ARG:
        case LOGREC_TIME:
        case LOGREC_DBOP:
            LOGCOPY_32(env, ap + sp->offset, bp);
            bp += sizeof(uinttmp);
            break;
        case LOGREC_OP:
            LOGCOPY_32(env, &op, bp);
            have_op = 1;
            memcpy(ap + sp->offset, &op, sizeof op);
            bp += sizeof(uinttmp);
            break;
        case LOGREC_DBT:
        case LOGREC_PGLIST:
        case LOGREC_LOCKS:
        case LOGREC_HDR:
        case LOGREC_DATA:
        case LOGREC_PGDBT:
        case LOGREC_PGDDBT: {
            struct db_dbt dbt;
            memset(&dbt, 0, sizeof dbt);
            LOGCOPY_32(env, &uinttmp, bp);
            dbt.size = uinttmp;
            bp += sizeof(uint32_t);
            dbt.data = bp;

            /* Process fields that need to be byte swapped. */
            switch (sp->type) {
            case LOGREC_DBT:
            case LOGREC_PGLIST:
            case LOGREC_LOCKS:
                break;
            case LOGREC_HDR:
                has_data = 0;
                for (np = sp + 1; np->type != LOGREC_Done; np++)
                    if (np->type == LOGREC_DATA) {
                        has_data = 1;
                        break;
                    }
                hdrstart = bp;
                hdrsize = uinttmp;
                if (has_data == 1)
                    break;
                /* FALLTHROUGH */
            case LOGREC_DATA:
                if (hdrsize != 0 && (downrev ? LOG_SWAPPED(env)
                             : (dbpp != NULL && *dbpp != NULL && f_isset((*dbpp)->flags, DB_AM_SWAP)))) {
                    if (!have_op) {
                        ret = EINVAL;
                        goto err;
                    }
                    __db_recordswap(op, hdrsize, hdrstart, (has_data && uinttmp != 0) ? bp : NULL, 1);
                }
                hdrstart = NULL;
                hdrsize = 0;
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
                if (hdrsize == 0 && uinttmp != 0) {
                    ret = EINVAL;
                    goto err;
                }
                if (hdrsize != 0 && dbpp != NULL && *dbpp != NULL &&
                    (downrev ? LOG_SWAPPED(env) : f_isset((*dbpp)->flags, DB_AM_SWAP)) &&
                    (ret = __db_pageswap(env, *dbpp, hdrstart, hdrsize,
                                         has_data == 0 ? NULL : &dbt, 1)) != 0)
                    goto err;
                hdrstart = NULL;
                hdrsize = 0;
                has_data = 0;
                break;
            default:
                DB_ASSERT(env, sp->type != sp->type);
            }

            memcpy(ap + sp->offset, &dbt, sizeof dbt);
            bp += uinttmp;
            break;
        }

        case LOGREC_POINTER:
            log_read_lsn(env, ap + sp->offset, bp);
            bp += sizeof(struct db_lsn);
            break;

        default:
            DB_ASSERT(env, sp->type != sp->type);
        }
    }

    *argpp = ap;
    return ret;

err:
    if (*argpp == NULL)
        free(ap);
    return ret;
}
