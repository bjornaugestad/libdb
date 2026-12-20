/*
 * Copyright (c) 2026 libdb contributors. All rights reserved.
 * See the file LICENSE for redistribution information.
 */

#include "dbinc/db_dbt.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "CuTest.h"

int TestDbtInit(CuTest *ct)
{
    struct db_dbt dbt;
    char data[] = "abc";

    memset(&dbt, 0xff, sizeof(dbt));
    dbt_init(&dbt, data, sizeof(data));
    CuAssertPtrEquals(ct, data, dbt.data);
    CuAssertTrue(ct, dbt.size == sizeof(data));
    CuAssertTrue(ct, dbt.ulen == 0 && dbt.dlen == 0 && dbt.doff == 0);
    CuAssertTrue(ct, dbt.flags == 0 && dbt.app_data == NULL);

    dbt.flags = DB_DBT_USERMEM;
    dbt.ulen = sizeof(data);
    dbt_set(&dbt, NULL, 0);
    CuAssertTrue(ct, dbt.data == NULL && dbt.size == 0);
    CuAssertTrue(ct, dbt.flags == DB_DBT_USERMEM && dbt.ulen == sizeof(data));
    return 0;
}

int TestDbtOwnership(CuTest *ct)
{
    struct db_dbt dbt;
    char data[] = "abc";

    dbt_init(&dbt, data, sizeof(data));
    dbt_free_if_needed(&dbt);
    CuAssertPtrEquals(ct, data, dbt.data);

    void *heap = malloc(4);
    CuAssertPtrNotNull(ct, heap);
    dbt_init(&dbt, heap, 4);
    dbt.flags = DB_DBT_APPMALLOC | DB_DBT_USERMEM;
    dbt_free_if_needed(&dbt);
    CuAssertTrue(ct, dbt.flags == DB_DBT_USERMEM);
    dbt_free_if_needed(&dbt);

    heap = malloc(4);
    CuAssertPtrNotNull(ct, heap);
    dbt_init(&dbt, heap, 4);
    dbt.flags = DB_DBT_USERCOPY;
    __dbt_userfree(&dbt, NULL, NULL);
    CuAssertTrue(ct, dbt.data == NULL);
    __dbt_userfree(&dbt, NULL, NULL);
    return 0;
}

int TestDbtBulkData(CuTest *ct)
{
    /* Deliberately misalign the payload and the native-endian metadata. */
    _Alignas(uint32_t) unsigned char buffer[65] = {0};
    struct db_dbt dbt;
    void *data;
    uint32_t len;

    dbt_init(&dbt, buffer + 1, 0);
    dbt.ulen = sizeof(buffer) - 1;
    void *cursor = db_multiple_write_init(&dbt);
    CuAssertPtrNotNull(ct, cursor);
    db_multiple_write_next(&cursor, &dbt, "abc", 3);
    CuAssertPtrNotNull(ct, cursor);
    db_multiple_write_next(&cursor, &dbt, "defg", 4);
    CuAssertPtrNotNull(ct, cursor);

    cursor = db_multiple_init(&dbt);
    db_multiple_next(&cursor, &dbt, &data, &len);
    CuAssertTrue(ct, len == 3 && data != NULL && memcmp(data, "abc", 3) == 0);
    db_multiple_next(&cursor, &dbt, &data, &len);
    CuAssertTrue(ct, len == 4 && data != NULL && memcmp(data, "defg", 4) == 0);
    db_multiple_next(&cursor, &dbt, &data, &len);
    CuAssertTrue(ct, cursor == NULL && data == NULL && len == 0);
    return 0;
}

