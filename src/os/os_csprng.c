#include <errno.h>
#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2026 The libdb contributors.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"

/*
 *	Fill a buffer with cryptographically strong random bytes from the
 *	operating system.
 *
 *	This is the entropy source for security-sensitive values (currently
 *	encryption initialization vectors).  It is deliberately separate from
 *	the Mersenne Twister in src/crypto/mersenne: that generator is fine for
 *	sequence quality but is not a CSPRNG and was historically seeded from
 *	hashed wall-clock seconds, which is guessable.
 *
 *	Returns 0 on success, or a non-zero error if no OS entropy source is
 *	available; callers MUST handle failure rather than silently falling back
 *	to a weak source.
 */
int __os_csprng(struct __env *env __attribute__((unused)), void *buf, size_t len)
{
    ssize_t n;

    uint8_t *p = buf;
    size_t need = len;

    /*
     * Linux (glibc 2.25+) / others: getrandom(2).  It can return a short
     * read, and can be interrupted, so loop.  GRND_NONBLOCK is NOT used:
     * we would rather block briefly at first use than fail or fall back to
     * a weak source.
     */
    while (need > 0) {
        n = getrandom(p, need, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break; /* Fall through to /dev/urandom. */
        }
        p += n;
        need -= (size_t)n;
    }
    if (need == 0)
        return 0;
    /* Reset and try the device. */
    p = buf;
    need = len;

    /*
     * The BSDs and macOS: arc4random_buf() cannot fail and needs no fd.
     */
    arc4random_buf(p, need);
    return 0;
}
