#include <stddef.h>
#include <stdlib.h>
/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2012, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */
#ifndef CU_TEST_H
#define CU_TEST_H

#include <setjmp.h>

#define CUTEST_VERSION "CuTest 1.6"

/* CuString */

char *CuStrAlloc(int size);
char *CuStrCopy(const char *old);

#define CU_ALLOC(TYPE) ((TYPE *)malloc(sizeof(TYPE)))

#define HUGE_STRING_LEN 8192
#define STRING_MAX 256
#define STRING_INC 256

#define CU_FAIL_HEADER "INTERNAL TEST HARNESS FAILURE"

typedef struct {
    int length;
    int size;
    char *buffer;
} CuString;

void CuStringInit(CuString *str);
CuString *CuStringNew(void);
void CuStringRead(CuString *str, const char *path);
int CuStringAppend(CuString *str, const char *text, int dump);
int CuStringAppendChar(CuString *str, char ch, int dump);
int CuStringAppendFormat(CuString *str, int dump, const char *format, ...);
int CuStringInsert(CuString *str, const char *text, int pos, int dump);
int CuStringResize(CuString *str, int newSize);
void CuStringDelete(CuString *str);

/* CuTest */

typedef struct CuSuite CuSuite;
typedef struct CuTest CuTest;

typedef int (*TestFunction)(CuTest *);
typedef int (*TestSetupFunction)(CuTest *);
typedef int (*TestTeardownFunction)(CuTest *);
typedef int (*SuiteSetupFunction)(CuSuite *);
typedef int (*SuiteTeardownFunction)(CuSuite *);

struct CuTest {
    char *name;
    TestFunction function;
    int (*TestSetup)(CuTest *);
    int (*TestTeardown)(CuTest *);
    int failed;
    int ran;
    /*
     * TODO: Change message from a const char * to a CuString, so that
     *       test cases can add content.
     */
    const char *message;
    CuSuite *suite;
    jmp_buf *jumpBuf;
    void *context; /* For private use by individual test. */
};

void CuTestInit(CuTest *t, const char *name, TestFunction function, TestSetupFunction setup,
                TestTeardownFunction teardown);
CuTest *CuTestNew(const char *name, TestFunction function, TestSetupFunction setup,
                  TestTeardownFunction teardown);
void CuTestRun(CuTest *tc);
void CuTestDelete(CuTest *t);

int TestEnvConfigTestSetup(CuTest *);
int TestEnvConfigTestTeardown(CuTest *);

/* Internal versions of assert functions -- use the public versions */
void CuFail_Line(CuTest *tc, const char *file, int line, const char *message2, const char *message);
void CuAssert_Line(CuTest *tc, const char *file, int line, const char *message, int condition);
void CuAssertStrEquals_LineMsg(CuTest *tc, const char *file, int line, const char *message,
                               const char *expected, const char *actual);
void CuAssertIntEquals_LineMsg(CuTest *tc, const char *file, int line, const char *message,
                               int expected, int actual);
void CuAssertDblEquals_LineMsg(CuTest *tc, const char *file, int line, const char *message,
                               double expected, double actual, double delta);
void CuAssertPtrEquals_LineMsg(CuTest *tc, const char *file, int line, const char *message,
                               void *expected, void *actual);

/* public assert functions */

#define CuFail(tc, ms) CuFail_Line((tc), __FILE__, __LINE__, NULL, (ms))
#define CuAssert(tc, ms, cond) CuAssert_Line((tc), __FILE__, __LINE__, (ms), (cond))
#define CuAssertTrue(tc, cond) CuAssert_Line((tc), __FILE__, __LINE__, "assert failed", (cond))

#define CuAssertStrEquals(tc, ex, ac)                                                              \
    CuAssertStrEquals_LineMsg((tc), __FILE__, __LINE__, NULL, (ex), (ac))
