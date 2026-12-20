#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db.h"
#include "CuTest.h"
#include "test_util.h"

int TestSetThreadCount(CuTest *ct)
{ /* SKIP */
/* Run this test only when hash is supported. */
#ifdef HAVE_HASH
    DB_ENV *dbenv;
    struct db *db;

    CuAssert(ct, "db_env_create", db_env_create(&dbenv, 0) == 0);

    dbenv->set_errpfx(dbenv, "TestSetThreadCount");
    CuAssert(ct, "set_thread_count", dbenv->set_thread_count(dbenv, 2) == 0);
    CuAssert(ct, "env->open",
             dbenv->open(dbenv, ".",
                         DB_CREATE | DB_INIT_LOCK | DB_INIT_LOG | DB_INIT_MPOOL | DB_INIT_TXN |
                             DB_PRIVATE | DB_THREAD,
                         0) == 0);

    CuAssert(ct, "db_create", db_create(&db, dbenv, 0) == 0);
    CuAssert(ct, "struct db->open",
             db->open(db, NULL, NULL, "TestSetThreadCount", DB_HASH, DB_CREATE, 0) == 0);

    db->close(db, 0);
    dbenv->close(dbenv, 0);
#else
    printf("TestSetThreadCount is not supported by the build.\n");
#endif /* HAVE_HASH */
    return 0;
}

/* The single-site replication group needs no network transport. */
static int lease_test_send(DB_ENV *dbenv, const struct db_dbt *control,
    const struct db_dbt *rec, const struct db_lsn *lsn, int eid, uint32_t flags)
{
    (void)dbenv;
    (void)control;
    (void)rec;
    (void)lsn;
    (void)eid;
    (void)flags;
    return 0;
}

int TestLeaseTableResize(CuTest *ct)
{
    const char *dir = "TESTDIR-lease";
    DB_ENV *dbenv;

    CuAssertIntEquals(ct, 0, setup_envdir(dir, 1));
    CuAssertIntEquals(ct, 0, db_env_create(&dbenv, 0));
    CuAssertIntEquals(ct, 0, dbenv->rep_set_transport(dbenv, 0, lease_test_send));
    CuAssertIntEquals(ct, 0, dbenv->rep_set_nsites(dbenv, 1));
    CuAssertIntEquals(ct, 0, dbenv->rep_set_config(dbenv, DB_REP_CONF_LEASE, 1));
    CuAssertIntEquals(ct, 0, dbenv->rep_set_timeout(dbenv, DB_REP_LEASE_TIMEOUT, 1000000));
    CuAssertIntEquals(ct, 0, dbenv->open(dbenv, dir,
        DB_CREATE | DB_PRIVATE | DB_INIT_LOCK | DB_INIT_LOG |
        DB_INIT_MPOOL | DB_INIT_TXN | DB_INIT_REP, 0));
    CuAssertIntEquals(ct, 0, dbenv->rep_start(dbenv, NULL, DB_REP_MASTER));

    struct __env *env = dbenv->env;
    REP *rep = env->env_rep_handle->region;
    REGINFO *infop = env->env_reginfo;
    CuAssertTrue(ct, rep->rep_lease_off != INVALID_ROFF);
    CuAssertTrue(ct, rep->rep_config_nsites == 1);
    CuAssertTrue(ct, infop->allocated != 0);

    /*
     * A private environment uses the heap-backed region allocator.
     * Cap it at its current allocation to force the resize to fail.
     * No replication threads are running in this test.
     */
    roff_t old_off = rep->rep_lease_off;
    size_t old_max = infop->max_alloc;
    infop->max_alloc = infop->allocated;
    int failed_ret = dbenv->rep_set_nsites(dbenv, 2);
    infop->max_alloc = old_max;

    int preserved = rep->rep_lease_off == old_off && rep->rep_config_nsites == 1;

    /* Once memory is available, resizing must work normally again. */
    int resize_ret = dbenv->rep_set_nsites(dbenv, 2);
    int resized = rep->rep_lease_off != INVALID_ROFF && rep->rep_config_nsites == 2;
    int restore_ret = dbenv->rep_set_nsites(dbenv, 1);
    int close_ret = dbenv->close(dbenv, 0);
    int cleanup_ret = teardown_envdir(dir);

    CuAssertIntEquals(ct, ENOMEM, failed_ret);
    CuAssert(ct, "failed resize must preserve the lease table and site count", preserved);
    CuAssertIntEquals(ct, 0, resize_ret);
    CuAssertTrue(ct, resized);
    CuAssertIntEquals(ct, 0, restore_ret);
    CuAssertIntEquals(ct, 0, close_ret);
    CuAssertIntEquals(ct, 0, cleanup_ret);
    return 0;
}
