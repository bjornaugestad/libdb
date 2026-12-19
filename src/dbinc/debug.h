/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1998, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_DEBUG_H_
#define _DB_DEBUG_H_

#include <stdarg.h>

#if defined(__cplusplus)
extern "C" {
#endif

/*
 * When running with #DIAGNOSTIC defined, we smash memory and do memory
 * guarding with a special byte value.
 */
#define CLEAR_BYTE 0xdb
#define GUARD_BYTE 0xdc

/*
 * DB assertions.
 *
 * Use __STDC__ rather than STDC_HEADERS, the #e construct is ANSI C specific.
 */
#if defined(DIAGNOSTIC) && defined(__STDC__)
#define DB_ASSERT(env, e) ((e) ? (void)0 : __db_assert(env, #e, __FILE__, __LINE__))
#else
#define DB_ASSERT(env, e) NOP_STATEMENT
#endif


/*
 * Purify and other run-time tools complain about uninitialized reads/writes
 * of structure fields whose only purpose is padding, as well as when heap
 * memory that was never initialized is written to disk.
 */
#ifdef UMRW
#define UMRW_SET(v) (v) = 0
#else
#define UMRW_SET(v) NOP_STATEMENT
#endif

/*
 * Errors are in one of two areas: a Berkeley DB error, or a system-level
 * error.  We use db_strerror to translate the former and strerror_r to
 * translate the latter.
 */
typedef enum { DB_ERROR_NOT_SET = 0, DB_ERROR_SET = 1, DB_ERROR_SYSTEM = 2 } db_error_set_t;

/* Error output helpers are declared in common_ext.h. */
void __db_errcall(const DB_ENV *, int, db_error_set_t, const char *, va_list);
void __db_errfile(const DB_ENV *, int, db_error_set_t, const char *, va_list);

/*
 * Debugging macro to log operations.
 *	If DEBUG_WOP is defined, log operations that modify the database.
 *	If DEBUG_ROP is defined, log operations that read the database.
 *
 * D dbp
 * T txn
 * O operation (string)
 * K key
 * A data
 * F flags
 */
#define LOG_OP(C, T, O, K, A, F)                                                                   \
    {                                                                                              \
        DB_LSN __lsn;                                                                              \
        DBT __op;                                                                                  \
        if (DBC_LOGGING((C))) {                                                                    \
            memset(&__op, 0, sizeof(__op));                                                        \
            __op.data = O;                                                                         \
            __op.size = (uint32_t)strlen(O) + 1;                                                   \
            (void)__db_debug_log((C)->env, T, &__lsn, 0, &__op, (C)->dbp->log_filename->id, K, A,  \
                                 F);                                                               \
        }                                                                                          \
    }
#ifdef DEBUG_ROP
#define DEBUG_LREAD(C, T, O, K, A, F) LOG_OP(C, T, O, K, A, F)
#else
#define DEBUG_LREAD(C, T, O, K, A, F)
#endif
#ifdef DEBUG_WOP
#define DEBUG_LWRITE(C, T, O, K, A, F) LOG_OP(C, T, O, K, A, F)
#else
#define DEBUG_LWRITE(C, T, O, K, A, F)
#endif

/*
 * Hook for testing recovery at various places in the create/delete paths.
 * Hook for testing subdb locks.
 */
#if defined(CONFIG_TEST) && CONFIG_TEST
#define DB_TEST_SUBLOCKS(env, flags)                                                               \
    do {                                                                                           \
        if ((env)->test_abort == DB_TEST_SUBDB_LOCKS)                                              \
            (flags) |= DB_LOCK_NOWAIT;                                                             \
    } while (0)

#define DB_ENV_TEST_RECOVERY(env, val, ret, name)                                                  \
    do {                                                                                           \
        int __ret;                                                                                 \
        PANIC_CHECK((env));                                                                        \
        if ((env)->test_copy == (val)) {                                                           \
            /* COPY the FILE */                                                                    \
            if ((__ret = __db_testcopy((env), NULL, (name))) != 0)                                 \
                (ret) = __env_panic((env), __ret);                                                 \
        }                                                                                          \
        if ((env)->test_abort == (val)) {                                                          \
            /* ABORT the TXN */                                                                    \
            (env)->test_abort = 0;                                                                 \
            (ret) = EINVAL;                                                                        \
            goto db_tr_err;                                                                        \
        }                                                                                          \
    } while (0)

#define DB_TEST_RECOVERY(dbp, val, ret, name)                                                      \
    do {                                                                                           \
        ENV *__env = (dbp)->env;                                                                   \
        int __ret;                                                                                 \
        PANIC_CHECK(__env);                                                                        \
        if (__env->test_copy == (val)) {                                                           \
            /* Copy the file. */                                                                   \
            if (f_isset(((dbp))->flags, DB_AM_OPEN_CALLED) && (dbp)->mpf != NULL)                           \
                (void)__db_sync(dbp);                                                              \
            if ((__ret = __db_testcopy(__env, (dbp), (name))) != 0)                                \
                (ret) = __env_panic(__env, __ret);                                                 \
        }                                                                                          \
        if (__env->test_abort == (val)) {                                                          \
            /* Abort the transaction. */                                                           \
            __env->test_abort = 0;                                                                 \
            (ret) = EINVAL;                                                                        \
            goto db_tr_err;                                                                        \
        }                                                                                          \
    } while (0)

#define DB_TEST_RECOVERY_LABEL                                                                     \
db_tr_err:

#define DB_TEST_SET(field, val)                                                                    \
    do {                                                                                           \
        if (field == (val))                                                                        \
            goto db_tr_err;                                                                        \
    } while (0)

#define DB_TEST_WAIT(env, val)                                                                     \
    if ((val) != 0)                                                                                \
    __os_yield((env), (u_long)(val), 0)
#else
#define DB_TEST_SUBLOCKS(env, flags)
#define DB_ENV_TEST_RECOVERY(env, val, ret, name)
#define DB_TEST_RECOVERY(dbp, val, ret, name)
#define DB_TEST_RECOVERY_LABEL
#define DB_TEST_SET(env, val)
#define DB_TEST_WAIT(env, val)
#endif

#if defined(__cplusplus)
}
#endif
#endif /* !_DB_DEBUG_H_ */
