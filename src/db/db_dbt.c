#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#include "dbinc/db_dbt.h"

void dbt_set(struct db_dbt *dbt, const void *data, size_t size)
{
    dbt->data = (void *)data;
    dbt->size = (uint32_t)size;
}

void dbt_init(struct db_dbt *dbt, const void *data, size_t size)
{
    memset(dbt, 0, sizeof(*dbt));
    dbt_set(dbt, data, size);
}

/* Free the callback-allocated buffer, if necessary. */
void dbt_free_if_needed(struct db_dbt *dbt)
{
    if ((dbt->flags & DB_DBT_APPMALLOC) != 0) {
        free(dbt->data);
        dbt->flags &= ~(uint32_t)DB_DBT_APPMALLOC;
    }
}

/*
 *	Free a copy of the user's data, if necessary.
 */
void __dbt_userfree(struct db_dbt *key, struct db_dbt *pkey, struct db_dbt *data)
{
    if (key != NULL && (key->flags & DB_DBT_USERCOPY) && key->data != NULL) {
        free(key->data);
        key->data = NULL;
    }
    if (pkey != NULL && (pkey->flags & DB_DBT_USERCOPY) && pkey->data != NULL) {
        free(pkey->data);
        pkey->data = NULL;
    }
    if (data != NULL && (data->flags & DB_DBT_USERCOPY) && data->data != NULL) {
        free(data->data);
        data->data = NULL;
    }
}

/*
 * Bulk DBTs store payloads from the beginning of the buffer and a table
 * of native-endian uint32_t words from the end. The cursor points at the
 * next entry (when reading) or the terminator (when writing).
 *
 * The words need not be aligned; use memcpy to access them.
 */
static uint32_t bulk_read_word(const uint8_t *p)
{
    uint32_t value;
    memcpy(&value, p, sizeof(value));
    return value;
}

static void bulk_write_word(uint8_t *p, uint32_t value)
{
    memcpy(p, &value, sizeof(value));
}

void *db_multiple_init(const struct db_dbt *dbt)
{
    if (dbt->data == NULL || dbt->ulen < sizeof(uint32_t))
        return NULL;
    return (uint8_t *)dbt->data + dbt->ulen - sizeof(uint32_t);
}

void db_multiple_next(void **pointer, const struct db_dbt *dbt, void **data, uint32_t *len)
{
    uint8_t *p = *pointer;

    *data = NULL;
    *len = 0;
    if (p == NULL || bulk_read_word(p) == UINT32_MAX) {
        *pointer = NULL;
        return;
    }

    uint32_t off = bulk_read_word(p);
    *len = bulk_read_word(p - sizeof(uint32_t));
    if (*len != 0 || off != 0)
        *data = (uint8_t *)dbt->data + off;
    *pointer = p - 2 * sizeof(uint32_t);
}

void db_multiple_key_next(void **pointer, const struct db_dbt *dbt, void **key,
    uint32_t *keylen, void **data, uint32_t *datalen)
{
    uint8_t *p = *pointer;

    *key = *data = NULL;
    *keylen = *datalen = 0;
    if (p == NULL || bulk_read_word(p) == UINT32_MAX) {
        *pointer = NULL;
        return;
    }

    *key = (uint8_t *)dbt->data + bulk_read_word(p);
    *keylen = bulk_read_word(p - sizeof(uint32_t));
    *data = (uint8_t *)dbt->data + bulk_read_word(p - 2 * sizeof(uint32_t));
    *datalen = bulk_read_word(p - 3 * sizeof(uint32_t));
    *pointer = p - 4 * sizeof(uint32_t);
}

void db_multiple_recno_next(void **pointer, const struct db_dbt *dbt, db_recno_t *recno,
    void **data, uint32_t *len)
{
    uint8_t *p = *pointer;

    *recno = 0;
    *data = NULL;
    *len = 0;
    if (p == NULL || bulk_read_word(p) == 0) {
        *pointer = NULL;
        return;
    }

    *recno = bulk_read_word(p);
    *data = (uint8_t *)dbt->data + bulk_read_word(p - sizeof(uint32_t));
    *len = bulk_read_word(p - 2 * sizeof(uint32_t));
    *pointer = p - 3 * sizeof(uint32_t);
}

static void *bulk_write_init(struct db_dbt *dbt, uint32_t terminator)
{
    uint8_t *p = db_multiple_init(dbt);
    dbt->flags |= DB_DBT_BULK;
    if (p != NULL)
        bulk_write_word(p, terminator);
    return p;
}

void *db_multiple_write_init(struct db_dbt *dbt)
{
    return bulk_write_init(dbt, UINT32_MAX);
}

