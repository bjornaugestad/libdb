/*
 * Copyright (c) 2026 libdb contributors. All rights reserved.
 * See the file LICENSE for redistribution information.
 */

#include "dbinc/db_sequence.h"

#include <stdlib.h>

#include "db.h"
#include "CuTest.h"

struct sequence_test_context {
    struct db *dbp;
    struct db_sequence *seq;
};

static struct sequence_test_context *create_sequence(CuTest *ct)
{
    struct sequence_test_context *ctx = calloc(1, sizeof *ctx);
    CuAssertPtrNotNull(ct, ctx);
    ct->context = ctx;

    CuAssertIntEquals(ct, 0, db_create(&ctx->dbp, NULL, 0));
    CuAssertIntEquals(ct, 0, ctx->dbp->open(ctx->dbp, NULL, NULL, NULL,
        DB_BTREE, DB_CREATE, 0600));
    CuAssertIntEquals(ct, 0, db_sequence_create(&ctx->seq, ctx->dbp, 0));
    CuAssertTrue(ct, !db_sequence_is_open(ctx->seq));
    return ctx;
}

int TestDbSequenceTeardown(CuTest *ct)
{
    struct sequence_test_context *ctx = ct->context;
    if (ctx == NULL)
        return 0;

    int seq_ret = 0;
    int db_ret = 0;
    if (ctx->seq != NULL)
        seq_ret = ctx->seq->close(ctx->seq, 0);
    if (ctx->dbp != NULL)
        db_ret = ctx->dbp->close(ctx->dbp, 0);
    free(ctx);
    ct->context = NULL;

    CuAssertIntEquals(ct, 0, seq_ret);
    CuAssertIntEquals(ct, 0, db_ret);
    return 0;
}

int TestSequenceReopen(CuTest *ct)
{
    struct sequence_test_context *ctx = create_sequence(ct);
    struct db_sequence *seq = ctx->seq;
    char name[] = "increment";
    struct db_dbt key;
    dbt_init(&key, name, sizeof name);

    CuAssertIntEquals(ct, 0, seq->set_range(seq, -10, 100));
    CuAssertIntEquals(ct, 0, seq->initial_value(seq, -3));
    CuAssertIntEquals(ct, 0, seq->set_cachesize(seq, 0));
    CuAssertIntEquals(ct, 0, seq->open(seq, NULL, &key, DB_CREATE));
    CuAssertTrue(ct, db_sequence_is_open(seq));

    db_seq_t value = 0;
    CuAssertIntEquals(ct, 0, seq->get(seq, NULL, 2, &value, 0));
    CuAssertTrue(ct, value == -3);
    CuAssertIntEquals(ct, 0, seq->get(seq, NULL, 1, &value, 0));
    CuAssertTrue(ct, value == -1);

    int ret = seq->close(seq, 0);
    ctx->seq = NULL;
    CuAssertIntEquals(ct, 0, ret);

    CuAssertIntEquals(ct, 0, db_sequence_create(&ctx->seq, ctx->dbp, 0));
    seq = ctx->seq;
    CuAssertIntEquals(ct, 0, seq->open(seq, NULL, &key, 0));
    db_seq_t min = 0, max = 0;
    CuAssertIntEquals(ct, 0, seq->get_range(seq, &min, &max));
    CuAssertTrue(ct, min == -10 && max == 100);
    CuAssertIntEquals(ct, 0, seq->get(seq, NULL, 1, &value, 0));
    CuAssertTrue(ct, value == 0);
    return 0;
}

int TestSequenceDescendingWrap(CuTest *ct)
{
    struct sequence_test_context *ctx = create_sequence(ct);
    struct db_sequence *seq = ctx->seq;
    char name[] = "descending";
    struct db_dbt key;
    dbt_init(&key, name, sizeof name);

    CuAssertIntEquals(ct, 0, seq->set_flags(seq, DB_SEQ_DEC | DB_SEQ_WRAP));
    CuAssertIntEquals(ct, 0, seq->set_range(seq, -2, 2));
    CuAssertIntEquals(ct, 0, seq->initial_value(seq, -1));
    CuAssertIntEquals(ct, 0, seq->set_cachesize(seq, 0));
    CuAssertIntEquals(ct, 0, seq->open(seq, NULL, &key, DB_CREATE));

    db_seq_t value = 0;
    CuAssertIntEquals(ct, 0, seq->get(seq, NULL, 1, &value, 0));
    CuAssertTrue(ct, value == -1);
    CuAssertIntEquals(ct, 0, seq->get(seq, NULL, 1, &value, 0));
    CuAssertTrue(ct, value == -2);
    CuAssertIntEquals(ct, 0, seq->get(seq, NULL, 1, &value, 0));
    CuAssertTrue(ct, value == 2);
    return 0;
}
