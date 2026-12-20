#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 * Implement shared memory region allocation.  The initial list is a single
 * memory "chunk" which is carved up as memory is requested.  Chunks are
 * coalesced when free'd.  We maintain two types of linked-lists: a list of
 * all chunks sorted by address, and a set of lists with free chunks sorted
 * by size.
 *
 * The ALLOC_LAYOUT structure is the governing structure for the allocator.
 *
 * The ALLOC_ELEMENT structure is the structure that describes any single
 * chunk of memory, and is immediately followed by the user's memory.
 *
 * The internal memory chunks are always aligned to a uintmax_t boundary so
 * we don't drop core accessing the fields of the ALLOC_ELEMENT structure.
 *
 * The memory chunks returned to the user are aligned to a uintmax_t boundary.
 * This is enforced by terminating the ALLOC_ELEMENT structure with a uintmax_t
 * field as that immediately precedes the user's memory.  Any caller needing
 * more than uintmax_t alignment is responsible for doing alignment themselves.
 */

typedef SH_TAILQ_HEAD(__sizeq) SIZEQ_HEAD;

typedef struct __alloc_layout {
    SH_TAILQ_HEAD(__addrq) addrq; /* Sorted by address */

    /*
     * A perfect Berkeley struct db application does little allocation because
     * most things are allocated on startup and never free'd.  This is
     * true even for the cache, because we don't free and re-allocate
     * the memory associated with a cache buffer when swapping a page
     * in memory for a page on disk -- unless the page is changing size.
     * The latter problem is why we have multiple size queues.  If the
     * application's working set fits in cache, it's not a problem.  If
     * the application's working set doesn't fit in cache, but all of
     * the databases have the same size pages, it's still not a problem.
     * If the application's working set doesn't fit in cache, and its
     * databases have different page sizes, we can end up walking a lot
     * of 512B chunk allocations looking for an available 64KB chunk.
     *
     * So, we keep a set of queues, where we expect to find a chunk of
     * roughly the right size at the front of the list.  The first queue
     * is chunks <= 1024, the second is <= 2048, and so on.  With 11
     * queues, we have separate queues for chunks up to 1MB.
     */
#define DB_SIZE_Q_COUNT 11
    SIZEQ_HEAD sizeq[DB_SIZE_Q_COUNT]; /* Sorted by size */
#ifdef HAVE_STATISTICS
    uint32_t pow2_size[DB_SIZE_Q_COUNT];
#endif

#ifdef HAVE_STATISTICS
    uint32_t success; /* Successful allocations */
    uint32_t failure; /* Failed allocations */
    uint32_t freed;   /* Free calls */
    uint32_t longest; /* Longest chain walked */
#endif
    uintmax_t unused; /* Guarantee alignment */
} ALLOC_LAYOUT;

typedef struct __alloc_element {
    SH_TAILQ_ENTRY addrq; /* List by address */
    SH_TAILQ_ENTRY sizeq; /* List by size */

    /*
     * The "len" field is the total length of the chunk, not the size
     * available to the caller.  Use a uintmax_t to guarantee that the
     * size of this struct will be aligned correctly.
     */
    uintmax_t len; /* Chunk length */

    /*
     * The "ulen" field is the length returned to the caller.
     *
     * Set to 0 if the chunk is not currently in use.
     */
    uintmax_t ulen; /* User's length */
} ALLOC_ELEMENT;

/*
 * If the chunk can be split into two pieces, with the fragment holding at
 * least 64 bytes of memory, we divide the chunk into two parts.
 */
#define SHALLOC_FRAGMENT (sizeof(ALLOC_ELEMENT) + 64)

/* Macro to find the appropriate queue for a specific size chunk. */
#undef SET_QUEUE_FOR_SIZE
#define SET_QUEUE_FOR_SIZE(head, q, i, len)                                                        \
    do {                                                                                           \
        for (i = 0; i < DB_SIZE_Q_COUNT; ++i) {                                                    \
            q = &(head)->sizeq[i];                                                                 \
            if ((len) <= (uint64_t)1024 << i)                                                     \
                break;                                                                             \
        }                                                                                          \
    } while (0)

