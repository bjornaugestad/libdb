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
#include "dbinc/db_lsn.h"
#include "dbinc/db_page.h"
#include "dbinc/db_upgrade.h"
#include "dbinc/btree.h"

/*
 *	Upgrade the metadata pages from version 6 to version 7.
 */
int __bam_30_btreemeta(struct db *dbp, char *real_name, uint8_t *buf)
{
    int ret;

    struct __env *env = dbp->env;

    BTMETA30 *newmeta = (BTMETA30 *)buf;
    BTMETA2X *oldmeta = (BTMETA2X *)buf;

    /*
     * Move things from the end up, so we do not overwrite things.
     * We are going to create a new uid, so we can move the stuff
     * at the end of the structure first, overwriting the uid.
     */

    newmeta->re_pad = oldmeta->re_pad;
    newmeta->re_len = oldmeta->re_len;
    newmeta->minkey = oldmeta->minkey;
    newmeta->maxkey = oldmeta->maxkey;
    newmeta->dbmeta.free = oldmeta->free;
    newmeta->dbmeta.flags = oldmeta->flags;
    newmeta->dbmeta.type = P_BTREEMETA;

    newmeta->dbmeta.version = 7;
    /* Replace the unique ID. */
    ret = __os_fileid(env, real_name, 1, buf + 36);
    if (ret != 0)
        return ret;

    newmeta->root = 1;

    return 0;
}

/*
 *	Upgrade the database from version 7 to version 8.
 */
int __bam_31_btreemeta(struct db *dbp __attribute__((unused)), char *real_name __attribute__((unused)),
    uint32_t flags, DB_FH *fhp __attribute__((unused)), PAGE *h, int *dirtyp)
{

    BTMETA31 *newmeta = (BTMETA31 *)h;
    BTMETA30 *oldmeta = (BTMETA30 *)h;

    /*
     * Copy the effected fields down the page.
     * The fields may overlap each other so we
     * start at the bottom and use memmove.
     */
    newmeta->root = oldmeta->root;
    newmeta->re_pad = oldmeta->re_pad;
    newmeta->re_len = oldmeta->re_len;
    newmeta->minkey = oldmeta->minkey;
    newmeta->maxkey = oldmeta->maxkey;
    memmove(newmeta->dbmeta.uid, oldmeta->dbmeta.uid, sizeof(oldmeta->dbmeta.uid));
    newmeta->dbmeta.flags = oldmeta->dbmeta.flags;
    newmeta->dbmeta.record_count = 0;
    newmeta->dbmeta.key_count = 0;
    lsn_set_zero(&newmeta->dbmeta.unused3);

    /* Set the version number. */
    newmeta->dbmeta.version = 8;

    /* Upgrade the flags. */
    if (flags_isset(flags, DB_DUPSORT))
        f_set(&(&newmeta->dbmeta)->flags, BTM_DUPSORT);

    *dirtyp = 1;
    return 0;
}

/*
 *	Upgrade the database btree leaf pages.
 */
int __bam_31_lbtree(struct db *dbp, char *real_name, uint32_t flags, DB_FH *fhp, PAGE *h, int *dirtyp)
{
    BKEYDATA *bk;
    db_pgno_t pgno;
    db_indx_t indx;

    int ret = 0;
    for (indx = O_INDX; indx < page_get_entries(h); indx += P_INDX) {
        bk = get_bkeydata(dbp, h, indx);
        if (b_type(bk->type) == B_DUPLICATE) {
            pgno = get_boverflow(dbp, h, indx)->pgno;
            if ((ret = __db_31_offdup(dbp, real_name, fhp, flags_isset(flags, DB_DUPSORT) ? 1 : 0, &pgno)) !=
                0)
                break;
            if (pgno != get_boverflow(dbp, h, indx)->pgno) {
                *dirtyp = 1;
                get_boverflow(dbp, h, indx)->pgno = pgno;
            }
        }
    }

    return ret;
}
