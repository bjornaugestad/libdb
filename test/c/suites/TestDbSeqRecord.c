/*
 * Copyright (c) 2026 libdb contributors. All rights reserved.
 * See the file LICENSE for redistribution information.
 */

#include "dbinc/db_seq_record.h"

#include <stddef.h>
#include <stdint.h>

#include "CuTest.h"

int TestSeqRecordLayout(CuTest *ct)
{
    /* This layout is persisted as the value of a sequence key. */
    CuAssertTrue(ct, sizeof(struct db_seq_record) == 32);
    CuAssertTrue(ct, offsetof(struct db_seq_record, seq_version) == 0);
    CuAssertTrue(ct, offsetof(struct db_seq_record, flags) == 4);
    CuAssertTrue(ct, offsetof(struct db_seq_record, seq_value) == 8);
    CuAssertTrue(ct, offsetof(struct db_seq_record, seq_max) == 16);
    CuAssertTrue(ct, offsetof(struct db_seq_record, seq_min) == 24);
    return 0;
}

int TestSeqRecordSwap(CuTest *ct)
{
    const struct db_seq_record original = {
        .seq_version = UINT32_C(0x01020304),
        .flags = UINT32_C(0x11223344),
        .seq_value = INT64_C(0x0102030405060708),
        .seq_max = INT64_C(0x1122334455667718),
        .seq_min = -INT64_C(2)
    };
    struct db_seq_record record = original;

    db_seq_record_swap(&record);
    CuAssertTrue(ct, record.seq_version == UINT32_C(0x04030201));
    CuAssertTrue(ct, record.flags == UINT32_C(0x44332211));
    CuAssertTrue(ct, record.seq_value == INT64_C(0x0807060504030201));
    CuAssertTrue(ct, record.seq_max == INT64_C(0x1877665544332211));
    CuAssertTrue(ct, (uint64_t)record.seq_min == UINT64_C(0xfeffffffffffffff));

    db_seq_record_swap(&record);
    CuAssertTrue(ct, record.seq_version == original.seq_version);
    CuAssertTrue(ct, record.flags == original.flags);
    CuAssertTrue(ct, record.seq_value == original.seq_value);
    CuAssertTrue(ct, record.seq_max == original.seq_max);
    CuAssertTrue(ct, record.seq_min == original.seq_min);
    return 0;
}