#define CuAssertStrEquals_Msg(tc, ms, ex, ac)                                                      \
    CuAssertStrEquals_LineMsg((tc), __FILE__, __LINE__, (ms), (ex), (ac))
#define CuAssertIntEquals(tc, ex, ac)                                                              \
    CuAssertIntEquals_LineMsg((tc), __FILE__, __LINE__, NULL, (ex), (ac))
#define CuAssertIntEquals_Msg(tc, ms, ex, ac)                                                      \
    CuAssertIntEquals_LineMsg((tc), __FILE__, __LINE__, (ms), (ex), (ac))
#define CuAssertDblEquals(tc, ex, ac, dl)                                                          \
    CuAssertDblEquals_LineMsg((tc), __FILE__, __LINE__, NULL, (ex), (ac), (dl))
#define CuAssertDblEquals_Msg(tc, ms, ex, ac, dl)                                                  \
    CuAssertDblEquals_LineMsg((tc), __FILE__, __LINE__, (ms), (ex), (ac), (dl))
#define CuAssertPtrEquals(tc, ex, ac)                                                              \
    CuAssertPtrEquals_LineMsg((tc), __FILE__, __LINE__, NULL, (ex), (ac))
#define CuAssertPtrEquals_Msg(tc, ms, ex, ac)                                                      \
    CuAssertPtrEquals_LineMsg((tc), __FILE__, __LINE__, (ms), (ex), (ac))

#define CuAssertPtrNotNull(tc, p)                                                                  \
    CuAssert_Line((tc), __FILE__, __LINE__, "null pointer unexpected", (p != NULL))
#define CuAssertPtrNotNullMsg(tc, msg, p)                                                          \
    CuAssert_Line((tc), __FILE__, __LINE__, (msg), (p != NULL))

/* CuSuite */

#define MAX_TEST_CASES 1024

