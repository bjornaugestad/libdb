/*-
 * See the file LICENSE for redistribution information.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "db.h"
#include "CuTest.h"
#include "test_util.h"

static const char test_dir[] = "TESTDIR-mpool";

enum { MPOOL_PAGE_SIZE = 512, MPOOL_PAGE_COUNT = 8, MPOOL_RECORD_COUNT = 1000 };

struct mpool_test {
    DB_ENV *env;
    DB *db;
    DBC *cursor;
    DB_MPOOLFILE *file;
    void *page;
    int setup_ret;
};

static int close_resources(struct mpool_test *t)
{
    int ret = 0;
    int rc;

    if (t->page != NULL) {
        rc = t->file->put(t->file, t->page, DB_PRIORITY_DEFAULT, 0);
        t->page = NULL;
        if (ret == 0)
            ret = rc;
    }
    if (t->file != NULL) {
        rc = t->file->close(t->file, 0);
        t->file = NULL;
        if (ret == 0)
            ret = rc;
    }
    if (t->cursor != NULL) {
        rc = t->cursor->close(t->cursor);
        t->cursor = NULL;
        if (ret == 0)
            ret = rc;
    }
    if (t->db != NULL) {
        rc = t->db->close(t->db, 0);
        t->db = NULL;
        if (ret == 0)
            ret = rc;
    }
    if (t->env != NULL) {
        rc = t->env->close(t->env, 0);
        t->env = NULL;
        if (ret == 0)
            ret = rc;
    }
    return ret;
}

int TestMpoolTestSetup(CuTest *ct)
{
    struct mpool_test *t = calloc(1, sizeof(*t));

    ct->context = t;
    if (t == NULL)
        return ENOMEM;
    t->setup_ret = setup_envdir(test_dir, 1);
    return t->setup_ret;
}

int TestMpoolTestTeardown(CuTest *ct)
{
    struct mpool_test *t = ct->context;

    if (t != NULL) {
        (void)close_resources(t);
        (void)teardown_envdir(test_dir);
        free(t);
    }
    ct->context = NULL;
    return 0;
}

static struct mpool_test *get_context(CuTest *ct)
{
    struct mpool_test *t = ct->context;

    /* The CuTest runner does not inspect the setup return value. */
    CuAssertPtrNotNull(ct, t);
    CuAssertIntEquals(ct, 0, t->setup_ret);
    return t;
}

static void open_env(CuTest *ct, struct mpool_test *t, uint32_t flags)
{
    CuAssertIntEquals(ct, 0,
        t->env->open(t->env, test_dir, DB_CREATE | DB_INIT_MPOOL | flags,
            0644));
}

static void finish_test(CuTest *ct, struct mpool_test *t)
{
    CuAssertIntEquals(ct, 0, close_resources(t));
    CuAssertIntEquals(ct, 0, teardown_envdir(test_dir));
}

static void put_page(CuTest *ct, struct mpool_test *t)
{
    void *page = t->page;

    t->page = NULL;
    CuAssertIntEquals(ct, 0,
        t->file->put(t->file, page, DB_PRIORITY_DEFAULT, 0));
}

static void check_page(CuTest *ct, const void *page, int value)
{
    unsigned char expected[MPOOL_PAGE_SIZE];

    memset(expected, value, sizeof(expected));
    CuAssertTrue(ct, memcmp(page, expected, sizeof(expected)) == 0);
}

/* Direct DB_MPOOLFILE API characterization, independent of Btree. */
int TestMpoolPageLifecycle(CuTest *ct)
{
    struct mpool_test *t = get_context(ct);
    db_pgno_t pages[MPOOL_PAGE_COUNT];
    db_pgno_t pgno, last;

    CuAssertIntEquals(ct, 0, db_env_create(&t->env, 0));
    open_env(ct, t, DB_PRIVATE);
    CuAssertIntEquals(ct, 0, t->env->memp_fcreate(t->env, &t->file, 0));
    CuAssertIntEquals(ct, 0,
        t->file->open(t->file, "pages", DB_CREATE, 0644, MPOOL_PAGE_SIZE));

    for (int i = 0; i < MPOOL_PAGE_COUNT; i++) {
        pgno = 0;
        CuAssertIntEquals(ct, 0,
            t->file->get(t->file, &pgno, NULL, DB_MPOOL_NEW, &t->page));
        CuAssertPtrNotNull(ct, t->page);
        pages[i] = pgno;
        if (i != 0)
            CuAssertTrue(ct, pages[i] == pages[i - 1] + 1);
        memset(t->page, i + 1, MPOOL_PAGE_SIZE);
        put_page(ct, t);
    }

    last = 0;
    CuAssertIntEquals(ct, 0,
        t->file->get(t->file, &last, NULL, DB_MPOOL_LAST, &t->page));
    CuAssertPtrNotNull(ct, t->page);
    CuAssertTrue(ct, last == pages[MPOOL_PAGE_COUNT - 1]);
    check_page(ct, t->page, MPOOL_PAGE_COUNT);
    put_page(ct, t);

    pgno = pages[0];
    CuAssertIntEquals(ct, 0,
        t->file->get(t->file, &pgno, NULL, DB_MPOOL_DIRTY, &t->page));
    CuAssertPtrNotNull(ct, t->page);
    check_page(ct, t->page, 1);
    memset(t->page, 42, MPOOL_PAGE_SIZE);
    put_page(ct, t);
    CuAssertIntEquals(ct, 0, t->file->sync(t->file));
    CuAssertIntEquals(ct, 0, close_resources(t));

    /* A fresh private environment cannot satisfy reads from the old cache. */
    CuAssertIntEquals(ct, 0, db_env_create(&t->env, 0));
    open_env(ct, t, DB_PRIVATE);
    CuAssertIntEquals(ct, 0, t->env->memp_fcreate(t->env, &t->file, 0));
    CuAssertIntEquals(ct, 0,
        t->file->open(t->file, "pages", 0, 0644, MPOOL_PAGE_SIZE));

    for (int i = 0; i < MPOOL_PAGE_COUNT; i++) {
        pgno = pages[i];
        CuAssertIntEquals(ct, 0,
            t->file->get(t->file, &pgno, NULL, 0, &t->page));
        CuAssertPtrNotNull(ct, t->page);
        CuAssertTrue(ct, pgno == pages[i]);
        check_page(ct, t->page, i == 0 ? 42 : i + 1);
        put_page(ct, t);
    }

    finish_test(ct, t);
    return 0;
}

