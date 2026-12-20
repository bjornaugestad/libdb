#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2011, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */
/*
 * Test combination of DB_DBT_PARTIAL and flags in struct db->get, struct db->pget,
 * DBcursor->get, DBcursor->pget.
 *
 * TestPartial.c
 */
#include <sys/types.h>

#include <string.h>

#include "db.h"
#include "CuTest.h"
#include "test_util.h"

const char *dbName = "TestPartial.db";
const char *sdbName = "TestPartialSec.db";

int expected = EINVAL;

/* Test utilities declaration */
static void CheckDbPartial(CuTest *, struct db *, int, uint32_t, int);
static void CheckCursorPartial(CuTest *, struct db *, int, uint32_t, int);
static int CloseDb(struct db *);
static int Getkeystring(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *);
static void OpenDb(CuTest *, struct db *, struct db **, const char *, DBTYPE, uint32_t);
static void PopulateDb(CuTest *, struct db *, uint32_t, uint32_t);

int TestPartialSuiteSetup(CuSuite *ct __attribute__((unused)))
{
    return 0;
}

int TestPartialSuiteTeardown(CuSuite *ct __attribute__((unused)))
{
    return 0;
}

int TestPartialTestSetup(CuTest *ct __attribute__((unused)))
{
    remove(dbName);
    remove(sdbName);
    return 0;
}

int TestPartialTestTeardown(CuTest *ct __attribute__((unused)))
{
    remove(dbName);
    remove(sdbName);
    return 0;
}

/* Test cases */
int TestDbPartialGet(CuTest *ct)
{
/* Run this test only when queue is supported. */
#ifdef HAVE_QUEUE
    struct db *pdb;

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, 0);
    PopulateDb(ct, pdb, 100, 1);
    CheckDbPartial(ct, pdb, 0, 0, expected);
    CheckDbPartial(ct, pdb, 0, DB_GET_BOTH, expected);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, DB_RECNUM);
    PopulateDb(ct, pdb, 100, 1);
    CheckDbPartial(ct, pdb, 0, DB_SET_RECNO, 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);

    OpenDb(ct, NULL, &pdb, dbName, DB_QUEUE, 0);
    PopulateDb(ct, pdb, 100, 1);
    CheckDbPartial(ct, pdb, 0, DB_CONSUME, 0);
    CheckDbPartial(ct, pdb, 0, DB_CONSUME_WAIT, 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);
#else
    printf("TestDbPartialGet is not supported by the build.\n");
#endif /* HAVE_QUEUE */

    return 0;
}

int TestDbPartialPGet(CuTest *ct)
{
    struct db *pdb, *sdb;

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, 0);
    OpenDb(ct, pdb, &sdb, sdbName, DB_BTREE, 0);
    PopulateDb(ct, pdb, 100, 1);
    CheckDbPartial(ct, sdb, 1, 0, expected);
    CheckDbPartial(ct, sdb, 1, DB_GET_BOTH, expected);
    CuAssert(ct, "struct db->close", CloseDb(sdb) == 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);
    CuAssert(ct, "remove()", remove(sdbName) == 0);

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, 0);
    OpenDb(ct, pdb, &sdb, sdbName, DB_BTREE, DB_RECNUM);
    PopulateDb(ct, pdb, 100, 1);
    CheckDbPartial(ct, sdb, 1, DB_SET_RECNO, 0);
    CuAssert(ct, "struct db->close", CloseDb(sdb) == 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);
    CuAssert(ct, "remove()", remove(sdbName) == 0);

    /* DB_CONSUME makes no sense on a secondary index, so no test. */

    return 0;
}

int TestCursorPartialGet(CuTest *ct)
{
    struct db *pdb;

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, 0);
    PopulateDb(ct, pdb, 100, 1);
    CheckCursorPartial(ct, pdb, 0, DB_GET_BOTH, expected);
    CheckCursorPartial(ct, pdb, 0, DB_GET_BOTH_RANGE, expected);
    CheckCursorPartial(ct, pdb, 0, DB_SET, expected);
    CheckCursorPartial(ct, pdb, 0, DB_SET_RANGE, 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, DB_RECNUM);
    PopulateDb(ct, pdb, 100, 1);
    CheckCursorPartial(ct, pdb, 0, DB_GET_RECNO, 0);
    CheckCursorPartial(ct, pdb, 0, DB_SET_RECNO, 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, DB_DUP);
    PopulateDb(ct, pdb, 100, 3);
    CheckCursorPartial(ct, pdb, 0, DB_CURRENT, 0);
    CheckCursorPartial(ct, pdb, 0, DB_FIRST, 0);
    CheckCursorPartial(ct, pdb, 0, DB_LAST, 0);
    CheckCursorPartial(ct, pdb, 0, DB_NEXT, 0);
    CheckCursorPartial(ct, pdb, 0, DB_NEXT_DUP, 0);
    CheckCursorPartial(ct, pdb, 0, DB_NEXT_NODUP, 0);
    CheckCursorPartial(ct, pdb, 0, DB_PREV, 0);
    CheckCursorPartial(ct, pdb, 0, DB_PREV_DUP, 0);
    CheckCursorPartial(ct, pdb, 0, DB_PREV_NODUP, 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);

    return 0;
}