static void __env_size_insert(ALLOC_LAYOUT *, ALLOC_ELEMENT *);

/*
 *	Initialize the area as one large chunk.
 */
void __env_alloc_init(REGINFO *infop, size_t size)
{
    unsigned int i;

    struct __env *env = infop->env;

    /* No initialization needed for heap memory regions. */
    if (env_isset_flags(env, ENV_PRIVATE))
        return;

    /*
     * The first chunk of memory is the ALLOC_LAYOUT structure.
     */
    ALLOC_LAYOUT *head = infop->head;
    memset(head, 0, sizeof(*head));
    SH_TAILQ_INIT(&head->addrq);
    for (i = 0; i < DB_SIZE_Q_COUNT; ++i)
        SH_TAILQ_INIT(&head->sizeq[i]);

    /*
     * The rest of the memory is the first available chunk.
     */
    ALLOC_ELEMENT *elp = (ALLOC_ELEMENT *)((uint8_t *)head + sizeof(ALLOC_LAYOUT));
    elp->len = size - sizeof(ALLOC_LAYOUT);
    elp->ulen = 0;

    SH_TAILQ_INSERT_HEAD(&head->addrq, elp, addrq, __alloc_element);
    SH_TAILQ_INSERT_HEAD(&head->sizeq[DB_SIZE_Q_COUNT - 1], elp, sizeq, __alloc_element);
}

/*
 * The length, the ALLOC_ELEMENT structure and an optional guard byte,
 * rounded up to standard alignment.
 */
#ifndef NDEBUG
#define DB_ALLOC_SIZE(len) (size_t)DB_ALIGN((len) + sizeof(ALLOC_ELEMENT) + 1, sizeof(uintmax_t))
#else
#define DB_ALLOC_SIZE(len) (size_t)DB_ALIGN((len) + sizeof(ALLOC_ELEMENT), sizeof(uintmax_t))
#endif

/*
 *	Return the overhead needed for an allocation.
 */
size_t __env_alloc_overhead(void)
{
    return (sizeof(ALLOC_ELEMENT));
}

/*
 *	Return the space needed for an allocation, including alignment.
 */
size_t __env_alloc_size(size_t len)
{
    return (DB_ALLOC_SIZE(len));
}

/*
 *	Allocate space from the shared region.
 */