int TestDbtBulkLimits(CuTest *ct)
{
    unsigned char buffer[16];
    unsigned char snapshot[sizeof(buffer)];
    struct db_dbt dbt;
    void *data;

    memset(buffer, 0, sizeof(buffer));
    dbt_init(&dbt, buffer, 0);
    dbt.ulen = sizeof(buffer);
    void *cursor = db_multiple_write_init(&dbt);
    CuAssertPtrNotNull(ct, cursor);

    memcpy(snapshot, buffer, sizeof(buffer));
    void *saved = cursor;
    db_multiple_reserve_next(&cursor, &dbt, &data, 5);
    CuAssertTrue(ct, data == NULL && cursor == saved);
    CuAssertTrue(ct, memcmp(snapshot, buffer, sizeof(buffer)) == 0);

    db_multiple_write_next(&cursor, &dbt, "abcd", 4);
    CuAssertPtrNotNull(ct, cursor);
    db_multiple_write_next(&cursor, &dbt, "x", 1);
    CuAssertTrue(ct, cursor == NULL);

    cursor = db_multiple_init(&dbt);
    uint32_t len;
    db_multiple_next(&cursor, &dbt, &data, &len);
    CuAssertTrue(ct, len == 4 && data != NULL && memcmp(data, "abcd", 4) == 0);
    db_multiple_next(&cursor, &dbt, &data, &len);
    CuAssertTrue(ct, cursor == NULL && data == NULL && len == 0);

    dbt.ulen = sizeof(uint32_t) - 1;
    CuAssertTrue(ct, db_multiple_write_init(&dbt) == NULL);
    return 0;
}

int TestDbtBulkKey(CuTest *ct)
{
    _Alignas(uint32_t) unsigned char buffer[97] = {0};
    struct db_dbt dbt;
    uint32_t keylen, len;
    void *key, *data;

    dbt_init(&dbt, buffer + 1, 0);
    dbt.ulen = sizeof(buffer) - 1;
    void *cursor = db_multiple_write_init(&dbt);
    db_multiple_key_write_next(&cursor, &dbt, "key", 3, "value", 5);
    CuAssertPtrNotNull(ct, cursor);
    db_multiple_key_write_next(&cursor, &dbt, "empty", 5, NULL, 0);
    CuAssertPtrNotNull(ct, cursor);

    cursor = db_multiple_init(&dbt);
    db_multiple_key_next(&cursor, &dbt, &key, &keylen, &data, &len);
    CuAssertTrue(ct, keylen == 3 && key != NULL && memcmp(key, "key", 3) == 0);
    CuAssertTrue(ct, len == 5 && data != NULL && memcmp(data, "value", 5) == 0);
    db_multiple_key_next(&cursor, &dbt, &key, &keylen, &data, &len);
    CuAssertTrue(ct, keylen == 5 && key != NULL && memcmp(key, "empty", 5) == 0);
    CuAssertTrue(ct, len == 0);
    db_multiple_key_next(&cursor, &dbt, &key, &keylen, &data, &len);
    CuAssertTrue(ct, cursor == NULL && key == NULL && data == NULL);
    CuAssertTrue(ct, keylen == 0 && len == 0);
    return 0;
}

int TestDbtBulkRecno(CuTest *ct)
{
    _Alignas(uint32_t) unsigned char buffer[65] = {0};
    struct db_dbt dbt;
    db_recno_t recno;
    uint32_t len;
    void *data;

    dbt_init(&dbt, buffer + 1, 0);
    dbt.ulen = sizeof(buffer) - 1;
    void *cursor = db_multiple_recno_write_init(&dbt);
    db_multiple_recno_write_next(&cursor, &dbt, 1, "xyz", 3);
    CuAssertPtrNotNull(ct, cursor);
    db_multiple_recno_write_next(&cursor, &dbt, UINT32_MAX, NULL, 0);
    CuAssertPtrNotNull(ct, cursor);

    cursor = db_multiple_init(&dbt);
    db_multiple_recno_next(&cursor, &dbt, &recno, &data, &len);
    CuAssertTrue(ct, recno == 1 && len == 3 && data != NULL && memcmp(data, "xyz", 3) == 0);
    db_multiple_recno_next(&cursor, &dbt, &recno, &data, &len);
    CuAssertTrue(ct, recno == UINT32_MAX && len == 0);
    db_multiple_recno_next(&cursor, &dbt, &recno, &data, &len);
    CuAssertTrue(ct, cursor == NULL && recno == 0 && data == NULL && len == 0);
    return 0;
}