int TestCursorPartialPGet(CuTest *ct)
{
    struct db *pdb, *sdb;

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, 0);
    OpenDb(ct, pdb, &sdb, sdbName, DB_BTREE, 0);
    PopulateDb(ct, pdb, 100, 1);
    CheckCursorPartial(ct, sdb, 1, DB_GET_BOTH, expected);
    CheckCursorPartial(ct, sdb, 1, DB_GET_BOTH_RANGE, expected);
    CheckCursorPartial(ct, sdb, 1, DB_SET, expected);
    CheckCursorPartial(ct, sdb, 1, DB_SET_RANGE, 0);
    CuAssert(ct, "struct db->close", CloseDb(sdb) == 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);
    CuAssert(ct, "remove()", remove(sdbName) == 0);

    OpenDb(ct, NULL, &pdb, dbName, DB_BTREE, 0);
    OpenDb(ct, pdb, &sdb, sdbName, DB_BTREE, DB_RECNUM);
    PopulateDb(ct, pdb, 100, 1);
    CheckCursorPartial(ct, sdb, 1, DB_SET_RECNO, 0);
    CuAssert(ct, "struct db->close", CloseDb(sdb) == 0);
    CuAssert(ct, "struct db->close", CloseDb(pdb) == 0);
    CuAssert(ct, "remove()", remove(dbName) == 0);
    CuAssert(ct, "remove()", remove(sdbName) == 0);

    return 0;
}

/* Test utilities */
static void CheckDbPartial(CuTest *ct, struct db *dbp, int isSec, uint32_t flags, int value)
{
    struct db_dbt key, data, pkey;
    char kstr[10], dstr[14];
    uint32_t indx = 5, dupindx = 0;
    db_recno_t rid = 5;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));
    memset(&pkey, 0, sizeof(struct db_dbt));
    memset(kstr, 0, 10);
    memset(dstr, 0, 14);

    key.doff = 2;
    key.dlen = 1;
    key.flags = DB_DBT_PARTIAL;
    if (flags == DB_CONSUME || flags == DB_CONSUME_WAIT || flags == DB_SET_RECNO) {
        if (flags == DB_SET_RECNO) {
            key.data = &rid;
            key.size = sizeof(db_recno_t);
        }
    } else if (flags == DB_GET_BOTH || flags == 0) {
        memcpy(kstr, &indx, sizeof(uint32_t));
        memcpy(kstr + 4, "hello", 5);
        key.data = kstr;
        key.size = 10;
        if (flags == DB_GET_BOTH) {
            if (isSec == 0) {
                memcpy(dstr, kstr, 9);
                memcpy(dstr + 9, &dupindx, sizeof(uint32_t));
                data.data = dstr;
                data.size = 14;
            } else {
                pkey.data = kstr;
                pkey.size = 10;
            }
        }
    } else {
        fprintf(stderr, "Invalid test flags: %d\n", flags);
        return;
    }

    if (isSec == 0) {
        CuAssert(ct, "struct db->get", dbp->get(dbp, NULL, &key, &data, flags) == value);
        if (value == 0)
            CuAssert(ct, "Partial struct db_dbt size", key.size == key.dlen);
    } else {
        CuAssert(ct, "struct db->pget", dbp->pget(dbp, NULL, &key, &pkey, &data, flags) == value);
        if (value == 0)
            CuAssert(ct, "Partial struct db_dbt size", key.size == key.dlen);

        /* Partial pkey is always invalid. */
        pkey.doff = 1;
        pkey.dlen = 2;
        pkey.flags = DB_DBT_PARTIAL;
        CuAssert(ct, "struct db->pget", dbp->pget(dbp, NULL, &key, &pkey, &data, flags) == expected);
    }
}

