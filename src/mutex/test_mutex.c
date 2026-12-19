#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * Standalone mutex tester for Berkeley struct __db mutexes.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"


#include <sys/wait.h>

typedef pid_t os_pid_t;

/*
 * There's only one mutex implementation that can't support thread-level
 * locking: UNIX/fcntl mutexes.
 *
 * The general Berkeley struct __db library configuration doesn't look for the POSIX
 * pthread functions, with one exception -- pthread_yield.
 *
 * Use these two facts to decide if we're going to build with or without
 * threads.
 */
#if !defined(HAVE_MUTEX_FCNTL) && defined(HAVE_PTHREAD_YIELD)
#define MUTEX_THREAD_TEST 1

#include <pthread.h>

typedef pthread_t os_thread_t;

#define os_thread_create(thrp, attr, func, arg) pthread_create((thrp), (attr), (func), (arg))
#define os_thread_join(thr, statusp) pthread_join((thr), (statusp))
#define os_thread_self() pthread_self()
#endif /* HAVE_PTHREAD_YIELD */

#define OS_BAD_PID ((pid_t) - 1)

#define TESTDIR "TESTDIR" /* Working area */
#define MT_FILE "TESTDIR/mutex.file"
#define MT_FILE_QUIT "TESTDIR/mutex.file.quit"

/*
 * The backing data layout:
 *	TM[1]			per-thread mutex array lock
 *	TM[nthreads]		per-thread mutex array
 *	TM[maxlocks]		per-lock mutex array
 */
typedef struct {
    db_mutex_t mutex; /* Mutex. */
    unsigned long id;        /* Holder's ID. */
    unsigned int wakeme;     /* Request to awake. */
} TM;

DB_ENV *dbenv; /* Backing environment */
ENV *env;
size_t len; /* Backing data chunk size. */

uint8_t *gm_addr; /* Global mutex */
uint8_t *lm_addr; /* Locker mutexes */
uint8_t *tm_addr; /* Thread mutexes */

#ifdef MUTEX_THREAD_TEST
os_thread_t *kidsp; /* Locker threads */
os_thread_t wakep;  /* Wakeup thread */
#endif

#if   MUTEX_THREAD_TEST
unsigned int nprocs = 5;   /* -p: Processes. */
unsigned int nthreads = 4; /* -t: Threads. */
#else
unsigned int nprocs = 20;  /* -p: Processes. */
unsigned int nthreads = 1; /* -t: Threads. */
#endif

unsigned int maxlocks = 20;  /* -l: Backing locks. */
unsigned int nlocks = 10000; /* -n: Locks per process. */
int verbose;          /* -v: Verbosity. */

const char *progname;

void data_off(uint8_t *, DB_FH *);
void data_on(uint8_t **, uint8_t **, uint8_t **, DB_FH **, int);
int locker_start(unsigned long);
int locker_wait(void);
pid_t os_spawn(const char *, char *const[]);
int os_wait(pid_t *, unsigned int);
void *run_lthread(void *);
void *run_wthread(void *);
pid_t spawn_proc(unsigned long, char *, char *);
void tm_env_close(void);
int tm_env_init(void);
void tm_mutex_destroy(void);
void tm_mutex_init(void);
void tm_mutex_stats(void);
int usage(void);
int wakeup_start(unsigned long);
int wakeup_wait(void);

