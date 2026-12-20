#include "dbinc/db_dbt.h"
#include <stdint.h>
/*-
 * Copyright (c) 2026 libdb contributors.  All rights reserved.
 *
 * SPDX-License-Identifier: Sleepycat
 *
 * See the file LICENSE for redistribution information.
 */

/*
 * Regression test for SSI deadlock with one lock partition.
 * The lock, transaction and log regions share renv->mtx_regenv.
 * The SSI path must not acquire the same mutex twice when
 * lk_partitions is 1. Exercise both one and four partitions and
 * require successful completion, with a timeout on the one-partition
 * case. Also test mutexes belonging to two independent environments.
 */
#include "db_config.h"

#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "db_int.h"
#include "dbinc/mp.h"

#define HOME_PREFIX "LOCK_ORDER_CHECK"
#define NSEED 400
/*
 * Seconds to wait for the subject arm.  Generous: the arm does a few hundred
 * puts before the interesting acquisition, and a loaded machine must not turn
 * a PASS into a spurious "HUNG".
 */
#define SUBJECT_TIMEOUT 60

static int ck(int ret, const char *what, int line)
{
    if (ret != 0) {
        fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, line, what, db_strerror(ret));
        exit(3);
    }
    return ret;
}
#define CK(call) ck((call), #call, __LINE__)

/*
 *	Form one SSI rw-antidependency: a serializable reader leaves a SIREAD
 *	marker on a key, then a writer write-locks that same key.  The writer's
 *	__lock_get_internal walks sh_obj->sireaders, finds the marker, and takes
 *	TXN_SYSTEM_LOCK to record the edge.  That acquisition is the subject.
 *
 *	DB_TXN_SERIALIZABLE is essential.  Plain DB_TXN_SNAPSHOT arms none of
 *	the rw-antidependency tracking (txn.c:319-322), so a probe written with
 *	DB_TXN_SNAPSHOT alone passes at every partition count and proves nothing.
 */
static void workload(uint32_t nparts)
{
    DB_ENV *env;
    struct db *db;
    DB_TXN *seed, *rdr, *wtr;
    struct db_dbt key, data;
    char home[64];
    int i, k, v;

    (void)snprintf(home, sizeof(home), "%s_%lu", HOME_PREFIX, (unsigned long)nparts);
    {
        char cmd[256];
        (void)snprintf(cmd, sizeof(cmd), "find %s -type f -delete 2>/dev/null; mkdir -p %s", home,
                       home);
        (void)system(cmd);
    }

    CK(db_env_create(&env, 0));
    CK(env->set_lk_partitions(env, nparts));
    env->set_errfile(env, stderr);
    env->set_errpfx(env, "lock_order_check");
    CK(env->open(env, home,
                 DB_CREATE | DB_INIT_LOCK | DB_INIT_LOG | DB_INIT_MPOOL | DB_INIT_TXN |
                     DB_MULTIVERSION,
                 0644));

    CK(db_create(&db, env, 0));
    CK(db->open(db, NULL, "lo.db", NULL, DB_BTREE, DB_CREATE | DB_AUTO_COMMIT | DB_MULTIVERSION,
                0644));

    memset(&key, 0, sizeof(key));
    memset(&data, 0, sizeof(data));
    key.data = &k;
    key.size = sizeof(k);

    /* Seed enough keys that the read and write keys are real records. */
    CK(env->txn_begin(env, NULL, &seed, 0));
    for (i = 0; i < NSEED; i++) {
        k = i;
        v = 0;
        data.data = &v;
        data.size = sizeof(v);
        CK(db->put(db, seed, &key, &data, 0));
    }
    CK(seed->commit(seed, 0));

    /* Reader: serializable snapshot read -> leaves a SIREAD marker. */
    CK(env->txn_begin(env, NULL, &rdr, DB_TXN_SNAPSHOT | DB_TXN_SERIALIZABLE));
    k = 0;
    v = -1;
    data.data = &v;
    data.ulen = sizeof(v);
    data.flags = DB_DBT_USERMEM;
    CK(db->get(db, rdr, &key, &data, 0));
    data.flags = 0;

    /* Writer: write-locks the same key.  This is the acquisition. */
    CK(env->txn_begin(env, NULL, &wtr, DB_TXN_SNAPSHOT | DB_TXN_SERIALIZABLE));
    k = 0;
    v = 1;
    data.data = &v;
    data.size = sizeof(v);
    CK(db->put(db, wtr, &key, &data, 0));

    (void)wtr->abort(wtr);
    (void)rdr->abort(rdr);
    CK(db->close(db, 0));
    CK(env->close(env, 0));
}