#define SUITE_ADD_TEST(SUITE, TEST, SETUP_FN, TEARDOWN_FN)                                         \
    CuSuiteAdd(SUITE, CuTestNew(#TEST, TEST, SETUP_FN, TEARDOWN_FN))

typedef struct {
    char *name;
    int (*fn)(CuString *);
} TestSuite;

struct CuSuite {
    const char *name;
    int count;
    CuTest *list[MAX_TEST_CASES];
    int failCount;

    int (*SuiteSetup)(CuSuite *);
    int (*SuiteTeardown)(CuSuite *);
    void *context; /* For private use by individual suite. */
};

void CuSuiteInit(CuSuite *testSuite, const char *name, SuiteSetupFunction setup,
                 SuiteTeardownFunction teardown);
CuSuite *CuSuiteNew(const char *name, SuiteSetupFunction setup, SuiteTeardownFunction teardown);
void CuSuiteDelete(CuSuite *testSuite);
void CuSuiteAdd(CuSuite *testSuite, CuTest *testCase);
void CuSuiteAddSuite(CuSuite *testSuite, CuSuite *testSuite2);
void CuSuiteRun(CuSuite *testSuite);
void CuSuiteSummary(CuSuite *testSuite, CuString *summary);
void CuSuiteDetails(CuSuite *testSuite, CuString *details);

/* Berkeley struct db extensions. */
int RunAllSuites(void);
int RunSuite(const char *suite);
int RunTest(const char *suite, const char *test);


int TestDbHotBackupTestTeardown(CuTest *ct);
int TestDbHotBackupSuiteSetup(CuSuite *suite __attribute__((unused)));
int TestDbHotBackupSuiteTeardown(CuSuite *suite __attribute__((unused)));
int TestDbHotBackupTestSetup(CuTest *ct);
int TestDbHotBackupSimpleEnv(CuTest *ct);

/* Test suite entry points. */
int TestChannelSuiteSetup(CuSuite *suite);
int TestChannelSuiteTeardown(CuSuite *suite);
int TestChannelTestSetup(CuTest *test);
int TestChannelTestTeardown(CuTest *test);
int TestChannelFeature(CuTest *ct);
int TestDbHotBackupPartitionDB(CuTest *ct);
int TestDbHotBackupMultiDataDir(CuTest *ct);
int TestDbHotBackupSetLogDir(CuTest *ct);
int TestDbHotBackupQueueDB(CuTest *ct);
int TestDbTuner(CuTest *ct);
int TestNoEncryptedDb(CuTest *ct);
int TestEncryptedDbFlag(CuTest *ct);
int TestEncryptedDb(CuTest *ct);
int TestEncryptedDbFlagAndDb(CuTest *ct);
int TestEnvWithNoEncryption(CuTest *ct);
int TestEnvWithEncryptedDbFlag(CuTest *ct);
int TestEnvWithEncryptedDb(CuTest *ct);
int TestEnvWithEncryptedDbFlagAndDb(CuTest *ct);
int TestEncyptedEnv(CuTest *ct);
int TestEncyptedEnvWithEncyptedDbFlag(CuTest *ct);
int TestEncyptedEnvWithEncyptedDb(CuTest *ct);
int TestEncyptedEnvWithEncryptedDbFlagAndDb(CuTest *ct);
int TestEnvConfigSuiteSetup(CuSuite *ct);
int TestEnvConfigSuiteTeardown(CuSuite *ct);
int TestSetTxMax(CuTest *ct);
int TestSetLogMax(CuTest *ct);
int TestSetLogBufferSize(CuTest *ct);
int TestSetLogRegionSize(CuTest *ct);
int TestGetLockConflicts(CuTest *ct);
int TestSetLockDetect(CuTest *ct);
int TestLockMaxLocks(CuTest *ct);
int TestLockMaxLockers(CuTest *ct);
int TestSetLockMaxObjects(CuTest *ct);
int TestSetLockTimeout(CuTest *ct);
int TestSetTransactionTimeout(CuTest *ct);
int TestSetCachesize(CuTest *ct);
int TestSetThreadCount(CuTest *ct); /* SKIP */
int TestLeaseTableResize(CuTest *ct);
int TestKeyExistErrorReturn(CuTest *ct);
int TestMpoolTestSetup(CuTest *ct);
int TestMpoolTestTeardown(CuTest *ct);
int TestMpoolPageLifecycle(CuTest *ct);
int TestMpoolMemp001Shared(CuTest *ct);
int TestMpoolMemp001SharedMulti(CuTest *ct);
int TestMpoolMemp001Private(CuTest *ct);
int TestMpoolMemp001PrivateMulti(CuTest *ct);
int TestMpoolMemp004(CuTest *ct);
int TestMpoolMemp005(CuTest *ct);
int TestPartialSuiteSetup(CuSuite *ct);
int TestPartialSuiteTeardown(CuSuite *ct);
int TestPartialTestSetup(CuTest *ct);
int TestPartialTestTeardown(CuTest *ct);
int TestDbPartialGet(CuTest *ct);
int TestDbPartialPGet(CuTest *ct);
int TestCursorPartialGet(CuTest *ct);
int TestCursorPartialPGet(CuTest *ct);
int TestQueue(CuTest *ct);
int TestLsnSentinels(CuTest *ct);
int TestLsnOrder(CuTest *ct);
int TestSeqRecordLayout(CuTest *ct);
int TestSeqRecordSwap(CuTest *ct);
int TestDbSequenceTeardown(CuTest *ct);
int TestSequenceReopen(CuTest *ct);
int TestSequenceDescendingWrap(CuTest *ct);
int TestDbPreplistTeardown(CuTest *ct);
int TestPreplistRecover(CuTest *ct);
int TestDbtInit(CuTest *ct);
int TestDbtOwnership(CuTest *ct);
int TestDbtBulkData(CuTest *ct);
int TestDbtBulkLimits(CuTest *ct);
int TestDbtBulkKey(CuTest *ct);
int TestDbtBulkRecno(CuTest *ct);

#endif /* CU_TEST_H */