int main(argc, argv)
int argc;
char *argv[];
{
    enum { LOCKER, WAKEUP, PARENT } rtype;
    extern int optind;
    extern char *optarg;
    pid_t wakeup_pid, *pids;
    unsigned long id;
    unsigned int i;
    DB_FH *fhp, *map_fhp;
    int ch, err;
    char *p, *tmpath, cmd[1024];

    if ((progname = __db_rpath(argv[0])) == NULL)
        progname = argv[0];
    else
        ++progname;

    rtype = PARENT;
    id = 0;
    tmpath = argv[0];
    while ((ch = getopt(argc, argv, "l:n:p:T:t:v")) != EOF)
        switch (ch) {
        case 'l':
            maxlocks = (unsigned int)atoi(optarg);
            break;
        case 'n':
            nlocks = (unsigned int)atoi(optarg);
            break;
        case 'p':
            nprocs = (unsigned int)atoi(optarg);
            break;
        case 't':
            if ((nthreads = (unsigned int)atoi(optarg)) == 0)
                nthreads = 1;
#if !defined(MUTEX_THREAD_TEST)
            if (nthreads != 1) {
                fprintf(stderr,
                        "%s: thread support not available or not compiled for this platform.\n",
                        progname);
                return EXIT_FAILURE;
            }
#endif
            break;
        case 'T':
            if (!memcmp(optarg, "locker", sizeof("locker") - 1))
                rtype = LOCKER;
            else if (!memcmp(optarg, "wakeup", sizeof("wakeup") - 1))
                rtype = WAKEUP;
            else
                return (usage());
            if ((p = strchr(optarg, '=')) == NULL)
                return (usage());
            id = (unsigned long)atoi(p + 1);
            break;
        case 'v':
            verbose = 1;
            break;
        case '?':
        default:
            return (usage());
        }
    argc -= optind;
    argv += optind;

    /*
     * If we're not running a multi-process test, we should be running
     * a multi-thread test.
     */
    if (nprocs == 1 && nthreads == 1) {
        fprintf(stderr, "%s: running in a single process requires multiple threads\n", progname);
        return EXIT_FAILURE;
    }

    len = sizeof(TM) * (1 + nthreads * nprocs + maxlocks);

    /*
     * In the multi-process test, the parent spawns processes that exec
     * the original binary, ending up here.  Each process joins the struct __db
     * environment separately and then calls the supporting function.
     */
    if (rtype == LOCKER || rtype == WAKEUP) {
        __os_yield(env, 3, 0); /* Let everyone catch up. */
        /* Initialize random numbers. */
        srand((unsigned int)time(NULL) % (unsigned int)getpid());

        if (tm_env_init() != 0) /* Join the environment. */
            exit(EXIT_FAILURE);
        /* Join the backing data. */
        data_on(&gm_addr, &tm_addr, &lm_addr, &map_fhp, 0);
        if (verbose)
            printf("Backing file: global (%#lx), threads (%#lx), locks (%#lx)\n", (unsigned long)gm_addr,
                   (unsigned long)tm_addr, (unsigned long)lm_addr);

        if ((rtype == LOCKER ? locker_start(id) : wakeup_start(id)) != 0)
            exit(EXIT_FAILURE);
        if ((rtype == LOCKER ? locker_wait() : wakeup_wait()) != 0)
            exit(EXIT_FAILURE);

        data_off(gm_addr, map_fhp); /* Detach from backing data. */

        tm_env_close(); /* Detach from environment. */

        exit(EXIT_SUCCESS);
    }

    /*
     * The following code is only executed by the original parent process.
     *
     * Clean up from any previous runs.
     */
    snprintf(cmd, sizeof(cmd), "rm -rf %s", TESTDIR);
    (void)system(cmd);
    snprintf(cmd, sizeof(cmd), "mkdir %s", TESTDIR);
    (void)system(cmd);

    printf("%s: %u processes, %u threads/process, %u lock requests from %u locks\n", progname,
           nprocs, nthreads, nlocks, maxlocks);
    printf("%s: backing data %lu bytes\n", progname, (unsigned long)len);

    if (tm_env_init() != 0) /* Create the environment. */
        exit(EXIT_FAILURE);
    /* Create the backing data. */
    data_on(&gm_addr, &tm_addr, &lm_addr, &map_fhp, 1);
    if (verbose)
        printf("backing data: global (%#lx), threads (%#lx), locks (%#lx)\n", (unsigned long)gm_addr,
               (unsigned long)tm_addr, (unsigned long)lm_addr);

    tm_mutex_init(); /* Initialize mutexes. */

    if (nprocs > 1) { /* Run the multi-process test. */
        /* Allocate array of locker process IDs. */
        if ((pids = calloc(nprocs, sizeof(pid_t))) == NULL) {
            fprintf(stderr, "%s: %s\n", progname, strerror(errno));
            goto fail;
        }

        /* Spawn locker processes and threads. */
        for (i = 0; i < nprocs; ++i) {
            if ((pids[i] = spawn_proc(id, tmpath, "locker")) == OS_BAD_PID) {
                fprintf(stderr, "%s: failed to spawn a locker\n", progname);
                goto fail;
            }
            id += nthreads;
        }

        /* Spawn wakeup process/thread. */
        if ((wakeup_pid = spawn_proc(id, tmpath, "wakeup")) == OS_BAD_PID) {
            fprintf(stderr, "%s: failed to spawn waker\n", progname);
            goto fail;
        }
        ++id;

        /* Wait for all lockers to exit. */
        if ((err = os_wait(pids, nprocs)) != 0) {
            fprintf(stderr, "%s: locker wait failed with %d\n", progname, err);
            goto fail;
        }

        /* Signal wakeup process to exit. */
        if ((err = __os_open(env, MT_FILE_QUIT, 0, DB_OSO_CREATE, 0664, &fhp)) != 0) {
            fprintf(stderr, "%s: open %s\n", progname, db_strerror(err));
            goto fail;
        }
        (void)__os_closehandle(env, fhp);

        /* Wait for wakeup process/thread. */
        if ((err = os_wait(&wakeup_pid, 1)) != 0) {
            fprintf(stderr, "%s: %lu: exited %d\n", progname, (unsigned long)wakeup_pid, err);
            goto fail;
        }
    } else { /* Run the single-process test. */
        /* Spawn locker threads. */
        if (locker_start(0) != 0)
            goto fail;

        /* Spawn wakeup thread. */
        if (wakeup_start(nthreads) != 0)
            goto fail;

        /* Wait for all lockers to exit. */
        if (locker_wait() != 0)
            goto fail;

        /* Signal wakeup process to exit. */
        if ((err = __os_open(env, MT_FILE_QUIT, 0, DB_OSO_CREATE, 0664, &fhp)) != 0) {
            fprintf(stderr, "%s: open %s\n", progname, db_strerror(err));
            goto fail;
        }
        (void)__os_closehandle(env, fhp);

        /* Wait for wakeup thread. */
        if (wakeup_wait() != 0)
            goto fail;
    }

    tm_mutex_stats();   /* Display run statistics. */
    tm_mutex_destroy(); /* Destroy mutexes. */

    data_off(gm_addr, map_fhp); /* Detach from backing data. */

    tm_env_close(); /* Detach from environment. */

    printf("%s: test succeeded\n", progname);
    return EXIT_SUCCESS;

fail:
    printf("%s: FAILED!\n", progname);
    return EXIT_FAILURE;
}