int __env_alloc(REGINFO *infop, size_t len, void *retp)
{
    SIZEQ_HEAD *q;
    ALLOC_ELEMENT *elp, *frag, *elp_tmp;
    ALLOC_LAYOUT *head;
    struct __env *env;
    REGION_MEM *mem;
    REGINFO *envinfop;
    size_t total_len;
    uint8_t *p;
    unsigned int i;
    int ret;
#ifdef HAVE_STATISTICS
    uint32_t st_search;
#endif
    env = infop->env;
    *(void **)retp = NULL;
    DB_ASSERT(env, mutex_lock_satisfied(env, infop->mtx_alloc));

    /*
     * In a heap-backed environment, we call malloc for additional space.
     * (Malloc must return memory correctly aligned for our use.)
     *
     * In a heap-backed environment, memory is laid out as follows:
     *
     * { uintmax_t total-length } { user-memory } { guard-byte }
     */
    if (env_isset_flags(env, ENV_PRIVATE)) {
        /*
         * If we are shared then we must track the allocation
         * in the main environment region.
         */
        if (f_isset(infop->flags, REGION_SHARED))
            envinfop = env->env_reginfo;
        else
            envinfop = infop;
        /*
         * We need an additional uintmax_t to hold the length (and
         * keep the buffer aligned on 32-bit systems).
         */
        len += sizeof(uintmax_t);
        if (f_isset(infop->flags, REGION_TRACKED))
            len += sizeof(REGION_MEM);

#ifndef NDEBUG
        /* Plus one byte for the guard byte. */
        ++len;
#endif
        /* Check if we're over the limit. */
        if (envinfop->max_alloc != 0 && envinfop->allocated + len > envinfop->max_alloc)
            return ENOMEM;

        /* Allocate the space. */
        ret = __os_malloc(env, len, &p);
        if (ret != 0)
            return ret;
        infop->allocated += len;
        if (infop != envinfop)
            envinfop->allocated += len;

        *(uintmax_t *)p = len;
#ifndef NDEBUG
        p[len - 1] = GUARD_BYTE;
#endif
        if (f_isset(infop->flags, REGION_TRACKED)) {
            mem = (REGION_MEM *)(p + sizeof(uintmax_t));
            mem->next = infop->mem;
            infop->mem = mem;
            p += sizeof *mem;
        }
        *(void **)retp = p + sizeof(uintmax_t);
        return 0;
    }

    head = infop->head;
    total_len = DB_ALLOC_SIZE(len);

    /* Find the first size queue that could satisfy the request. */
#ifdef HAVE_MMAP_EXTEND
retry:
#endif
    SET_QUEUE_FOR_SIZE(head, q, i, total_len);

#ifdef HAVE_STATISTICS
    if (i >= DB_SIZE_Q_COUNT)
        i = DB_SIZE_Q_COUNT - 1;
    ++head->pow2_size[i]; /* Note the size of the request. */
#endif

    /*
     * Search this queue, and, if necessary, queues larger than this queue,
     * looking for a chunk we can use.
     */
    STAT(st_search = 0);
    for (elp = NULL;; ++q) {
        SH_TAILQ_FOREACH(elp_tmp, q, sizeq, __alloc_element)
        {
            STAT(++st_search);

            /*
             * Chunks are sorted from largest to smallest -- if
             * this chunk is less than what we need, no chunk
             * further down the list will be large enough.
             */
            if (elp_tmp->len < total_len)
                break;

            /*
             * This chunk will do... maybe there's a better one,
             * but this one will do.
             */
            elp = elp_tmp;

            /*
             * We might have many chunks of the same size.  Stop
             * looking if we won't fragment memory by picking the
             * current one.
             */
            if (elp_tmp->len - total_len <= SHALLOC_FRAGMENT)
                break;
        }
        if (elp != NULL || ++i >= DB_SIZE_Q_COUNT)
            break;
    }

#ifdef HAVE_STATISTICS
    if (head->longest < st_search) {
        head->longest = st_search;
    }
#endif

    /*
     * If we don't find an element of the right size, try to extend
     * the region, if not then we are done.
     */
    if (elp == NULL) {
        ret = ENOMEM;
#ifdef HAVE_MMAP_EXTEND
        if (infop->rp->size < infop->rp->max && (ret = __env_region_extend(env, infop)) == 0)
            goto retry;
#endif
        STAT_INC_VERB(env, mpool, fail, head->failure, len, infop->id);
        return ret;
    }
    STAT_INC_VERB(env, mpool, alloc, head->success, len, infop->id);

    /* Pull the chunk off of the size queue. */
    SH_TAILQ_REMOVE(q, elp, sizeq, __alloc_element);

    if (elp->len - total_len > SHALLOC_FRAGMENT) {
        frag = (ALLOC_ELEMENT *)((uint8_t *)elp + total_len);
        frag->len = elp->len - total_len;
        frag->ulen = 0;

        elp->len = total_len;

        /* The fragment follows the chunk on the address queue. */
        SH_TAILQ_INSERT_AFTER(&head->addrq, elp, frag, addrq, __alloc_element);

        /* Insert the frag into the correct size queue. */
        __env_size_insert(head, frag);
    }

    p = (uint8_t *)elp + sizeof(ALLOC_ELEMENT);
    elp->ulen = len;
#ifndef NDEBUG
    p[len] = GUARD_BYTE;
#endif
    *(void **)retp = p;

    return 0;
}

/*
 *	Free space into the shared region.
 */