/*
 * Mutex indices are relative to an environment's mutex region. Two
 * environments can hold different mutexes with the same index.
 */
static DB_ENV *two_env_open(const char *tag)
{
    DB_ENV *dbenv;
    char cmd[512], home[256];

    (void)snprintf(home, sizeof(home), "%s_2ENV_%s_%lu", HOME_PREFIX, tag, (unsigned long)getpid());
    (void)snprintf(cmd, sizeof(cmd), "mkdir -p %s", home);
    if (system(cmd) != 0)
        exit(3);
    CK(db_env_create(&dbenv, 0));
    CK(dbenv->open(dbenv, home,
                   DB_CREATE | DB_INIT_LOCK | DB_INIT_LOG | DB_INIT_MPOOL | DB_INIT_TXN, 0));
    return dbenv;
}

static int two_env(void)
{
    DB_ENV *a, *b;
    db_mutex_t ma, mb;

    a = two_env_open("A");
    b = two_env_open("B");
    ma = ((DB_MPOOL *)a->env->mp_handle)->reginfo[0].mtx_alloc;
    mb = ((DB_MPOOL *)b->env->mp_handle)->reginfo[0].mtx_alloc;
    if (ma != mb) {
        /* The arm has no teeth unless the indices collide. */
        printf("two-env: mpool latch indices differ (%lu, %lu)\n", (unsigned long)ma,
               (unsigned long)mb);
        exit(4);
    }
    if ((ma) != MUTEX_INVALID && mutex_lock(a->env, ma, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if ((mb) != MUTEX_INVALID && mutex_lock(b->env, mb, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    if ((mb) != MUTEX_INVALID && mutex_unlock(b->env, mb) != 0)
        return DB_RUNRECOVERY;
    if ((ma) != MUTEX_INVALID && mutex_unlock(a->env, ma) != 0)
        return DB_RUNRECOVERY;
    CK(b->close(b, 0));
    CK(a->close(a, 0));
    return 0;
}

int main(int argc, char **argv)
{
    pid_t pid;
    int status, fails, waited;

    /*
     * Child mode: run one arm and let it die however it dies.  argv[1] is
     * the partition count.
     */
    if (argc == 3 && strcmp(argv[1], "--arm") == 0) {
        if (strcmp(argv[2], "2env") == 0) {
            if (two_env() != 0)
                return 1;
        } else
            workload((uint32_t)atoi(argv[2]));
        printf("ARM_COMPLETED\n");
        return 0;
    }

    fails = 0;

    /* ---- CONTROL: lk_partitions=4 must complete. ---- */
    if ((pid = fork()) == 0) {
        execl(argv[0], argv[0], "--arm", "4", (char *)NULL);
        _exit(127);
    }
    (void)waitpid(pid, &status, 0);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        printf("PASS (control): lk_partitions=4 completed\n");
    else {
        printf("FAIL (control): lk_partitions=4 status 0x%x\n", status);
        fails++;
    }

    /* ---- SUBJECT: lk_partitions=1 must complete without deadlock. ---- */
    if ((pid = fork()) == 0) {
        execl(argv[0], argv[0], "--arm", "1", (char *)NULL);
        _exit(127);
    }
    /* Bound the wait in case the SSI self-deadlock regresses. */
    for (waited = 0; waited < SUBJECT_TIMEOUT; waited++) {
        if (waitpid(pid, &status, WNOHANG) == pid)
            break;
        (void)sleep(1);
    }
    if (waited >= SUBJECT_TIMEOUT) {
        (void)kill(pid, SIGKILL);
        (void)waitpid(pid, &status, 0);
        printf("FAIL: lk_partitions=1 HUNG for %ds\n", SUBJECT_TIMEOUT);
        fails++;
    } else if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        printf("PASS: lk_partitions=1 completed cleanly\n");
    else {
        printf("FAIL: lk_partitions=1 status 0x%x\n", status);
        fails++;
    }

    /* ---- TWO-ENV: latches in different environments never conflict. */
    if ((pid = fork()) == 0) {
        execl(argv[0], argv[0], "--arm", "2env", (char *)NULL);
        _exit(127);
    }
    (void)waitpid(pid, &status, 0);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        printf("PASS (two-env): both mutexes acquired and released\n");
    else {
        printf("FAIL (two-env): status 0x%x\n", status);
        fails++;
    }

    printf("%s: lock_order_check\n", fails == 0 ? "PASS" : "FAIL");
    return fails == 0 ? 0 : 1;
}