int locker_start(id)
unsigned long id;
{
#if defined(MUTEX_THREAD_TEST)
    unsigned int i;
    int err;

    /*
     * Spawn off threads.  We have nthreads all locking and going to
     * sleep, and one other thread cycling through and waking them up.
     */
    if ((kidsp = (os_thread_t *)calloc(sizeof(os_thread_t), nthreads)) == NULL) {
        fprintf(stderr, "%s: %s\n", progname, strerror(errno));
        return 1;
    }
    for (i = 0; i < nthreads; i++)
        if ((err = os_thread_create(&kidsp[i], NULL, run_lthread, (void *)(id + i))) != 0) {
            fprintf(stderr, "%s: failed spawning thread: %s\n", progname, db_strerror(err));
            return 1;
        }
    return 0;
#else
    return (run_lthread((void *)id) == NULL ? 0 : 1);
#endif
}

int locker_wait()
{
#if defined(MUTEX_THREAD_TEST)
    unsigned int i;
    void *retp;

    /* Wait for the threads to exit. */
    for (i = 0; i < nthreads; i++) {
        (void)os_thread_join(kidsp[i], &retp);
        if (retp != NULL) {
            fprintf(stderr, "%s: thread exited with error\n", progname);
            return 1;
        }
    }
    free(kidsp);
#endif
    return 0;
}

