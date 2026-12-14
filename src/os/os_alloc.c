/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

#ifdef HAVE_FAULT_INJECT
#include "fi_alloc.h" /* Malloc-failure injection (--enable-faultinject). */
/*
 * FI_FAIL() --
 *	Consulted once per allocation from the __os_* seam.  Non-zero when
 *	injection is armed and this is the allocation that should fail; the
 *	caller then skips the real allocator and its existing OOM branch
 *	runs exactly as for a real malloc() failure.  Compiles to constant
 *	0 in production, so a stock build is bit-for-bit unchanged.
 */
#define FI_FAIL() __db_fi_fail()
#else
#define FI_FAIL() 0
#endif

/*
 * !!!
 * Correct for systems that return NULL when you allocate 0 bytes of memory.
 * There are several places in DB where we allocate the number of bytes held
 * by the key/data item, and it can be 0.  Correct here so that malloc never
 * returns a NULL for that reason (which behavior is permitted by ANSI).  We
 * could make these calls macros on non-Alpha architectures (that's where we
 * saw the problem), but it's probably not worth the autoconf complexity.
 *
 * !!!
 * Correct for systems that don't set errno when malloc and friends fail.
 *
 *	Out of memory.
 *	We wish to hold the whole sky,
 *	But we never will.
 */

/*
 * __os_umalloc --
 *	Allocate memory to be used by the application.
 *
 * PUBLIC: int __os_umalloc (ENV *, size_t, void *);
 */
int __os_umalloc(ENV *env, size_t size, void *storep)
{
    return (__os_malloc(env, size, storep));
}

/*
 * __os_urealloc --
 *	Allocate memory to be used by the application.
 *
 *	A realloc(3) counterpart to __os_umalloc's malloc(3).
 *
 * PUBLIC: int __os_urealloc (ENV *, size_t, void *);
 */
int __os_urealloc(ENV *env, size_t size, void *storep)
{
    int ret;
    void *ptr;

    ptr = *(void **)storep;
    if (size == 0)
        ++size;
    if (ptr == NULL)
        return (__os_umalloc(env, size, storep));

    if (FI_FAIL())
        *(void **)storep = NULL;
    else
        *(void **)storep = realloc(ptr, size);
    if (*(void **)storep == NULL) {
        if ((ret = __os_get_errno_ret_zero()) == 0) {
            ret = ENOMEM;
            __os_set_errno(ENOMEM);
        }
        __db_err(env, ret, DB_STR_A("0145", "realloc: %lu", "%lu"), (u_long)size);
        return ret;
    }
    return 0;
}

/*
 * __os_ufree --
 *	Free memory used by the application.
 *
 *	A free(3) counterpart to __os_umalloc's malloc(3).
 *
 * PUBLIC: void __os_ufree (ENV *, void *);
 */
void __os_ufree(ENV *env, void *ptr)
{
    (void)env;
    free(ptr);
}

/*
 * __os_strdup --
 *	The strdup(3) function for DB.
 *
 * PUBLIC: int __os_strdup (ENV *, const char *, void *);
 */
int __os_strdup(ENV *env, const char *str, void *storep)
{
    size_t size;
    int ret;
    void *p;

    *(void **)storep = NULL;

    size = strlen(str) + 1;
    if ((ret = __os_malloc(env, size, &p)) != 0)
        return ret;

    memcpy(p, str, size);

    *(void **)storep = p;
    return 0;
}

/*
 * __os_calloc --
 *	The calloc(3) function for DB.
 *
 * PUBLIC: int __os_calloc (ENV *, size_t, size_t, void *);
 */
int __os_calloc(ENV *env, size_t num, size_t size, void *storep)
{
    int ret;

    size *= num;
    if ((ret = __os_malloc(env, size, storep)) != 0)
        return ret;

    memset(*(void **)storep, 0, size);

    return 0;
}

/*
 * __os_malloc --
 *	The malloc(3) function for DB.
 *
 * PUBLIC: int __os_malloc (ENV *, size_t, void *);
 */
int __os_malloc(ENV *env, size_t size, void *storep)
{
    int ret;
    void *p;

    *(void **)storep = NULL;

    /* Never allocate 0 bytes -- some C libraries don't like it. */
    if (size == 0)
        ++size;

    if (FI_FAIL())
        p = NULL;
    else
        p = malloc(size);
    if (p == NULL) {
        /*
         * Some C libraries don't correctly set errno when malloc(3)
         * fails.  We'd like to 0 out errno before calling malloc,
         * but it turns out that setting errno is quite expensive on
         * Windows/NT in an MT environment.
         */
        if ((ret = __os_get_errno_ret_zero()) == 0) {
            ret = ENOMEM;
            __os_set_errno(ENOMEM);
        }
        __db_err(env, ret, DB_STR_A("0147", "malloc: %lu", "%lu"), (u_long)size);
        return ret;
    }

    *(void **)storep = p;

    return 0;
}

/*
 * __os_realloc --
 *	The realloc(3) function for DB.
 *
 * PUBLIC: int __os_realloc (ENV *, size_t, void *);
 */
int __os_realloc(ENV *env, size_t size, void *storep)
{
    int ret;
    void *p, *ptr;

    ptr = *(void **)storep;

    /* Never allocate 0 bytes -- some C libraries don't like it. */
    if (size == 0)
        ++size;

    /* If we haven't yet allocated anything yet, simply call malloc. */
    if (ptr == NULL)
        return (__os_malloc(env, size, storep));

    /*
     * Don't overwrite the original pointer, there are places in DB we
     * try to continue after realloc fails.
     */
    if (FI_FAIL())
        p = NULL;
    else
        p = realloc(ptr, size);
    if (p == NULL) {
        /*
         * Some C libraries don't correctly set errno when malloc(3)
         * fails.  We'd like to 0 out errno before calling malloc,
         * but it turns out that setting errno is quite expensive on
         * Windows/NT in an MT environment.
         */
        if ((ret = __os_get_errno_ret_zero()) == 0) {
            ret = ENOMEM;
            __os_set_errno(ENOMEM);
        }
        __db_err(env, ret, DB_STR_A("0148", "realloc: %lu", "%lu"), (u_long)size);
        return ret;
    }

    *(void **)storep = p;

    return 0;
}

/*
 * __os_free --
 *	The free(3) function for DB.
 *
 * PUBLIC: void __os_free (ENV *, void *);
 */
void __os_free(ENV *env, void *ptr)
{
    (void)env;

    free(ptr);
}

/*
 * __ua_memcpy --
 *	Copy memory to memory without relying on any kind of alignment.
 *
 *	There are places in DB that we have unaligned data, for example,
 *	when we've stored a structure in a log record as a DBT, and now
 *	we want to look at it.  Unfortunately, if you have code like:
 *
 *		struct a {
 *			int x;
 *		} *p;
 *
 *		void *func_argument;
 *		int local;
 *
 *		p = (struct a *)func_argument;
 *		memcpy(&local, p->x, sizeof(local));
 *
 *	compilers optimize to use inline instructions requiring alignment,
 *	and records in the log don't have any particular alignment.  (This
 *	isn't a compiler bug, because it's a structure they're allowed to
 *	assume alignment.)
 *
 *	Casting the memcpy arguments to (uint8_t *) appears to work most
 *	of the time, but we've seen examples where it wasn't sufficient
 *	and there's nothing in ANSI C that requires that work.
 *
 * PUBLIC: void *__ua_memcpy (void *, const void *, size_t);
 */
void *__ua_memcpy(void *dst, const void *src, size_t len)
{
    return ((void *)memcpy(dst, src, len));
}