void __env_alloc_free(REGINFO *infop, void *ptr)
{
    ALLOC_ELEMENT *elp, *elp_tmp;
    ALLOC_LAYOUT *head;
    SIZEQ_HEAD *q;
    size_t len;
    uint8_t i, *p;

    struct __env *env = infop->env;

    /* In a private region, we call free. */
    if (env_isset_flags(env, ENV_PRIVATE)) {
        /* Find the start of the memory chunk and its length. */
        p = (uint8_t *)((uintmax_t *)ptr - 1);
        len = (size_t)*(uintmax_t *)p;

        infop->allocated -= len;
        if (f_isset(infop->flags, REGION_SHARED))
            env->env_reginfo->allocated -= len;

#ifndef NDEBUG
        /* Check the guard byte. */
        DB_ASSERT(env, p[len - 1] == GUARD_BYTE);

        /* Trash the memory chunk. */
        memset(p, CLEAR_BYTE, len);
#endif
        free(p);
        return;
    }

    DB_ASSERT(env, mutex_lock_satisfied(env, infop->mtx_alloc));

    head = infop->head;

    p = ptr;
    elp = (ALLOC_ELEMENT *)(p - sizeof(ALLOC_ELEMENT));

    STAT_INC_VERB(env, mpool, free, head->freed, elp->ulen, infop->id);

#ifndef NDEBUG
    /* Check the guard byte. */
    DB_ASSERT(env, p[elp->ulen] == GUARD_BYTE);

    /* Trash the memory chunk. */
    memset(p, CLEAR_BYTE, (size_t)elp->len - sizeof(ALLOC_ELEMENT));
#endif

    /* Mark the memory as no longer in use. */
    elp->ulen = 0;

    /*
     * Try and merge this chunk with chunks on either side of it.  Two
     * chunks can be merged if they're contiguous and not in use.
     */
    if ((elp_tmp = SH_TAILQ_PREV(&head->addrq, elp, addrq, __alloc_element)) != NULL &&
        elp_tmp->ulen == 0 && (uint8_t *)elp_tmp + elp_tmp->len == (uint8_t *)elp) {
        /*
         * If we're merging the entry into a previous entry, remove the
         * current entry from the addr queue and the previous entry from
         * its size queue, and merge.
         */
        SH_TAILQ_REMOVE(&head->addrq, elp, addrq, __alloc_element);
        SET_QUEUE_FOR_SIZE(head, q, i, elp_tmp->len);
        SH_TAILQ_REMOVE(q, elp_tmp, sizeq, __alloc_element);

        elp_tmp->len += elp->len;
        elp = elp_tmp;
    }
    if ((elp_tmp = SH_TAILQ_NEXT(elp, addrq, __alloc_element)) != NULL && elp_tmp->ulen == 0 &&
        (uint8_t *)elp + elp->len == (uint8_t *)elp_tmp) {
        /*
         * If we're merging the current entry into a subsequent entry,
         * remove the subsequent entry from the addr and size queues
         * and merge.
         */
        SH_TAILQ_REMOVE(&head->addrq, elp_tmp, addrq, __alloc_element);
        SET_QUEUE_FOR_SIZE(head, q, i, elp_tmp->len);
        SH_TAILQ_REMOVE(q, elp_tmp, sizeq, __alloc_element);

        elp->len += elp_tmp->len;
    }

    /* Insert in the correct place in the size queues. */
    __env_size_insert(head, elp);
}

/*
 *	Extend a previously allocated chunk at the end of a region.
 */