void *run_lthread(arg) void *arg;
{
    TM *gp, *mp, *tp;
    unsigned long id, tid;
    unsigned int lock, nl;
    int err, i;

    id = (unsigned long)arg;
#if defined(MUTEX_THREAD_TEST)
    tid = (unsigned long)os_thread_self();
#else
    tid = 0;
#endif
    printf("Locker: ID %03lu (PID: %lu; TID: %lx)\n", id, (unsigned long)getpid(), tid);

    gp = (TM *)gm_addr;
    tp = (TM *)(tm_addr + id * sizeof(TM));

    for (nl = nlocks; nl > 0;) {
        /* Select and acquire a data lock. */
        lock = (unsigned int)rand() % maxlocks;
        mp = (TM *)(lm_addr + lock * sizeof(TM));
        if (verbose)
            printf("%03lu: lock %d (mtx: %lu)\n", id, lock, (unsigned long)mp->mutex);

        if ((err = dbenv->mutex_lock(dbenv, mp->mutex)) != 0) {
            fprintf(stderr, "%s: %03lu: never got lock %d: %s\n", progname, id, lock,
                    db_strerror(err));
            return ((void *)1);
        }
        if (mp->id != 0) {
            fprintf(stderr, "%s: RACE! (%03lu granted lock %d held by %03lu)\n", progname, id, lock,
                    mp->id);
            return ((void *)1);
        }
        mp->id = id;

        /*
         * Pretend to do some work, periodically checking to see if
         * we still hold the mutex.
         */
        for (i = 0; i < 3; ++i) {
            __os_yield(env, 0, (unsigned long)rand() % 3);
            if (mp->id != id) {
                fprintf(stderr, "%s: RACE! (%03lu stole lock %d from %03lu)\n", progname, mp->id,
                        lock, id);
                return ((void *)1);
            }
        }

        /*
         * Test self-blocking and unlocking by other threads/processes:
         *
         *	acquire the global lock
         *	set our wakeup flag
         *	release the global lock
         *	acquire our per-thread lock
         *
         * The wakeup thread will wake us up.
         */
        if ((err = dbenv->mutex_lock(dbenv, gp->mutex)) != 0) {
            fprintf(stderr, "%s: %03lu: global lock: %s\n", progname, id, db_strerror(err));
            return ((void *)1);
        }
        if (tp->id != 0 && tp->id != id) {
            fprintf(stderr, "%s: %03lu: per-thread mutex isn't mine, owned by %03lu\n", progname,
                    id, tp->id);
            return ((void *)1);
        }
        tp->id = id;
        if (verbose)
            printf("%03lu: self-blocking (mtx: %lu)\n", id, (unsigned long)tp->mutex);
        if (tp->wakeme) {
            fprintf(stderr, "%s: %03lu: wakeup flag incorrectly set\n", progname, id);
            return ((void *)1);
        }
        tp->wakeme = 1;
        if ((err = dbenv->mutex_unlock(dbenv, gp->mutex)) != 0) {
            fprintf(stderr, "%s: %03lu: global unlock: %s\n", progname, id, db_strerror(err));
            return ((void *)1);
        }
        if ((err = dbenv->mutex_lock(dbenv, tp->mutex)) != 0) {
            fprintf(stderr, "%s: %03lu: per-thread lock: %s\n", progname, id, db_strerror(err));
            return ((void *)1);
        }
        /* Time passes... */
        if (tp->wakeme) {
            fprintf(stderr, "%s: %03lu: wakeup flag not cleared\n", progname, id);
            return ((void *)1);
        }

        if (verbose)
            printf("%03lu: release %d (mtx: %lu)\n", id, lock, (unsigned long)mp->mutex);

        /* Release the data lock. */
        mp->id = 0;
        if ((err = dbenv->mutex_unlock(dbenv, mp->mutex)) != 0) {
            fprintf(stderr, "%s: %03lu: lock release: %s\n", progname, id, db_strerror(err));
            return ((void *)1);
        }

        if (--nl % 1000 == 0)
            printf("%03lu: %d\n", id, nl);
    }

    return NULL;
}

int wakeup_start(id)
unsigned long id;
{
#if defined(MUTEX_THREAD_TEST)
    int err;

    /*
     * Spawn off wakeup thread.
     */
    if ((err = os_thread_create(&wakep, NULL, run_wthread, (void *)id)) != 0) {
        fprintf(stderr, "%s: failed spawning wakeup thread: %s\n", progname, db_strerror(err));
        return 1;
    }
    return 0;
#else
    return (run_wthread((void *)id) == NULL ? 0 : 1);
#endif
}

int wakeup_wait()
{
#if defined(MUTEX_THREAD_TEST)
    void *retp;

    /*
     * A file is created when the wakeup thread is no longer needed.
     */
    (void)os_thread_join(wakep, &retp);
    if (retp != NULL) {
        fprintf(stderr, "%s: wakeup thread exited with error\n", progname);
        return 1;
    }
#endif
    return 0;
}

/*
 *	Thread to wake up other threads that are sleeping.
 */
