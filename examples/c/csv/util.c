#include "dbinc/db_dbt.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "csv.h"
#include "csv_local.h"
#include "csv_extern.h"

/*
 *	Display the primary database's data item.
 */
int
entry_print(void *data, size_t len, uint32_t field_count)
{
    uint32_t a, *offset;
    unsigned int i;
    char *raw;

    memcpy(&a, data, sizeof(uint32_t));
    printf("\tversion: %lu\n", (unsigned long)a);

    offset = (uint32_t *)data + 1;
    if (field_count == 0) {
        memcpy(&a, offset++, sizeof(uint32_t));
        printf("\tcolumn map: %lu fields: {%.*s}\n", (unsigned long)a,
            (int)(len - 2 * sizeof(uint32_t)),
            (uint8_t *)data + 2 * sizeof(uint32_t));
    } else {
        raw = (char *)(offset + (field_count + 1));
        for (i = 0; i < field_count; ++i) {
            memcpy(&a, &offset[i], sizeof(uint32_t));
            len = OFFSET_LEN(offset, i);
            printf("\toffset %4lu: len %4lu: {%.*s}\n",
                (unsigned long)offset[i],
                (unsigned long)len, (int)len, raw + a);
        }
    }

    return 0;
}

/*
 *	strtod(3) with error checking.
 */
int
strtod_err(char *input, double *valp)
{
    double val;
    char *end;

    /*
     * strtoul requires setting errno to detect errors.
     */
    errno = 0;
    val = strtod(input, &end);
    if (errno == ERANGE) {
        dbenv->err(dbenv, ERANGE, "%s", input);
        return 1;
    }
    if (input[0] == '\0' ||
        (end[0] != '\0' && end[0] != '\n' && !isspace(end[0]))) {
        dbenv->errx(dbenv,
            "%s: invalid floating point argument", input);
        return 1;
    }

    *valp = val;
    return 0;
}

/*
 *	strtoul(3) with error checking.
 */
int
strtoul_err(char *input, unsigned long *valp)
{
    unsigned long val;
    char *end;

    /*
     * strtoul requires setting errno to detect errors.
     */
    errno = 0;
    val = strtoul(input, &end, 10);
    if (errno == ERANGE) {
        dbenv->err(dbenv, ERANGE, "%s", input);
        return 1;
    }
    if (input[0] == '\0' ||
        (end[0] != '\0' && end[0] != '\n' && !isspace(end[0]))) {
        dbenv->errx(dbenv, "%s: invalid unsigned long argument", input);
        return 1;
    }

    *valp = val;
    return 0;
}

int
secondary_callback(struct db *db_arg, const struct db_dbt *key, const struct db_dbt *data, struct db_dbt *result)
{
    DbField *f;
    DbRecord record;
    void *faddr, *addr;

    /* Populate the field. */
    if (DbRecord_init(key, data, &record) != 0)
        return -1;

    f = db_arg->app_private;
    faddr = (uint8_t *)&record + f->offset;

    /*
     * If necessary, copy the field into separate memory.
     * Set up the result struct db_dbt.
     */
    switch (f->type) {
    case STRING:
        result->data = *(char **)faddr;
        result->size = (uint32_t)strlen(*(char **)faddr) + 1;
        break;
    case DOUBLE:
        if ((addr = malloc(sizeof(double))) == NULL)
            return -1;
        result->data = addr;
        result->size = sizeof(double);
        result->flags = DB_DBT_APPMALLOC;
        memcpy(addr, faddr, sizeof(double));
        break;
    case UNSIGNED_LONG:
        if ((addr = malloc(sizeof(unsigned long))) == NULL)
            return -1;
        result->data = addr;
        result->size = sizeof(unsigned long);
        result->flags = DB_DBT_APPMALLOC;
        memcpy(addr, faddr, sizeof(unsigned long));
        break;
    default:
    case NOTSET:
        abort();
        /* NOTREACHED */
    }

    return 0;
}

/*
 *	Compare two keys.
 */
int
compare_double(struct db *db_arg, const struct db_dbt *a_arg, const struct db_dbt *b_arg)
{
    double a, b;

    db_arg = db_arg;			/* Quiet compiler. */

    memcpy(&a, a_arg->data, sizeof(double));
    memcpy(&b, b_arg->data, sizeof(double));
    return (a > b ? 1 : ((a < b) ? -1 : 0));
}

/*
 *	Compare two keys.
 */
int
compare_ulong(struct db *db_arg, const struct db_dbt *a_arg, const struct db_dbt *b_arg)
{
    unsigned long a, b;

    db_arg = db_arg;			/* Quiet compiler. */

    memcpy(&a, a_arg->data, sizeof(unsigned long));
    memcpy(&b, b_arg->data, sizeof(unsigned long));
    return (a > b ? 1 : ((a < b) ? -1 : 0));
}

/*
 *	Compare two double.
 */
int
field_cmp_double(void *a, void *b, OPERATOR op)
{
    switch (op) {
    case GT:
        return (*(double *)a > *(double *)b);
    case GTEQ:
        return (*(double *)a >= *(double *)b);
    case LT:
        return (*(double *)a < *(double *)b);
    case LTEQ:
        return (*(double *)a <= *(double *)b);
    case NEQ:
        return (*(double *)a != *(double *)b);
    case EQ:
        return (*(double *)a == *(double *)b);
    case WC:
    case NWC:
        break;
    }

    abort();
    /* NOTREACHED */
}

/*
 *	Compare against regular expression.
 */
int
field_cmp_re(void *a, void *b, OPERATOR op)
{
    op = op;				/* Quiet compiler. */

    switch (op) {
#ifdef HAVE_WILDCARD_SUPPORT
    case WC:
        return (regexec(b, *(char **)a, 0, NULL, 0) == 0);
    case NWC:
        return (regexec(b, *(char **)a, 0, NULL, 0) != 0);
#else
    case WC:
    case NWC:
        a = a;
        b = b;				/* Quiet compiler. */
        /* FALLTHROUGH */
#endif
    case GT:
    case GTEQ:
    case LT:
    case LTEQ:
    case NEQ:
    case EQ:
        break;
    }

    abort();
    /* NOTREACHED */
}

/*
 *	Compare two strings.
 */
int
field_cmp_string(void *a, void *b, OPERATOR op)
{
    int v;

    v = strcasecmp(*(char **)a, b);
    switch (op) {
    case GT:
        return v > 0 ? 1 : 0;
    case GTEQ:
        return v >= 0 ? 1 : 0;
    case LT:
        return v < 0 ? 1 : 0;
    case LTEQ:
        return v <= 0 ? 1 : 0;
    case NEQ:
        return v ? 1 : 0;
    case EQ:
        return v ? 0 : 1;
    case WC:
    case NWC:
        break;
    }

    abort();
    /* NOTREACHED */
}

/*
 *	Compare two ulongs.
 */
int
field_cmp_ulong(void *a, void *b, OPERATOR op)
{
    switch (op) {
    case GT:
        return (*(unsigned long *)a > *(unsigned long *)b);
    case GTEQ:
        return (*(unsigned long *)a >= *(unsigned long *)b);
    case LT:
        return (*(unsigned long *)a < *(unsigned long *)b);
    case LTEQ:
        return (*(unsigned long *)a <= *(unsigned long *)b);
    case NEQ:
        return (*(unsigned long *)a != *(unsigned long *)b);
    case EQ:
        return (*(unsigned long *)a == *(unsigned long *)b);
    case WC:
    case NWC:
        break;
    }

    abort();
    /* NOTREACHED */
}
