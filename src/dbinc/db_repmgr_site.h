/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 */

#ifndef DB_REPMGR_SITE_H
#define DB_REPMGR_SITE_H

#include <stdint.h>

struct db_repmgr_site {
    int eid;
    char *host;
    unsigned int port;

    uint32_t status;

    uint32_t flags;
};

#endif
