/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2009, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/atomic.h"

#include <limits.h>

int __os_atomic_read(const _Atomic int *p)
{
    return atomic_load_explicit(p, memory_order_acquire);
}

int __os_atomic_read_relaxed(const _Atomic int *p)
{
    return atomic_load_explicit(p, memory_order_relaxed);
}

int __os_atomic_inc(_Atomic int *p)
{
    int old = atomic_fetch_add_explicit(p, 1, memory_order_acq_rel);
    return old == INT_MAX ? INT_MIN : old + 1;
}

int __os_atomic_dec(_Atomic int *p)
{
    int old = atomic_fetch_sub_explicit(p, 1, memory_order_acq_rel);
    return old == INT_MIN ? INT_MAX : old - 1;
}

int __os_atomic_cas(_Atomic int *p, int oldval, int newval)
{
    return atomic_compare_exchange_strong_explicit(
        p, &oldval, newval,
        memory_order_seq_cst, memory_order_seq_cst);
}

void __os_atomic_thread_fence(void)
{
    atomic_thread_fence(memory_order_seq_cst);
}
