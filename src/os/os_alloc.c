/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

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
 *	Allocate memory to be used by the application.
 */
int __os_umalloc(ENV *env, size_t size, void *storep)
{
    return (__os_malloc(env, size, storep));
}

/*
 *	Allocate memory to be used by the application.
 *
 *	A realloc(3) counterpart to __os_umalloc's malloc(3).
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
 *	Free memory used by the application.
 *
 *	A free(3) counterpart to __os_umalloc's malloc(3).
 */
void __os_ufree(void *ptr)
{
    free(ptr);
}

/*
 *	The strdup(3) function for DB.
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
 *	The calloc(3) function for DB.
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
 *	The malloc(3) function for DB.
 */
int __os_malloc(ENV *env, size_t size, void *storep)
{
    int ret;
    void *p;

    *(void **)storep = NULL;

    /* Never allocate 0 bytes -- some C libraries don't like it. */
    if (size == 0)
        ++size;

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
 *	The realloc(3) function for DB.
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
 *	The free(3) function for DB.
 */
void __os_free(void *ptr)
{
    free(ptr);
}
