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

_Static_assert(ATOMIC_INT_LOCK_FREE == 2,
    "Lock-free int atomics required");

_Static_assert(sizeof(_Atomic int) == sizeof(int),
    "Atomic size differs from int");

_Static_assert(_Alignof(_Atomic int) == _Alignof(int),
    "Atomic alignment differs from int");

#define atomic_read(p) __os_atomic_read(p)
#define atomic_read_relaxed(p) __os_atomic_read_relaxed(p)
#define atomic_inc(p) __os_atomic_inc(p)
#define atomic_dec(p) __os_atomic_dec(p)
#define atomic_compare_exchange(p, oldval, newval) \
    __os_atomic_cas((p), (oldval), (newval))

#endif