int __env_alloc_extend(REGINFO *infop, void *ptr, size_t *lenp)
{
    ALLOC_ELEMENT *elp, *elp_tmp;
    SIZEQ_HEAD *q;
    size_t len, tlen;
    uint8_t i, *p;
    int ret;

    struct __env *env = infop->env;

    DB_ASSERT(env, !env_isset_flags(env, ENV_PRIVATE));

    DB_ASSERT(env, mutex_lock_satisfied(env, infop->mtx_alloc));

    ALLOC_LAYOUT *head = infop->head;

    p = ptr;
    len = *lenp;
    elp = (ALLOC_ELEMENT *)(p - sizeof(ALLOC_ELEMENT));
#ifndef NDEBUG
    /* Check the guard byte. */
    DB_ASSERT(env, p[elp->ulen] == GUARD_BYTE);
#endif

    /* See if there is anything left in the region. */
again:
    if ((elp_tmp = SH_TAILQ_NEXT(elp, addrq, __alloc_element)) != NULL && elp_tmp->ulen == 0 &&
        (uint8_t *)elp + elp->len == (uint8_t *)elp_tmp) {
        /*
         * If we're merging the current entry into a subsequent entry,
         * remove the subsequent entry from the addr and size queues
         * and merge.
         */
        SH_TAILQ_REMOVE(&head->addrq, elp_tmp, addrq, __alloc_element);
        SET_QUEUE_FOR_SIZE(head, q, i, elp_tmp->len);
        SH_TAILQ_REMOVE(q, elp_tmp, sizeq, __alloc_element);
        if (elp_tmp->len < len + SHALLOC_FRAGMENT) {
            elp->len += elp_tmp->len;
            if (elp_tmp->len < len)
                len -= (size_t)elp_tmp->len;
            else
                len = 0;
        } else {
            tlen = (size_t)elp_tmp->len;
            elp_tmp = (ALLOC_ELEMENT *)((uint8_t *)elp_tmp + len);
            elp_tmp->len = tlen - len;
            elp_tmp->ulen = 0;
            elp->len += len;
            len = 0;

            /* The fragment follows the on the address queue. */
            SH_TAILQ_INSERT_AFTER(&head->addrq, elp, elp_tmp, addrq, __alloc_element);

            /* Insert the frag into the correct size queue. */
            __env_size_insert(head, elp_tmp);
        }
    } else if (elp_tmp != NULL) {
        __db_errx(env, DB_STR("1583", "block not at end of region"));
        return (__env_panic(env, EINVAL));
    }
    if (len == 0)
        goto done;

    ret = __env_region_extend(env, infop);
    if (ret != 0) {
        if (ret != ENOMEM)
            return ret;
        goto done;
    }
    goto again;

done:
    elp->ulen = elp->len - sizeof(ALLOC_ELEMENT);
#ifndef NDEBUG
    elp->ulen -= sizeof(uintmax_t);
    /* There was room for the guard byte in the chunk that came in. */
    p[elp->ulen] = GUARD_BYTE;
#endif
    *lenp -= len;
    infop->allocated += *lenp;
    if (f_isset(infop->flags, REGION_SHARED))
        env->env_reginfo->allocated += *lenp;
    return 0;
}

/*
 *	Insert into the correct place in the size queues.
 */
static void __env_size_insert(ALLOC_LAYOUT *head, ALLOC_ELEMENT *elp)
{
    SIZEQ_HEAD *q;
    ALLOC_ELEMENT *elp_tmp;
    unsigned int i;

    /* Find the appropriate queue for the chunk. */
    SET_QUEUE_FOR_SIZE(head, q, i, elp->len);

    /* Find the correct slot in the size queue. */
    SH_TAILQ_FOREACH(elp_tmp, q, sizeq, __alloc_element)
    if (elp->len >= elp_tmp->len)
        break;
    if (elp_tmp == NULL)
        SH_TAILQ_INSERT_TAIL(q, elp, sizeq);
    else
        SH_TAILQ_INSERT_BEFORE(q, elp_tmp, elp, sizeq, __alloc_element);
}

/*
 *	Extend a region.
 */
