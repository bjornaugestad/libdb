/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2009, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/atomic.h"

/*
 *	Initialize an atomic variable.  Not itself atomic; the caller
 *	must guarantee single-threaded access during initialization.
 */
void __os_atomic_init(db_atomic_t *p, atomic_value_t val)
{
    __atomic_store_n(&p->value, val, __ATOMIC_RELAXED);
}

/*
 *	Atomically load and return the current value.
 *
 */
atomic_value_t __os_atomic_read(const db_atomic_t *p)
{
    /*
     * ACQUIRE, not SEQ_CST: a reader only needs to observe a fully
     * published value (and any writes the publisher released before it).
     * SEQ_CST here forced a full barrier on every read -- the hottest
     * atomic op in the engine (~113 call sites) -- which is a real penalty
     * on ARM/POWER and unnecessary; no BDB caller relies on a single total
     * order across independent atomics.  Stats-only readers that do not even
     * need ACQUIRE use __os_atomic_read_relaxed().
     */
    return (__atomic_load_n((volatile atomic_value_t *)&p->value, __ATOMIC_ACQUIRE));
}

/*
 *	Atomically load with RELAXED ordering: no synchronization, just a
 *	torn-read-free load.  For pure statistics counters (hash_page_dirty,
 *	nsireaders, ...) where an exact/ordered value is not required and the
 *	ACQUIRE fence of __os_atomic_read would be wasted.
 *
 */
atomic_value_t __os_atomic_read_relaxed(const db_atomic_t *p)
{
    return (__atomic_load_n((volatile atomic_value_t *)&p->value, __ATOMIC_RELAXED));
}

/*
 *	Atomically store a value.
 */
void __os_atomic_store(db_atomic_t *p, atomic_value_t val)
{
    /* RELEASE, not SEQ_CST: publish this store and everything before it to
     * an ACQUIRE reader; no need for a global total order. */
    __atomic_store_n(&p->value, val, __ATOMIC_RELEASE);
}

/*
 *	Atomically increment by 1, return the new value.
 */
atomic_value_t __os_atomic_inc(ENV *env, db_atomic_t *p)
{
    return (__atomic_add_fetch(&p->value, 1, __ATOMIC_ACQ_REL));
}

/*
 * __os_atomic_dec --
 *	Atomically decrement by 1, return the new value.
 *
 */
atomic_value_t __os_atomic_dec(ENV *env, db_atomic_t *p)
{
    return (__atomic_sub_fetch(&p->value, 1, __ATOMIC_ACQ_REL));
}

/*
 *	Atomic compare-and-swap.  If *p equals oldval, set to newval.
 *	Returns 1 on success (swap performed), 0 on failure.
 */
int __os_atomic_cas(ENV *env, db_atomic_t *p, atomic_value_t oldval, atomic_value_t newval)
{
    atomic_value_t expected;

    expected = oldval;
    return (__atomic_compare_exchange_n(&p->value, &expected, newval, 0, __ATOMIC_SEQ_CST,
                                        __ATOMIC_SEQ_CST));
}

/*
 * __os_atomic_cas_ptr --
 *	Atomic pointer-width compare-and-swap.  If *p equals oldval, set it to
 *	newval; returns 1 on success, 0 on failure.  Implemented over intptr_t
 *	integer atomics rather than pointer-typed C11 atomics, which have less
 *	uniform codegen across compilers; the round-trip through intptr_t is
 *	value-preserving for object pointers.  Used by the lock-free cursor
 *	recycle pool (Treiber stack) in db_am.c.
 *
 */
int __os_atomic_cas_ptr(ENV *env, void *volatile *p, void *oldval, void *newval)
{
    intptr_t expected;

    expected = (intptr_t)oldval;
    return (__atomic_compare_exchange_n((volatile intptr_t *)p, &expected, (intptr_t)newval, 0,
                                        __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
}

/*
 *	Atomically add a value, return the new value.
 */
atomic_value_t __os_atomic_add(ENV *env, db_atomic_t *p, atomic_value_t val)
{
    return (__atomic_add_fetch(&p->value, val, __ATOMIC_SEQ_CST));
}

/*
 *	Atomically add a value, return the old value (before addition).
 */
atomic_value_t __os_atomic_fetch_add(ENV *env, db_atomic_t *p, atomic_value_t val)
{
    return (__atomic_fetch_add(&p->value, val, __ATOMIC_SEQ_CST));
}

/*
 *	Atomically set a new value, return the old value.
 */
atomic_value_t __os_atomic_exchange(ENV *env, db_atomic_t *p, atomic_value_t val)
{
    return (__atomic_exchange_n(&p->value, val, __ATOMIC_SEQ_CST));
}

/*
 *	Full memory barrier (sequentially consistent fence).
 */
void __os_atomic_thread_fence(void)
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

/*
 *	64-bit atomic compare-and-swap.  Returns 1 on success, 0 on failure.
 */
int __os_atomic_cas_64(ENV *env, volatile int64_t *p, int64_t oldval, int64_t newval)
{
    int64_t expected;

    expected = oldval;
    return ( __atomic_compare_exchange_n(p, &expected, newval, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
}
