#include "dbinc/db_dbt.h"
/*-
 * See the file LICENSE for redistribution information.
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "db.h"
#include "CuTest.h"
#include "test_util.h"

static const char test_dir[] = "TESTDIR-mpool";

enum { MPOOL_PAGE_SIZE = 512, MPOOL_PAGE_COUNT = 8, MPOOL_RECORD_COUNT = 1000 };
enum {
    MPOOL_RANDOM_FILES = 5,
    MPOOL_RANDOM_PAGES = 50,
    MPOOL_RANDOM_PINS = 10,
    MPOOL_RANDOM_ITERATIONS = 500
};

struct mpool_test {
    DB_ENV *env;
    struct db *db;
    DBC *cursor;
    DB_MPOOLFILE *file;
    void *page;
    DB_MPOOLFILE *random_files[MPOOL_RANDOM_FILES];
    DB_MPOOLFILE *random_pin_file;
    void *random_pins[MPOOL_RANDOM_PINS];
    int setup_ret;
};

static int close_resources(struct mpool_test *t)
{
    int ret = 0;
    int rc;

    for (int i = 0; i < MPOOL_RANDOM_PINS; i++) {
        if (t->random_pins[i] != NULL) {
            rc = t->random_pin_file->put(t->random_pin_file,
                t->random_pins[i], DB_PRIORITY_DEFAULT, 0);
            t->random_pins[i] = NULL;
            if (ret == 0)
                ret = rc;
        }
    }
    t->random_pin_file = NULL;
    for (int i = 0; i < MPOOL_RANDOM_FILES; i++) {
        if (t->random_files[i] != NULL) {
            rc = t->random_files[i]->close(t->random_files[i], 0);
            t->random_files[i] = NULL;
            if (ret == 0)
                ret = rc;
        }
    }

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
        struct db_dbt key = {0};
        struct db_dbt data = {0};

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
        struct db_dbt key = {0};
        struct db_dbt data = {0};

        CuAssertIntEquals(ct, 4, snprintf(value, sizeof(value), "%04d", i));
        CuAssertIntEquals(ct, 0,
            t->cursor->get(t->cursor, &key, &data, DB_NEXT));
        CuAssertTrue(ct, key.size == 4 && data.size == 4);
        CuAssertTrue(ct, memcmp(key.data, value, 4) == 0);
        CuAssertTrue(ct, memcmp(data.data, value, 4) == 0);
    }

#if defined(HAVE_MMAP) && defined(HAVE_STATISTICS)
    struct db_mpool_stat *stat = NULL;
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
    struct db_mpool_stat *stat = NULL;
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
    struct db_btree_stat *stat = NULL;
    CuAssertIntEquals(ct, 0, t->db->stat(t->db, NULL, &stat, 0));
    CuAssertPtrNotNull(ct, stat);
    actual = stat->bt_pagesize;
    free(stat);
    CuAssertTrue(ct, actual == 2048);
#endif

    finish_test(ct, t);
    return 0;
}

/* Local, reproducible PRNG; independent of the other tests. */
static uint32_t next_random(uint32_t *state, uint32_t limit)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return (*state >> 16) % limit;
}

static void fill_stamp(void *page, uint32_t stamp)
{
    memset(page, (int)(stamp & UINT32_C(255)), MPOOL_PAGE_SIZE);
    memcpy(page, &stamp, sizeof(stamp));
}

static void check_stamp(CuTest *ct, const void *page, uint32_t stamp)
{
    unsigned char expected[MPOOL_PAGE_SIZE];

    fill_stamp(expected, stamp);
    CuAssertTrue(ct, memcmp(page, expected, sizeof(expected)) == 0);
}

/* Initialize the backing file, or verify every byte after closing mpool. */
static void model_file(CuTest *ct, const char *path, const uint32_t *model,
    bool create)
{
    FILE *fp = fopen(path, create ? "wb" : "rb");
    bool ok = true;

    CuAssertPtrNotNullMsg(ct, path, fp);
    for (int i = 0; i < MPOOL_RANDOM_PAGES; i++) {
        unsigned char expected[MPOOL_PAGE_SIZE];

        fill_stamp(expected, model[i]);
        if (create) {
            if (fwrite(expected, 1, sizeof(expected), fp) != sizeof(expected)) {
                ok = false;
                break;
            }
        } else {
            unsigned char actual[MPOOL_PAGE_SIZE];

            if (fread(actual, 1, sizeof(actual), fp) != sizeof(actual) ||
                memcmp(actual, expected, sizeof(actual)) != 0) {
                ok = false;
                break;
            }
        }
    }

    if (!create && ok)
        ok = fgetc(fp) == EOF && !ferror(fp);

    /* CuTest assertions can longjmp; close the stream first. */
    int rc = fclose(fp);
    CuAssert(ct, path, ok);
    CuAssertIntEquals_Msg(ct, path, 0, rc);
}

static void put_random_pin(CuTest *ct, struct mpool_test *t, int slot)
{
    void *page = t->random_pins[slot];

    t->random_pins[slot] = NULL;
    CuAssertIntEquals(ct, 0,
        t->random_pin_file->put(t->random_pin_file, page,
            DB_PRIORITY_DEFAULT, 0));
}