void *run_wthread(arg) void *arg;
{
    TM *gp, *tp;
    unsigned long id, tid;
    unsigned int check_id;
    int err, quitcheck;

    id = (unsigned long)arg;
    quitcheck = 0;
#if defined(MUTEX_THREAD_TEST)
    tid = (unsigned long)os_thread_self();
#else
    tid = 0;
#endif
    printf("Wakeup: ID %03lu (PID: %lu; TID: %lx)\n", id, (unsigned long)getpid(), tid);

    gp = (TM *)gm_addr;

    /* Loop, waking up sleepers and periodically sleeping ourselves. */
    for (check_id = 0;; ++check_id) {
        /* Check to see if the locking threads have finished. */
        if (++quitcheck >= 100) {
            quitcheck = 0;
            if (__os_exists(env, MT_FILE_QUIT, NULL) == 0)
                break;
        }

        /* Check for ID wraparound. */
        if (check_id == nthreads * nprocs)
            check_id = 0;

        /* Check for a thread that needs a wakeup. */
        tp = (TM *)(tm_addr + check_id * sizeof(TM));
        if (!tp->wakeme)
            continue;

        if (verbose) {
            printf("%03lu: wakeup thread %03lu (mtx: %lu)\n", id, tp->id, (unsigned long)tp->mutex);
            (void)fflush(stdout);
        }

        /* Acquire the global lock. */
        if ((err = dbenv->mutex_lock(dbenv, gp->mutex)) != 0) {
            fprintf(stderr, "%s: wakeup: global lock: %s\n", progname, db_strerror(err));
            return ((void *)1);
        }

        tp->wakeme = 0;
        if ((err = dbenv->mutex_unlock(dbenv, tp->mutex)) != 0) {
            fprintf(stderr, "%s: wakeup: unlock: %s\n", progname, db_strerror(err));
            return ((void *)1);
        }

        if ((err = dbenv->mutex_unlock(dbenv, gp->mutex)) != 0) {
            fprintf(stderr, "%s: wakeup: global unlock: %s\n", progname, db_strerror(err));
            return ((void *)1);
        }

        __os_yield(env, 0, (unsigned long)rand() % 3);
    }
    return NULL;
}

/*
 *	Create the backing database environment.
 */
int tm_env_init()
{
    uint32_t flags;
    int ret;
    char *home;

    /*
     * Create an environment object and initialize it for error
     * reporting.
     */
    if ((ret = db_env_create(&dbenv, 0)) != 0) {
        fprintf(stderr, "%s: %s\n", progname, db_strerror(ret));
        return 1;
    }
    env = dbenv->env;
    dbenv->set_errfile(dbenv, stderr);
    dbenv->set_errpfx(dbenv, progname);

    /* Allocate enough mutexes. */
    if ((ret = dbenv->mutex_set_increment(dbenv, 1 + nthreads * nprocs + maxlocks)) != 0) {
        dbenv->err(dbenv, ret, "dbenv->mutex_set_increment");
        return 1;
    }

    flags = DB_CREATE;
    if (nprocs == 1) {
        home = NULL;
        flags |= DB_PRIVATE;
    } else
        home = TESTDIR;
    if (nthreads != 1)
        flags |= DB_THREAD;
    if ((ret = dbenv->open(dbenv, home, flags, 0)) != 0) {
        dbenv->err(dbenv, ret, "environment open: %s", home);
        return 1;
    }

    return 0;
}

/*
 *	Close the backing database environment.
 */
void tm_env_close()
{
    (void)dbenv->close(dbenv, 0);
}

/*
 *	Initialize the mutexes.
 */
