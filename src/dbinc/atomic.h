/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2009, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_ATOMIC_H_
#define _DB_ATOMIC_H_

#include <stdatomic.h>
#include <limits.h>

_Static_assert(ATOMIC_INT_LOCK_FREE == 2,
    "Lock-free int atomics required");

_Static_assert(sizeof(_Atomic int) == sizeof(int),
    "Atomic size differs from int");

_Static_assert(_Alignof(_Atomic int) == _Alignof(int),
    "Atomic alignment differs from int");

static inline int atomic_read(const _Atomic int *p)
{
    return atomic_load_explicit(p, memory_order_acquire);
}

static inline int atomic_read_relaxed(const _Atomic int *p)
{
    return atomic_load_explicit(p, memory_order_relaxed);
}

static inline int atomic_inc(_Atomic int *p)
{
    int old = atomic_fetch_add_explicit(p, 1, memory_order_acq_rel);
    return old == INT_MAX ? INT_MIN : old + 1;
}

static inline int atomic_dec(_Atomic int *p)
{
    int old = atomic_fetch_sub_explicit(p, 1, memory_order_acq_rel);
    return old == INT_MIN ? INT_MAX : old - 1;
}

static inline int atomic_compare_exchange(_Atomic int *p,
    int oldval, int newval)
{
    return atomic_compare_exchange_strong_explicit(
        p, &oldval, newval,
        memory_order_seq_cst, memory_order_seq_cst);
}

#endif
