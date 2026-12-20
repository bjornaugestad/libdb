/*
 * Copyright (c) 2026 libdb contributors. All rights reserved.
 * See the file LICENSE for redistribution information.
 */

#include "dbinc/db_lsn.h"

#include <stddef.h>
#include <stdint.h>

#include "CuTest.h"

int TestLsnSentinels(CuTest *ct)
{
    struct db_lsn lsn;

    lsn_set_zero(&lsn);
    CuAssertTrue(ct, lsn_is_zero(lsn));
    CuAssertTrue(ct, lsn.file == 0 && lsn.offset == 0);
    CuAssertTrue(ct, !lsn_is_not_logged(lsn));

    lsn_set_not_logged(&lsn);
    CuAssertTrue(ct, lsn_is_not_logged(lsn));
    CuAssertTrue(ct, lsn.file == 0 && lsn.offset == 1);
    CuAssertTrue(ct, !lsn_is_zero(lsn));

    lsn_set_init(&lsn);
    CuAssertTrue(ct, lsn_is_init(lsn));
    CuAssertTrue(ct, lsn.file == 1 && lsn.offset == 0);
    CuAssertTrue(ct, !lsn_is_max(lsn));

    lsn_set_max(&lsn);
    CuAssertTrue(ct, lsn_is_max(lsn));
    CuAssertTrue(ct, lsn.file == UINT32_MAX && lsn.offset == UINT32_MAX);
    CuAssertTrue(ct, !lsn_is_init(lsn));
    return 0;
}

int TestLsnOrder(CuTest *ct)
{
    struct db_lsn lsns[] = {
        {0, 0}, {0, 1}, {1, 0}, {1, UINT32_MAX},
        {2, 0}, {UINT32_MAX, 0}, {UINT32_MAX, UINT32_MAX}
    };
    size_t count = sizeof(lsns) / sizeof(*lsns);

    for (size_t i = 0; i < count; ++i) {
        for (size_t j = 0; j < count; ++j) {
            int expected = i < j ? -1 : i > j ? 1 : 0;
            CuAssertIntEquals(ct, expected, log_compare(&lsns[i], &lsns[j]));
        }
    }
    return 0;
}