void tm_mutex_init()
{
    TM *mp;
    unsigned int i;
    int err;

    if (verbose)
        printf("Allocate the global mutex: ");
    mp = (TM *)gm_addr;
    if ((err = dbenv->mutex_alloc(dbenv, 0, &mp->mutex)) != 0) {
        fprintf(stderr, "%s: DB_ENV->mutex_alloc (global): %s\n", progname, db_strerror(err));
        exit(EXIT_FAILURE);
    }
    if (verbose)
        printf("%lu\n", (unsigned long)mp->mutex);

    if (verbose)
        printf("Allocate %d per-thread, self-blocking mutexes: ", nthreads * nprocs);
    for (i = 0; i < nthreads * nprocs; ++i) {
        mp = (TM *)(tm_addr + i * sizeof(TM));
        if ((err = dbenv->mutex_alloc(dbenv, DB_MUTEX_SELF_BLOCK, &mp->mutex)) != 0) {
            fprintf(stderr, "%s: DB_ENV->mutex_alloc (per-thread %d): %s\n", progname, i,
                    db_strerror(err));
            exit(EXIT_FAILURE);
        }
        if ((err = dbenv->mutex_lock(dbenv, mp->mutex)) != 0) {
            fprintf(stderr, "%s: DB_ENV->mutex_lock (per-thread %d): %s\n", progname, i,
                    db_strerror(err));
            exit(EXIT_FAILURE);
        }
        if (verbose)
            printf("%lu ", (unsigned long)mp->mutex);
    }
    if (verbose)
        printf("\n");

    if (verbose)
        printf("Allocate %d per-lock mutexes: ", maxlocks);
    for (i = 0; i < maxlocks; ++i) {
        mp = (TM *)(lm_addr + i * sizeof(TM));
        if ((err = dbenv->mutex_alloc(dbenv, 0, &mp->mutex)) != 0) {
            fprintf(stderr, "%s: DB_ENV->mutex_alloc (per-lock: %d): %s\n", progname, i,
                    db_strerror(err));
            exit(EXIT_FAILURE);
        }
        if (verbose)
            printf("%lu ", (unsigned long)mp->mutex);
    }
    if (verbose)
        printf("\n");
}

/*
 *	Destroy the mutexes.
 */
void tm_mutex_destroy()
{
    TM *gp, *mp;
    unsigned int i;
    int err;

    if (verbose)
        printf("Destroy the global mutex.\n");
    gp = (TM *)gm_addr;
    if ((err = dbenv->mutex_free(dbenv, gp->mutex)) != 0) {
        fprintf(stderr, "%s: DB_ENV->mutex_free (global): %s\n", progname, db_strerror(err));
        exit(EXIT_FAILURE);
    }

    if (verbose)
        printf("Destroy the per-thread mutexes.\n");
    for (i = 0; i < nthreads * nprocs; ++i) {
        mp = (TM *)(tm_addr + i * sizeof(TM));
        if ((err = dbenv->mutex_free(dbenv, mp->mutex)) != 0) {
            fprintf(stderr, "%s: DB_ENV->mutex_free (per-thread %d): %s\n", progname, i,
                    db_strerror(err));
            exit(EXIT_FAILURE);
        }
    }

    if (verbose)
        printf("Destroy the per-lock mutexes.\n");
    for (i = 0; i < maxlocks; ++i) {
        mp = (TM *)(lm_addr + i * sizeof(TM));
        if ((err = dbenv->mutex_free(dbenv, mp->mutex)) != 0) {
            fprintf(stderr, "%s: DB_ENV->mutex_free (per-lock: %d): %s\n", progname, i,
                    db_strerror(err));
            exit(EXIT_FAILURE);
        }
    }
}

/*
 *	Display mutex statistics.
 */
void tm_mutex_stats()
{
#ifdef HAVE_STATISTICS
    TM *mp;
    uintmax_t set_wait, set_nowait;
    unsigned int i;

    printf("Per-lock mutex statistics.\n");
    for (i = 0; i < maxlocks; ++i) {
        mp = (TM *)(lm_addr + i * sizeof(TM));
        __mutex_set_wait_info(env, mp->mutex, &set_wait, &set_nowait);
        printf("mutex %2d: wait: %lu; no wait %lu\n", i, (unsigned long)set_wait, (unsigned long)set_nowait);
    }
#endif
}

/*
 *	Map in or allocate the backing data space.
 */