static void CheckCursorPartial(CuTest *ct, struct db *dbp, int isSec, uint32_t flags, int value)
{
    struct db_dbt key, data, pkey;
    DBC *cursor = NULL;
    char kstr[10], dstr[14];
    uint32_t indx = 5, dupindx = 0;
    db_recno_t rid = 5;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));
    memset(&pkey, 0, sizeof(struct db_dbt));
    memset(kstr, 0, 10);
    memcpy(kstr, &indx, sizeof(uint32_t));
    memcpy(kstr + 4, "hello", 5);
    memset(dstr, 0, 14);
    memcpy(dstr, kstr, 9);
    memcpy(dstr + 9, &dupindx, sizeof(uint32_t));

    CuAssert(ct, "struct db->cursor", dbp->cursor(dbp, NULL, &cursor, 0) == 0);

    key.doff = 2;
    key.dlen = 1;
    key.flags = DB_DBT_PARTIAL;
    if (flags == DB_SET_RECNO) {
        key.data = &rid;
        key.size = sizeof(db_recno_t);
    } else if (flags == DB_GET_BOTH || flags == DB_GET_BOTH_RANGE || flags == DB_SET ||
               flags == DB_SET_RANGE) {
        key.data = kstr;
        key.size = 10;
        if (flags == DB_GET_BOTH || flags == DB_GET_BOTH_RANGE) {
            if (isSec == 0) {
                data.data = dstr;
                data.size = 14;
            } else {
                pkey.data = kstr;
                pkey.size = 10;
            }
        }
    } else if (flags == DB_CURRENT || flags == DB_GET_RECNO || flags == DB_NEXT ||
               flags == DB_NEXT_DUP || flags == DB_NEXT_NODUP) {
        CuAssert(ct, "DBC->get", cursor->get(cursor, &key, &data, DB_FIRST) == 0);
    } else if (flags == DB_PREV || flags == DB_PREV_DUP || flags == DB_PREV_NODUP) {
        CuAssert(ct, "DBC->get", cursor->get(cursor, &key, &data, DB_LAST) == 0);
    } else {
        if (flags != DB_FIRST && flags != DB_LAST) {
            fprintf(stderr, "Invalid test flags: %d\n", flags);
            return;
        }
    }

    if (isSec == 0) {
        CuAssert(ct, "DBC->get", cursor->get(cursor, &key, &data, flags) == value);
        if (value == 0)
            CuAssert(ct, "Partial struct db_dbt size", key.size == key.dlen);
    } else {
        CuAssert(ct, "DBC->pget", cursor->pget(cursor, &key, &pkey, &data, flags) == value);
        if (value == 0)
            CuAssert(ct, "Partial struct db_dbt size", key.size == key.dlen);

        /* Partial pkey is always invalid. */
        pkey.doff = 1;
        pkey.dlen = 2;
        pkey.flags = DB_DBT_PARTIAL;
        CuAssert(ct, "DBC->pget", cursor->pget(cursor, &key, &pkey, &data, flags) == expected);
    }

    cursor->close(cursor);
}

static int CloseDb(struct db *dbp)
{
    return dbp->close(dbp, 0);
}

static void OpenDb(CuTest *ct, struct db *ldbp, struct db **dbpp, const char *dbName, DBTYPE type,
                   uint32_t openFlags)
{
    struct db *dbp = NULL;

    CuAssert(ct, "db_create", db_create(&dbp, NULL, 0) == 0);
    dbp->set_errcall(dbp, NULL);
    CuAssert(ct, "struct db->set_flags", dbp->set_flags(dbp, openFlags) == 0);
    if (type == DB_QUEUE)
        CuAssert(ct, "struct db->set_re_len", dbp->set_re_len(dbp, ldbp == NULL ? 14 : 10) == 0);
    CuAssert(ct, "struct db->open", dbp->open(dbp, NULL, dbName, NULL, type, DB_CREATE, 0) == 0);
    if (ldbp != NULL)
        CuAssert(ct, "struct db->associate", ldbp->associate(ldbp, NULL, dbp, Getkeystring, 0) == 0);
    *dbpp = dbp;
}

static int Getkeystring(struct db *secondary __attribute__((unused)), const struct db_dbt *pkey, const struct db_dbt *pdata, struct db_dbt *skey)
{
    memset(skey, 0, sizeof(struct db_dbt));
    skey->data = pdata->data;
    skey->size = pkey->size;
    return 0;
}

static void PopulateDb(CuTest *ct, struct db *db, uint32_t nkeys, uint32_t ndups)
{
    struct db_dbt key, data;
    char kstr[10], dstr[14];
    DBTYPE type;
    uint32_t i, j;

    memset(&key, 0, sizeof(struct db_dbt));
    memset(&data, 0, sizeof(struct db_dbt));
    memset(kstr, 0, 10);
    memcpy(kstr + 4, "hello", 5);
    memset(dstr, 0, 14);

    CuAssert(ct, "struct db->get_type", db->get_type(db, &type) == 0);

    for (i = 1; i <= nkeys; i++) {
        key.data = kstr;
        if (type == DB_BTREE || type == DB_HASH) {
            memcpy(kstr, &i, sizeof(uint32_t));
            key.size = 10;
        } else {
            memcpy(kstr, &i, sizeof(uint32_t));
            key.size = sizeof(db_recno_t);
        }
        for (j = 0; j < ndups; j++) {
            memcpy(dstr, kstr, 9);
            memcpy(dstr + 9, &j, sizeof(uint32_t));
            data.data = dstr;
            data.size = 14;

            CuAssert(ct, "struct db->put", db->put(db, NULL, &key, &data, 0) == 0);
        }
    }
}
