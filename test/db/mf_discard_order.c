#include "dbinc/db_dbt.h"
/*-
 * Copyright (c) 2026 libdb contributors.  All rights reserved.
 *
 * SPDX-License-Identifier: Sleepycat
 *
 * See the file LICENSE for redistribution information.
 */

/*
 * Regression test: a DB_TRUNCATE open discards a written MPOOLFILE.
 * Its hash bucket must be acquired before the mpool region latch.
 * Check that the truncated database is empty and usable.
 */
#include <sys/types.h>
#include <stdio.h>
#include <string.h>
#include "db.h"

int main(int argc, char *argv[])
{
    DB_ENV *env;
    struct db *dbp;
    DBC *c;
    struct db_dbt k, v;
    int i, n, ret;
    char kb[16];

    if (argc != 2) {
        fprintf(stderr, "usage: mf_discard_order home\n");
        return 2;
    }
    /* DB_TRUNCATE is refused with locking or transactions: mpool only. */
    if (db_env_create(&env, 0) != 0 || env->open(env, argv[1], DB_CREATE | DB_INIT_MPOOL, 0) != 0) {
        printf("VERDICT mf_discard_order FAIL env\n");
        return 1;
    }
    env->set_errfile(env, stdout);

    /* A written file with dirty pages, so the discard has a sync to do. */
    if (db_create(&dbp, env, 0) != 0 ||
        dbp->open(dbp, NULL, "one.db", NULL, DB_BTREE, DB_CREATE, 0600) != 0) {
        printf("VERDICT mf_discard_order FAIL create\n");
        return 1;
    }
    memset(&k, 0, sizeof(k));
    memset(&v, 0, sizeof(v));
    for (i = 0; i < 500; i++) {
        (void)snprintf(kb, sizeof(kb), "%06d", i);
        k.data = kb;
        k.size = 6;
        v.data = kb;
        v.size = 6;
        (void)dbp->put(dbp, NULL, &k, &v, 0);
    }
    (void)dbp->close(dbp, 0);

    /* The DB_TRUNCATE open: its probe discards the MPOOLFILE. */
    if (db_create(&dbp, env, 0) != 0) {
        printf("VERDICT mf_discard_order FAIL db_create\n");
        return 1;
    }
    ret = dbp->open(dbp, NULL, "one.db", NULL, DB_BTREE, DB_CREATE | DB_TRUNCATE, 0600);
    if (ret != 0) {
        printf("VERDICT mf_discard_order FAIL truncate-open %d (%s)\n", ret, db_strerror(ret));
        return 1;
    }
    k.data = "new";
    k.size = 3;
    v.data = "v";
    v.size = 1;
    ret = dbp->put(dbp, NULL, &k, &v, 0);
    n = 0;
    if (ret == 0 && dbp->cursor(dbp, NULL, &c, 0) == 0) {
        while (c->get(c, &k, &v, DB_NEXT) == 0)
            n++;
        (void)c->close(c);
    }
    (void)dbp->close(dbp, 0);
    (void)env->close(env, 0);
    if (ret != 0 || n != 1) {
        printf("VERDICT mf_discard_order FAIL put=%d rows=%d (want 0, 1)\n", ret, n);
        return 1;
    }
    printf("VERDICT mf_discard_order PASS truncate-open discarded the "
           "written file; 1 row after\n");
    return 0;
}