void data_on(gm_addrp, tm_addrp, lm_addrp, fhpp, init) uint8_t **gm_addrp, **tm_addrp, **lm_addrp;
DB_FH **fhpp;
int init;
{
    DB_FH *fhp;
    size_t nwrite;
    int err;
    void *addr;

    fhp = NULL;

    /*
     * In a single process, use heap memory.
     */
    if (nprocs == 1) {
        if (init) {
            {
                size_t alloc_num = (size_t)len;
                size_t alloc_size = 1;
                if (alloc_num == 0 || alloc_size == 0)
                    alloc_num = alloc_size = 1;
                addr = calloc(alloc_num, alloc_size);
                err = 0;
                if (addr == NULL) {
                    err = errno;
                    __db_err(env, err, "calloc: %zu * %zu", alloc_num, alloc_size);
                }
            }
            if (err != 0)
                exit(EXIT_FAILURE);
        } else {
            fprintf(stderr, "%s: init should be set for single process call\n", progname);
            exit(EXIT_FAILURE);
        }
    } else {
        if (init) {
            if (verbose)
                printf("Create the backing file.\n");

            if ((err = __os_open(env, MT_FILE, 0, DB_OSO_CREATE | DB_OSO_TRUNC, 0666, &fhp)) ==
                -1) {
                fprintf(stderr, "%s: %s: open: %s\n", progname, MT_FILE, db_strerror(err));
                exit(EXIT_FAILURE);
            }

            if ((err = __os_seek(env, fhp, 0, 0, (uint32_t)len)) != 0 ||
                (err = __os_write(env, fhp, &err, 1, &nwrite)) != 0 || nwrite != 1) {
                fprintf(stderr, "%s: %s: seek/write: %s\n", progname, MT_FILE, db_strerror(err));
                exit(EXIT_FAILURE);
            }
        } else if ((err = __os_open(env, MT_FILE, 0, 0, 0, &fhp)) != 0)
            exit(EXIT_FAILURE);

        if ((err = __os_mapfile(env, MT_FILE, fhp, len, 0, &addr)) != 0)
            exit(EXIT_FAILURE);
    }

    *gm_addrp = (uint8_t *)addr;
    addr = (uint8_t *)addr + sizeof(TM);
    *tm_addrp = (uint8_t *)addr;
    addr = (uint8_t *)addr + sizeof(TM) * (nthreads * nprocs);
    *lm_addrp = (uint8_t *)addr;

    if (fhpp != NULL)
        *fhpp = fhp;
}

/*
 *	Discard or de-allocate the backing data space.
 */
void data_off(addr, fhp) uint8_t *addr;
DB_FH *fhp;
{
    if (nprocs == 1)
        free(addr);
    else {
        if (__os_unmapfile(env, addr, len) != 0)
            exit(EXIT_FAILURE);
        if (__os_closehandle(env, fhp) != 0)
            exit(EXIT_FAILURE);
    }
}

int usage()
{
    fprintf(stderr, "usage: %s %s\n\t%s\n", progname, "[-v] [-l maxlocks]",
            "[-n locks] [-p procs] [-T locker=ID|wakeup=ID] [-t threads]");
    return EXIT_FAILURE;
}

/*
 *	Wait for an array of N procs.
 */
int os_wait(procs, n)
pid_t *procs;
unsigned int n;
{
    unsigned int i;
    int status;

    status = 0;

    do {
        if (wait(&status) == -1)
            return (errno);

        if (WIFEXITED(status) == 0 || WEXITSTATUS(status) != 0) {
            for (i = 0; i < n; i++)
                (void)kill(procs[i], SIGKILL);
            return (WEXITSTATUS(status));
        }
    } while (--n);

    return 0;
}

pid_t spawn_proc(id, tmpath, typearg)
unsigned long id;
char *tmpath, *typearg;
{
    char *const vbuf = verbose ? "-v" : NULL;
    char *args[13], lbuf[16], nbuf[16], pbuf[16], tbuf[16], Tbuf[256];

    args[0] = tmpath;
    args[1] = "-l";
    snprintf(lbuf, sizeof(lbuf), "%d", maxlocks);
    args[2] = lbuf;
    args[3] = "-n";
    snprintf(nbuf, sizeof(nbuf), "%d", nlocks);
    args[4] = nbuf;
    args[5] = "-p";
    snprintf(pbuf, sizeof(pbuf), "%d", nprocs);
    args[6] = pbuf;
    args[7] = "-t";
    snprintf(tbuf, sizeof(tbuf), "%d", nthreads);
    args[8] = tbuf;
    args[9] = "-T";
    snprintf(Tbuf, sizeof(Tbuf), "%s=%lu", typearg, id);
    args[10] = Tbuf;
    args[11] = vbuf;
    args[12] = NULL;

    return (os_spawn(tmpath, args));
}

pid_t os_spawn(path, argv) const char *path;
char *const argv[];
{
    pid_t pid;
    int status;


    if ((pid = fork()) != 0) {
        if (pid == -1)
            return OS_BAD_PID;
        return pid;
    } else {
        (void)execv(path, argv);
        exit(EXIT_FAILURE);
    }
}