int __env_region_extend(struct __env *env, REGINFO *infop)
{

    DB_ASSERT(env, !env_isset_flags(env, ENV_PRIVATE));

    int ret = 0;
    REGION *rp = infop->rp;
    if (rp->size >= rp->max)
        return ENOMEM;
    ALLOC_ELEMENT *elp = (ALLOC_ELEMENT *)((uint8_t *)infop->addr + rp->size);
    if (rp->size + rp->alloc > rp->max)
        rp->alloc = rp->max - rp->size;
    rp->size += rp->alloc;
    rp->size = (size_t)ALIGNP_INC(rp->size, sizeof(size_t));
    if (rp->max - rp->size <= SHALLOC_FRAGMENT)
        rp->size = rp->max;
    if (infop->fhp && (ret = __db_file_extend(env, infop->fhp, rp->size)) != 0)
        return ret;
    elp->len = rp->alloc;
    elp->ulen = 0;
#ifndef NDEBUG
    *(uint8_t *)(elp + 1) = GUARD_BYTE;
#endif

    SH_TAILQ_INSERT_TAIL(&((ALLOC_LAYOUT *)infop->head)->addrq, elp, addrq);
    __env_alloc_free(infop, elp + 1);
    if (rp->alloc < MEGABYTE)
        rp->alloc += rp->size;
    if (rp->alloc > MEGABYTE)
        rp->alloc = MEGABYTE;
    return ret;
}

/*
 *	Return the size of an allocated element.
 */
uintmax_t __env_elem_size(struct __env *env, void *p)
{
    ALLOC_ELEMENT *elp;
    uintmax_t size;

    if (env_isset_flags(env, ENV_PRIVATE)) {
        size = *((uintmax_t *)p - 1);
        size -= sizeof(uintmax_t);
    } else {
        elp = (ALLOC_ELEMENT *)((uint8_t *)p - sizeof(ALLOC_ELEMENT));
        size = elp->ulen;
    }
    return size;
}

/*
 *	Return the next chunk allocated in a private region.
 */
void *__env_get_chunk(REGINFO *infop, void **nextp, uintmax_t *sizep)
{
    REGION_MEM *mem;

    if (infop->mem == NULL)
        return NULL;
    if (*nextp == NULL)
        *nextp = infop->mem;
    mem = *(REGION_MEM **)nextp;
    *nextp = mem->next;

    *sizep = __env_elem_size(infop->env, mem);
    *sizep -= sizeof(*mem);

    return ((void *)(mem + 1));
}

#ifdef HAVE_STATISTICS
/*
 *	Display the lists of memory chunks.
 */
void __env_alloc_print(REGINFO *infop, uint32_t flags)
{
    ALLOC_ELEMENT *elp;
    unsigned int i;

    struct __env *env = infop->env;
    ALLOC_LAYOUT *head = infop->head;

    if (env_isset_flags(env, ENV_PRIVATE))
        return;

    __db_msg(env, "Region allocations: %lu allocations, %lu failures, %lu frees, %lu longest",
             (unsigned long)head->success, (unsigned long)head->failure, (unsigned long)head->freed,
             (unsigned long)head->longest);

    if (!flags_isset(flags, DB_STAT_ALL))
        return;

    __db_msg(env, "%s", "Allocations by power-of-two sizes:");
    for (i = 0; i < DB_SIZE_Q_COUNT; ++i)
        __db_msg(env, "%3dKB\t%lu", (1024 << i) / 1024, (unsigned long)head->pow2_size[i]);

    if (!flags_isset(flags, DB_STAT_ALLOC))
        return;
    /*
     * We don't normally display the list of address/chunk pairs, a few
     * thousand lines of output is too voluminous for even DB_STAT_ALL.
     */
    __db_msg(env, "Allocation list by address, offset: {chunk length, user length}");
    SH_TAILQ_FOREACH(elp, &head->addrq, addrq, __alloc_element)
    __db_msg(env, "\t%#lx, %lu {%lu, %lu}", P_TO_ULONG(elp), (unsigned long)R_OFFSET(infop, elp),
             (unsigned long)elp->len, (unsigned long)elp->ulen);

    __db_msg(env, "Allocation free list by size: KB {chunk length}");
    for (i = 0; i < DB_SIZE_Q_COUNT; ++i) {
        __db_msg(env, "%3dKB", (1024 << i) / 1024);
        SH_TAILQ_FOREACH(elp, &head->sizeq[i], sizeq, __alloc_element)
        __db_msg(env, "\t%#lx {%lu}", P_TO_ULONG(elp), (unsigned long)elp->len);
    }
}
#endif
