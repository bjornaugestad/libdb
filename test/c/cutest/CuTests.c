/*-
 * Copyright (c) 2026 libdb contributors.  All rights reserved.
 *
 * SPDX-License-Identifier: Sleepycat
 *
 * See the file LICENSE for redistribution information.
 */

/* This is auto-generated code. Edit at your own peril. */
#include <stdlib.h>
#include <string.h>
#include "CuTest.h"


static int RunChannelTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestChannel", TestChannelSuiteSetup, TestChannelSuiteTeardown);

    SUITE_ADD_TEST(suite, TestChannelFeature, TestChannelTestSetup, TestChannelTestTeardown);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunDbHotBackupTests(CuString *output)
{
    CuSuite *suite =
        CuSuiteNew("TestDbHotBackup", TestDbHotBackupSuiteSetup, TestDbHotBackupSuiteTeardown);

    SUITE_ADD_TEST(suite, TestDbHotBackupSimpleEnv, TestDbHotBackupTestSetup,
                   TestDbHotBackupTestTeardown);
    SUITE_ADD_TEST(suite, TestDbHotBackupPartitionDB, TestDbHotBackupTestSetup,
                   TestDbHotBackupTestTeardown);
    SUITE_ADD_TEST(suite, TestDbHotBackupMultiDataDir, TestDbHotBackupTestSetup,
                   TestDbHotBackupTestTeardown);
    SUITE_ADD_TEST(suite, TestDbHotBackupSetLogDir, TestDbHotBackupTestSetup,
                   TestDbHotBackupTestTeardown);
    SUITE_ADD_TEST(suite, TestDbHotBackupQueueDB, TestDbHotBackupTestSetup,
                   TestDbHotBackupTestTeardown);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunDbTunerTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestDbTuner", NULL, NULL);

    SUITE_ADD_TEST(suite, TestDbTuner, NULL, NULL);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunEncryptionTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestEncryption", NULL, NULL);

    SUITE_ADD_TEST(suite, TestNoEncryptedDb, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEncryptedDbFlag, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEncryptedDb, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEncryptedDbFlagAndDb, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEnvWithNoEncryption, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEnvWithEncryptedDbFlag, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEnvWithEncryptedDb, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEnvWithEncryptedDbFlagAndDb, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEncyptedEnv, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEncyptedEnvWithEncyptedDbFlag, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEncyptedEnvWithEncyptedDb, NULL, NULL);
    SUITE_ADD_TEST(suite, TestEncyptedEnvWithEncryptedDbFlagAndDb, NULL, NULL);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunEnvConfigTests(CuString *output)
{
    CuSuite *suite =
        CuSuiteNew("TestEnvConfig", TestEnvConfigSuiteSetup, TestEnvConfigSuiteTeardown);

    SUITE_ADD_TEST(suite, TestSetTxMax, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetLogMax, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetLogBufferSize, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetLogRegionSize, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestGetLockConflicts, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetLockDetect, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestLockMaxLocks, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestLockMaxLockers, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetLockMaxObjects, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetLockTimeout, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetTransactionTimeout, TestEnvConfigTestSetup,
                   TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestSetCachesize, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);
    SUITE_ADD_TEST(suite, TestConfigMpool, TestEnvConfigTestSetup, TestEnvConfigTestTeardown);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunEnvMethodTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestEnvMethod", NULL, NULL);

    SUITE_ADD_TEST(suite, TestSetThreadCount, NULL, NULL); /* SKIP */
    SUITE_ADD_TEST(suite, TestLeaseTableResize, NULL, NULL);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunKeyExistErrorReturnTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestKeyExistErrorReturn", NULL, NULL);

    SUITE_ADD_TEST(suite, TestKeyExistErrorReturn, NULL, NULL);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunMpoolTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestMpool", NULL, NULL);

    SUITE_ADD_TEST(suite, TestMpoolPageLifecycle, TestMpoolTestSetup, TestMpoolTestTeardown);
    SUITE_ADD_TEST(suite, TestMpoolMemp001Shared,
        TestMpoolTestSetup, TestMpoolTestTeardown);
    SUITE_ADD_TEST(suite, TestMpoolMemp001SharedMulti,
        TestMpoolTestSetup, TestMpoolTestTeardown);
    SUITE_ADD_TEST(suite, TestMpoolMemp001Private,
        TestMpoolTestSetup, TestMpoolTestTeardown);
    SUITE_ADD_TEST(suite, TestMpoolMemp001PrivateMulti,
        TestMpoolTestSetup, TestMpoolTestTeardown);
    SUITE_ADD_TEST(suite, TestMpoolMemp004, TestMpoolTestSetup, TestMpoolTestTeardown);
    SUITE_ADD_TEST(suite, TestMpoolMemp005, TestMpoolTestSetup, TestMpoolTestTeardown);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunPartialTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestPartial", TestPartialSuiteSetup, TestPartialSuiteTeardown);

    SUITE_ADD_TEST(suite, TestDbPartialGet, TestPartialTestSetup, TestPartialTestTeardown);
    SUITE_ADD_TEST(suite, TestDbPartialPGet, TestPartialTestSetup, TestPartialTestTeardown);
    SUITE_ADD_TEST(suite, TestCursorPartialGet, TestPartialTestSetup, TestPartialTestTeardown);
    SUITE_ADD_TEST(suite, TestCursorPartialPGet, TestPartialTestSetup, TestPartialTestTeardown);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunQueueTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestQueue", NULL, NULL);

    SUITE_ADD_TEST(suite, TestQueue, NULL, NULL);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunDbLsnTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestDbLsn", NULL, NULL);
    SUITE_ADD_TEST(suite, TestLsnSentinels, NULL, NULL);
    SUITE_ADD_TEST(suite, TestLsnOrder, NULL, NULL);
    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunDbDbtTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestDbDbt", NULL, NULL);
    SUITE_ADD_TEST(suite, TestDbtInit, NULL, NULL);
    SUITE_ADD_TEST(suite, TestDbtOwnership, NULL, NULL);
    SUITE_ADD_TEST(suite, TestDbtBulkData, NULL, NULL);
    SUITE_ADD_TEST(suite, TestDbtBulkLimits, NULL, NULL);
    SUITE_ADD_TEST(suite, TestDbtBulkKey, NULL, NULL);
    SUITE_ADD_TEST(suite, TestDbtBulkRecno, NULL, NULL);
    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunDbSeqRecordTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestDbSeqRecord", NULL, NULL);

    SUITE_ADD_TEST(suite, TestSeqRecordLayout, NULL, NULL);
    SUITE_ADD_TEST(suite, TestSeqRecordSwap, NULL, NULL);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunDbSequenceTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestDbSequence", NULL, NULL);

    SUITE_ADD_TEST(suite, TestSequenceReopen, NULL, TestDbSequenceTeardown);
    SUITE_ADD_TEST(suite, TestSequenceDescendingWrap, NULL, TestDbSequenceTeardown);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int RunDbPreplistTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestDbPreplist", NULL, NULL);

    SUITE_ADD_TEST(suite, TestPreplistRecover, NULL, TestDbPreplistTeardown);

    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

static int IntentionalFailure(CuTest *ct)
{
    CuFail(ct, "intentional failure");
    return 0;
}

static int TestFailureMessage(CuTest *ct)
{
    CuTest *inner = CuTestNew("intentional failure", IntentionalFailure, NULL, NULL);
    CuAssertPtrNotNull(ct, inner);
    CuTestRun(inner);
    int first_ok = inner->failed && inner->message != NULL &&
        strstr(inner->message, "intentional failure") != NULL;

    CuFail(inner, "replacement failure");
    int second_ok = inner->failed && inner->message != NULL &&
        strstr(inner->message, "replacement failure") != NULL;
    CuTestDelete(inner);

    CuAssertTrue(ct, first_ok);
    CuAssertTrue(ct, second_ok);
    return 0;
}

static int RunCuTestTests(CuString *output)
{
    CuSuite *suite = CuSuiteNew("TestCuTest", NULL, NULL);

    SUITE_ADD_TEST(suite, TestFailureMessage, NULL, NULL);
    CuSuiteRun(suite);
    CuSuiteSummary(suite, output);
    CuSuiteDetails(suite, output);
    int count = suite->failCount;
    CuSuiteDelete(suite);
    return count;
}

TestSuite g_suites[] = {
    {"TestCuTest", RunCuTestTests},
    {"TestDbPreplist", RunDbPreplistTests},
    {"TestDbSequence", RunDbSequenceTests},
    {"TestDbSeqRecord", RunDbSeqRecordTests},
    {"TestDbLsn", RunDbLsnTests},
    {"TestDbDbt", RunDbDbtTests},
    {"TestChannel", RunChannelTests},
    {"TestDbHotBackup", RunDbHotBackupTests},
    {"TestDbTuner", RunDbTunerTests},
    {"TestEncryption", RunEncryptionTests},
    {"TestEnvConfig", RunEnvConfigTests},
    {"TestEnvMethod", RunEnvMethodTests},
    {"TestKeyExistErrorReturn", RunKeyExistErrorReturnTests},
    {"TestMpool", RunMpoolTests},
    {"TestPartial", RunPartialTests},
    {"TestQueue", RunQueueTests},
    {"", NULL},
};