void *db_multiple_recno_write_init(struct db_dbt *dbt)
{
    return bulk_write_init(dbt, 0);
}

/*
 * Find room for metadata, two payloads (one may be empty), and the
 * new terminator. On failure the cursor and buffer remain unchanged.
 */
static bool bulk_reserve_space(const void *pointer, const struct db_dbt *dbt,
    size_t words, size_t keylen, size_t datalen, uint32_t *off)
{
    if (pointer == NULL)
        return false;

    const uint8_t *p = pointer;
    const uint8_t *base = dbt->data;
    size_t capacity = (size_t)(p - base);
    size_t metadata = words * sizeof(uint32_t);
    if (capacity < metadata)
        return false;
    capacity -= metadata;

    size_t start = 0;
    if (p != db_multiple_init(dbt)) {
        uint32_t prevlen = bulk_read_word(p + sizeof(uint32_t));
        uint32_t prevoff = bulk_read_word(p + 2 * sizeof(uint32_t));
        if (prevoff > capacity || prevlen > capacity - prevoff)
            return false;
        start = (size_t)prevoff + prevlen;
    }

    if (keylen > capacity - start || datalen > capacity - start - keylen)
        return false;

    *off = (uint32_t)start;
    return true;
}

void db_multiple_reserve_next(void **pointer, struct db_dbt *dbt, void **data, size_t len)
{
    uint32_t off;
    *data = NULL;
    if (!bulk_reserve_space(*pointer, dbt, 2, 0, len, &off))
        return;

    uint8_t *p = *pointer;
    *data = (uint8_t *)dbt->data + off;
    bulk_write_word(p, off);
    bulk_write_word(p - sizeof(uint32_t), (uint32_t)len);
    p -= 2 * sizeof(uint32_t);
    bulk_write_word(p, UINT32_MAX);
    *pointer = p;
}

void db_multiple_write_next(void **pointer, struct db_dbt *dbt, const void *data, size_t len)
{
    void *dest;
    db_multiple_reserve_next(pointer, dbt, &dest, len);
    if (dest == NULL)
        *pointer = NULL;
    else if (len != 0)
        memcpy(dest, data, len);
}

void db_multiple_key_reserve_next(void **pointer, struct db_dbt *dbt, void **key,
    size_t keylen, void **data, size_t datalen)
{
    uint32_t off;
    *key = *data = NULL;
    if (!bulk_reserve_space(*pointer, dbt, 4, keylen, datalen, &off))
        return;

    uint8_t *p = *pointer;
    *key = (uint8_t *)dbt->data + off;
    bulk_write_word(p, off);
    bulk_write_word(p - sizeof(uint32_t), (uint32_t)keylen);

    off += (uint32_t)keylen;
    *data = (uint8_t *)dbt->data + off;
    bulk_write_word(p - 2 * sizeof(uint32_t), off);
    bulk_write_word(p - 3 * sizeof(uint32_t), (uint32_t)datalen);
    p -= 4 * sizeof(uint32_t);
    bulk_write_word(p, UINT32_MAX);
    *pointer = p;
}

void db_multiple_key_write_next(void **pointer, struct db_dbt *dbt, const void *key,
    size_t keylen, const void *data, size_t datalen)
{
    void *destkey, *destdata;
    db_multiple_key_reserve_next(pointer, dbt, &destkey, keylen, &destdata, datalen);
    if (destkey == NULL) {
        *pointer = NULL;
        return;
    }
    if (keylen != 0)
        memcpy(destkey, key, keylen);
    if (datalen != 0)
        memcpy(destdata, data, datalen);
}

void db_multiple_recno_reserve_next(void **pointer, struct db_dbt *dbt, db_recno_t recno,
    void **data, size_t len)
{
    uint32_t off;
    *data = NULL;
    if (!bulk_reserve_space(*pointer, dbt, 3, 0, len, &off))
        return;

    uint8_t *p = *pointer;
    *data = (uint8_t *)dbt->data + off;
    bulk_write_word(p, recno);
    bulk_write_word(p - sizeof(uint32_t), off);
    bulk_write_word(p - 2 * sizeof(uint32_t), (uint32_t)len);
    p -= 3 * sizeof(uint32_t);
    bulk_write_word(p, 0);
    *pointer = p;
}

void db_multiple_recno_write_next(void **pointer, struct db_dbt *dbt, db_recno_t recno,
    const void *data, size_t len)
{
    void *dest;
    db_multiple_recno_reserve_next(pointer, dbt, recno, &dest, len);
    if (dest == NULL)
        *pointer = NULL;
    else if (len != 0)
        memcpy(dest, data, len);
}