/*
 * Port of test/tcl/memp004.tcl.
 * Use generated keys instead of the external dictionary.
 */
int TestMpoolMemp004(CuTest *ct)
{
    struct mpool_test *t = get_context(ct);
    char value[16];

    CuAssertIntEquals(ct, 0, db_env_create(&t->env, 0));
    open_env(ct, t, DB_PRIVATE);
    CuAssertIntEquals(ct, 0, db_create(&t->db, t->env, 0));
    CuAssertIntEquals(ct, 0,
        t->db->open(t->db, NULL, "memp004.db", NULL, DB_BTREE,
            DB_CREATE, 0644));

    for (int i = 0; i < MPOOL_RECORD_COUNT; i++) {
        DBT key = {0};
        DBT data = {0};

        CuAssertIntEquals(ct, 4, snprintf(value, sizeof(value), "%04d", i));
        key.data = data.data = value;
        key.size = data.size = 4;
        CuAssertIntEquals(ct, 0, t->db->put(t->db, NULL, &key, &data, 0));
    }
    CuAssertIntEquals(ct, 0, close_resources(t));

    CuAssertIntEquals(ct, 0, db_env_create(&t->env, 0));
    open_env(ct, t, 0);
    CuAssertIntEquals(ct, 0, db_create(&t->db, t->env, 0));
    CuAssertIntEquals(ct, 0,
        t->db->open(t->db, NULL, "memp004.db", NULL, DB_BTREE,
            DB_RDONLY, 0));
    CuAssertIntEquals(ct, 0, t->db->cursor(t->db, NULL, &t->cursor, 0));

    for (int i = 0; i < 500; i++) {
        DBT key = {0};
        DBT data = {0};

        CuAssertIntEquals(ct, 4, snprintf(value, sizeof(value), "%04d", i));
        CuAssertIntEquals(ct, 0,
            t->cursor->get(t->cursor, &key, &data, DB_NEXT));
        CuAssertTrue(ct, key.size == 4 && data.size == 4);
        CuAssertTrue(ct, memcmp(key.data, value, 4) == 0);
        CuAssertTrue(ct, memcmp(data.data, value, 4) == 0);
    }

#if defined(HAVE_MMAP) && defined(HAVE_STATISTICS)
    DB_MPOOL_STAT *stat = NULL;
    CuAssertIntEquals(ct, 0, t->env->memp_stat(t->env, &stat, NULL, 0));
    CuAssertPtrNotNull(ct, stat);
    uint32_t mapped = stat->st_map;
    free(stat);
    CuAssertTrue(ct, mapped >= 500);
#endif

    finish_test(ct, t);
    return 0;
}

static void check_mpool_pagesize(CuTest *ct, DB_ENV *env, uint32_t expected)
{
    uint32_t actual;

    CuAssertIntEquals(ct, 0, env->get_mp_pagesize(env, &actual));
    CuAssertTrue(ct, actual == expected);
#ifdef HAVE_STATISTICS
    DB_MPOOL_STAT *stat = NULL;
    CuAssertIntEquals(ct, 0, env->memp_stat(env, &stat, NULL, 0));
    CuAssertPtrNotNull(ct, stat);
    actual = stat->st_pagesize;
    free(stat);
    CuAssertTrue(ct, actual == expected);
#endif
}

/* Port of test/tcl/memp005.tcl. */
int TestMpoolMemp005(CuTest *ct)
{
    struct mpool_test *t = get_context(ct);
    uint32_t actual;

    CuAssertIntEquals(ct, 0, db_env_create(&t->env, 0));
    CuAssertIntEquals(ct, 0, t->env->set_mp_pagesize(t->env, 1024));
    open_env(ct, t, 0);
    check_mpool_pagesize(ct, t->env, 1024);

    CuAssertIntEquals(ct, 0, db_create(&t->db, t->env, 0));
    CuAssertIntEquals(ct, 0, t->db->set_pagesize(t->db, 2048));
    CuAssertIntEquals(ct, 0,
        t->db->open(t->db, NULL, "memp005.db", NULL, DB_BTREE,
            DB_CREATE, 0644));

    check_mpool_pagesize(ct, t->env, 1024);
    CuAssertIntEquals(ct, 0, t->db->get_pagesize(t->db, &actual));
    CuAssertTrue(ct, actual == 2048);
#ifdef HAVE_STATISTICS
    DB_BTREE_STAT *stat = NULL;
    CuAssertIntEquals(ct, 0, t->db->stat(t->db, NULL, &stat, 0));
    CuAssertPtrNotNull(ct, stat);
    actual = stat->bt_pagesize;
    free(stat);
    CuAssertTrue(ct, actual == 2048);
#endif

    finish_test(ct, t);
    return 0;
}
