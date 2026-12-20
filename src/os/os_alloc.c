#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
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
 * There are several places in struct db where we allocate the number of bytes held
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
int __os_umalloc(struct __env *env, size_t size, void *storep)
{
    return (__os_malloc(env, size, storep));
}

/*
 *	Allocate memory to be used by the application.
 *
 *	A realloc(3) counterpart to __os_umalloc's malloc(3).
 */
int __os_urealloc(struct __env *env, size_t size, void *storep)
{
    int ret;

    void *ptr = *(void **)storep;
    if (size == 0)
        ++size;
    if (ptr == NULL)
        return (__os_umalloc(env, size, storep));

    *(void **)storep = realloc(ptr, size);
    if (*(void **)storep == NULL) {
        ret = errno;
        __db_err(env, ret, DB_STR_A("0145", "realloc: %lu", "%lu"), (unsigned long)size);
        return ret;
    }
    return 0;
}

/*
 *	The strdup(3) function for struct db.
 */
int __os_strdup(struct __env *env, const char *str, void *storep)
{
    int ret;
    void *p;

    *(void **)storep = NULL;

    size_t size = strlen(str) + 1;
    ret = __os_malloc(env, size, &p);
    if (ret != 0)
        return ret;

    memcpy(p, str, size);

    *(void **)storep = p;
    return 0;
}

/*
 *	The malloc(3) function for struct db.
 */
int __os_malloc(struct __env *env, size_t size, void *storep)
{
    int ret;

    *(void **)storep = NULL;

    /* Never allocate 0 bytes -- some C libraries don't like it. */
    if (size == 0)
        ++size;

    void *p = malloc(size);
    if (p == NULL) {
        ret = errno;
        __db_err(env, ret, DB_STR_A("0147", "malloc: %lu", "%lu"), (unsigned long)size);
        return ret;
    }

    *(void **)storep = p;

    return 0;
}

/*
 *	The realloc(3) function for struct db.
 */
int __os_realloc(struct __env *env, size_t size, void *storep)
{
    int ret;

    void *ptr = *(void **)storep;

    /* Never allocate 0 bytes -- some C libraries don't like it. */
    if (size == 0)
        ++size;

    /* If we haven't yet allocated anything yet, simply call malloc. */
    if (ptr == NULL)
        return (__os_malloc(env, size, storep));

    /*
     * Don't overwrite the original pointer, there are places in struct db we
     * try to continue after realloc fails.
     */
    void *p = realloc(ptr, size);
    if (p == NULL) {
        ret = errno;
        __db_err(env, ret, DB_STR_A("0148", "realloc: %lu", "%lu"), (unsigned long)size);
        return ret;
    }

    *(void **)storep = p;

    return 0;
}

