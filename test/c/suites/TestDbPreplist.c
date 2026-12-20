/*
 * Copyright (c) 2026 libdb contributors. All rights reserved.
 * See the file LICENSE for redistribution information.
 */

#include "dbinc/db_preplist.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "db.h"
#include "CuTest.h"
#include "test_util.h"

static const char test_dir[] = "TESTDIR-preplist";

struct preplist_test_context {
    DB_ENV *dbenv;
    DB_TXN *txn;
};

int TestDbPreplistTeardown(CuTest *ct)
{
    struct preplist_test_context *ctx = ct->context;
    if (ctx == NULL)
        return 0;

    int txn_ret = 0;
    int env_ret = 0;
    if (ctx->txn != NULL)
        txn_ret = ctx->txn->abort(ctx->txn);
    if (ctx->dbenv != NULL)
        env_ret = ctx->dbenv->close(ctx->dbenv, 0);
    free(ctx);
    ct->context = NULL;
    int dir_ret = teardown_envdir(test_dir);

    CuAssertIntEquals(ct, 0, txn_ret);
    CuAssertIntEquals(ct, 0, env_ret);
    CuAssertIntEquals(ct, 0, dir_ret);
    return 0;
}

int TestPreplistRecover(CuTest *ct)
{
    struct preplist_test_context *ctx = calloc(1, sizeof *ctx);
    CuAssertPtrNotNull(ct, ctx);
    ct->context = ctx;

    CuAssertIntEquals(ct, 0, setup_envdir(test_dir, 1));
    CuAssertIntEquals(ct, 0, db_env_create(&ctx->dbenv, 0));
    DB_ENV *dbenv = ctx->dbenv;
    CuAssertIntEquals(ct, 0, dbenv->open(dbenv, test_dir,
        DB_CREATE | DB_PRIVATE | DB_INIT_LOCK | DB_INIT_LOG |
        DB_INIT_MPOOL | DB_INIT_TXN, 0600));

    struct db_preplist prep = {0};
    long count = -1;
    CuAssertIntEquals(ct, 0, dbenv->txn_recover(dbenv, &prep, 1, &count, DB_FIRST));
    CuAssertTrue(ct, count == 0);

    CuAssertIntEquals(ct, 0, dbenv->txn_begin(dbenv, NULL, &ctx->txn, 0));
    uint32_t id = ctx->txn->id(ctx->txn);
    uint8_t gid[DB_GID_SIZE];
    for (size_t i = 0; i < sizeof gid; ++i)
        gid[i] = (uint8_t)i;

    CuAssertIntEquals(ct, 0, ctx->txn->prepare(ctx->txn, gid));

    /* Discard the original handle, not the prepared transaction. */
    int ret = ctx->txn->discard(ctx->txn, 0);
    ctx->txn = NULL;
    CuAssertIntEquals(ct, 0, ret);

    CuAssertIntEquals(ct, 0, dbenv->txn_recover(dbenv, &prep, 1, &count, DB_FIRST));
    if (count == 1)
        ctx->txn = prep.txn;
    CuAssertTrue(ct, count == 1);
    CuAssertPtrNotNull(ct, ctx->txn);
    CuAssertTrue(ct, ctx->txn->id(ctx->txn) == id);
    CuAssertTrue(ct, memcmp(prep.gid, gid, sizeof gid) == 0);

    struct db_preplist next = {0};
    CuAssertIntEquals(ct, 0, dbenv->txn_recover(dbenv, &next, 1, &count, DB_NEXT));
    CuAssertTrue(ct, count == 0);

    /* Resolve the transaction through the recovered handle. */
    DB_TXN *txn = ctx->txn;
    ctx->txn = NULL;
    CuAssertIntEquals(ct, 0, txn->abort(txn));
    CuAssertIntEquals(ct, 0, dbenv->txn_recover(dbenv, &prep, 1, &count, DB_FIRST));
    CuAssertTrue(ct, count == 0);
    return 0;
}
