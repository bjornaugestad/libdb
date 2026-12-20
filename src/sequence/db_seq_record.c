/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates. All rights reserved.
 */

#include "dbinc/db_seq_record.h"

#include <stddef.h>

static void swap_bytes(void *data, size_t size)
{
    unsigned char *p = data;

    for (size_t i = 0; i < size / 2; ++i) {
        unsigned char tmp = p[i];
        p[i] = p[size - 1 - i];
        p[size - 1 - i] = tmp;
    }
}

void db_seq_record_swap(struct db_seq_record *record)
{
    swap_bytes(&record->seq_version, sizeof(record->seq_version));
    swap_bytes(&record->flags, sizeof(record->flags));
    swap_bytes(&record->seq_value, sizeof(record->seq_value));
    swap_bytes(&record->seq_max, sizeof(record->seq_max));
    swap_bytes(&record->seq_min, sizeof(record->seq_min));
}