/*
 * Port of test/tcl/memp001.tcl for private and file-backed environments.
 * Five 50-page files, 500 iterations, ten pins per iteration. Use distinct
 * page numbers within a batch because dirty gets take exclusive latches.
 *
 * The model records each page's expected contents. Check it on every get
 * and also compare all five backing files after sync and close.
 */
static int run_memp001(CuTest *ct, uint32_t flags, int ncache)
{
    struct mpool_test *t = get_context(ct);
    uint32_t model[MPOOL_RANDOM_FILES][MPOOL_RANDOM_PAGES];
    char names[MPOOL_RANDOM_FILES][32];
    char paths[MPOOL_RANDOM_FILES][64];
    uint32_t state = UINT32_C(12345);
    uint32_t stamp = 0;

    CuAssertIntEquals(ct, 0, db_env_create(&t->env, 0));
    CuAssertIntEquals(ct, 0,
        t->env->set_cachesize(t->env, 0, 400000, ncache));
    open_env(ct, t, flags);

#ifdef HAVE_STATISTICS
    struct db_mpool_stat *stat = NULL;
    CuAssertIntEquals(ct, 0, t->env->memp_stat(t->env, &stat, NULL, 0));
    CuAssertPtrNotNull(ct, stat);
    uint32_t actual_ncache = stat->st_ncache;
    free(stat);
    CuAssertTrue(ct, actual_ncache == (uint32_t)ncache);
#endif

    for (int i = 0; i < MPOOL_RANDOM_FILES; i++) {
        (void)snprintf(names[i], sizeof(names[i]), "memp001.%d", i);
        (void)snprintf(paths[i], sizeof(paths[i]), "%s/%s", test_dir, names[i]);

        for (int j = 0; j < MPOOL_RANDOM_PAGES; j++)
            model[i][j] = ++stamp;

        model_file(ct, paths[i], model[i], true);
        CuAssertIntEquals(ct, 0,
            t->env->memp_fcreate(t->env, &t->random_files[i], 0));
        DB_MPOOLFILE *file = t->random_files[i];
        CuAssertIntEquals(ct, 0,
            file->open(file, names[i], DB_CREATE, 0644, MPOOL_PAGE_SIZE));
    }

    for (int i = 0; i < MPOOL_RANDOM_ITERATIONS; i++) {
        uint32_t file_index = next_random(&state, MPOOL_RANDOM_FILES);
        DB_MPOOLFILE *file = t->random_files[file_index];
        bool used[MPOOL_RANDOM_PAGES] = {false};
        db_pgno_t pages[MPOOL_RANDOM_PINS];

        t->random_pin_file = file;

        /* Hold ten different dirty pages pinned at the same time. */
        for (int j = 0; j < MPOOL_RANDOM_PINS; j++) {
            db_pgno_t pgno;
            do {
                pgno = next_random(&state, MPOOL_RANDOM_PAGES);
            } while (used[pgno]);
            used[pgno] = true;
            pages[j] = pgno;

            CuAssertIntEquals(ct, 0,
                file->get(file, &pgno, NULL, DB_MPOOL_DIRTY,
                    &t->random_pins[j]));
            CuAssertPtrNotNull(ct, t->random_pins[j]);
            CuAssertTrue(ct, pgno == pages[j]);
            check_stamp(ct, t->random_pins[j], model[file_index][pgno]);
            model[file_index][pgno] = ++stamp;
            fill_stamp(t->random_pins[j], stamp);
        }

        /* Release and reacquire half the pages while the rest stay pinned. */
        for (int j = 0; j < MPOOL_RANDOM_PINS; j += 2) {
            db_pgno_t pgno = pages[j];

            put_random_pin(ct, t, j);
            CuAssertIntEquals(ct, 0,
                file->get(file, &pgno, NULL, 0, &t->random_pins[j]));
            CuAssertPtrNotNull(ct, t->random_pins[j]);
            CuAssertTrue(ct, pgno == pages[j]);
        }

        for (int j = 0; j < MPOOL_RANDOM_PINS; j++) {
            check_stamp(ct, t->random_pins[j], model[file_index][pages[j]]);
            put_random_pin(ct, t, j);
        }
        t->random_pin_file = NULL;
    }

    for (int i = 0; i < MPOOL_RANDOM_FILES; i++) {
        DB_MPOOLFILE *file = t->random_files[i];
        CuAssertIntEquals(ct, 0, file->sync(file));
    }
    CuAssertIntEquals(ct, 0, close_resources(t));

    for (int i = 0; i < MPOOL_RANDOM_FILES; i++)
        model_file(ct, paths[i], model[i], false);

    finish_test(ct, t);
    return 0;
}

int TestMpoolMemp001Shared(CuTest *ct)
{
    return run_memp001(ct, 0, 1);
}

int TestMpoolMemp001SharedMulti(CuTest *ct)
{
    return run_memp001(ct, 0, 3);
}

int TestMpoolMemp001Private(CuTest *ct)
{
    return run_memp001(ct, DB_PRIVATE, 1);
}

int TestMpoolMemp001PrivateMulti(CuTest *ct)
{
    return run_memp001(ct, DB_PRIVATE, 3);
}
