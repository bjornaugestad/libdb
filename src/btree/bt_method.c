#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/btree.h"
#include "dbinc/qam.h"

/*
 *	Set the minimum keys per page.
 */
static int __bam_set_bt_minkey(struct db *dbp, uint32_t bt_minkey)
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_bt_minkey");
    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;

    if (bt_minkey < 2) {
        __db_errx(dbp->env, DB_STR("1031", "minimum bt_minkey value is 2"));
        return EINVAL;
    }

    t->bt_minkey = bt_minkey;
    return 0;
}

/*
 *	Get the comparison function.
 */
static int __bam_get_bt_compare(struct db *dbp, int (**funcp)(struct db *, const struct db_dbt *, const struct db_dbt *))
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;

    if (funcp != NULL)
        *funcp = t->bt_compare;

    return 0;
}

/*
 *	Get the prefix function.
 */
static int __bam_get_bt_prefix(struct db *dbp, size_t (**funcp)(struct db *, const struct db_dbt *, const struct db_dbt *))
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;
    if (funcp != NULL)
        *funcp = t->bt_prefix;
    return 0;
}

/*
 *	Set the prefix function.
 */
static int __bam_set_bt_prefix(struct db *dbp, size_t (*func)(struct db *, const struct db_dbt *, const struct db_dbt *))
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_bt_prefix");
    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;

    t->bt_prefix = func;
    return 0;
}


/*
 *	Get the compression functions.
 */
static int __bam_get_bt_compress(struct db *dbp,
    int (**compressp)(struct db *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *),
    int (**decompressp)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *, struct db_dbt *, struct db_dbt *))
{
#ifdef HAVE_COMPRESSION

    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;

    if (compressp != NULL)
        *compressp = t->bt_compress;
    if (decompressp != NULL)
        *decompressp = t->bt_decompress;

    return 0;
#else
    __db_errx(dbp->env, DB_STR("1026", "compression support has not been compiled in"));
    return EINVAL;
#endif
}

/*
 *	Get the variable-length input record delimiter.
 */
static int __ram_get_re_delim(struct db *dbp, int *re_delimp)
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_RECNO);
    BTREE *t = dbp->bt_internal;
    *re_delimp = t->re_delim;
    return 0;
}

/*
 *	Set the variable-length input record delimiter.
 */
static int __ram_set_re_delim(struct db *dbp, int re_delim)
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_re_delim");
    DB_ILLEGAL_METHOD(dbp, DB_OK_RECNO);

    BTREE *t = dbp->bt_internal;

    t->re_delim = re_delim;
    f_set(&dbp->flags, DB_AM_DELIMITER);

    return 0;
}

/*
 *	Set the variable-length input record length.
 */
static int __ram_set_re_len(struct db *dbp, uint32_t re_len)
{
    BTREE *t;
#ifdef HAVE_QUEUE
    QUEUE *q;
#endif

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_re_len");
    DB_ILLEGAL_METHOD(dbp, DB_OK_QUEUE | DB_OK_RECNO);

    t = dbp->bt_internal;
    t->re_len = re_len;

#ifdef HAVE_QUEUE
    q = dbp->q_internal;
    q->re_len = re_len;
#endif

    f_set(&dbp->flags, DB_AM_FIXEDLEN);

    return 0;
}

/*
 *	Set the fixed-length record pad character.
 */
static int __ram_set_re_pad(struct db *dbp, int re_pad)
{
    BTREE *t;
#ifdef HAVE_QUEUE
    QUEUE *q;
#endif

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_re_pad");
    DB_ILLEGAL_METHOD(dbp, DB_OK_QUEUE | DB_OK_RECNO);

    t = dbp->bt_internal;
    t->re_pad = re_pad;

#ifdef HAVE_QUEUE
    q = dbp->q_internal;
    q->re_pad = re_pad;
#endif

    f_set(&dbp->flags, DB_AM_PAD);

    return 0;
}
/*
 *	Get the backing source file name.
 */
static int __ram_get_re_source(struct db *dbp, const char **re_sourcep)
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_RECNO);

    BTREE *t = dbp->bt_internal;
    *re_sourcep = t->re_source;
    return 0;
}

/*
 *	Set the backing source file name.
 */
static int __ram_set_re_source(struct db *dbp, const char *re_source)
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_re_source");
    DB_ILLEGAL_METHOD(dbp, DB_OK_RECNO);

    BTREE *t = dbp->bt_internal;

    return (__os_strdup(dbp->env, re_source, &t->re_source));
}

/*
 *	Btree specific initialization of the struct db structure.
 */
int __bam_db_create(struct db *dbp)
{
    BTREE *t;
    int ret;

    /* Allocate and initialize the private btree structure. */
    t = calloc(1, sizeof(BTREE));
    ret = 0;
    if (t == NULL) {
        ret = errno;
        __db_err(dbp->env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(BTREE)));
        return ret;
    }
    dbp->bt_internal = t;

    t->bt_minkey = DEFMINKEYPAGE; /* Btree */
    t->bt_compare = __bam_defcmp;
    t->bt_prefix = __bam_defpfx;
#ifdef HAVE_COMPRESSION
    t->bt_compress = NULL;
    t->bt_decompress = NULL;
    t->compress_dup_compare = NULL;

    /*
     * DB_AM_COMPRESS may have been set in __bam_metachk before the
     * bt_internal structure existed.
     */
    if (f_isset(dbp->flags, DB_AM_COMPRESS) && (ret = __bam_set_bt_compress(dbp, NULL, NULL)) != 0)
        return ret;
#endif

    dbp->get_bt_compare = __bam_get_bt_compare;
    dbp->set_bt_compare = __bam_set_bt_compare;
    dbp->get_bt_minkey = __bam_get_bt_minkey;
    dbp->set_bt_minkey = __bam_set_bt_minkey;
    dbp->get_bt_prefix = __bam_get_bt_prefix;
    dbp->set_bt_prefix = __bam_set_bt_prefix;
    dbp->get_bt_compress = __bam_get_bt_compress;
    dbp->set_bt_compress = __bam_set_bt_compress;

    t->re_pad = ' '; /* Recno */
    t->re_delim = '\n';
    t->re_eof = 1;

    dbp->get_re_delim = __ram_get_re_delim;
    dbp->set_re_delim = __ram_set_re_delim;
    dbp->get_re_len = __ram_get_re_len;
    dbp->set_re_len = __ram_set_re_len;
    dbp->get_re_pad = __ram_get_re_pad;
    dbp->set_re_pad = __ram_set_re_pad;
    dbp->get_re_source = __ram_get_re_source;
    dbp->set_re_source = __ram_set_re_source;

    return 0;
}

/*
 *	Btree specific discard of the struct db structure.
 */
int __bam_db_close(struct db *dbp)
{
    BTREE *t;

    if ((t = dbp->bt_internal) == NULL)
        return 0;
    /* Recno */
    /* Close any backing source file descriptor. */
    if (t->re_fp != NULL)
        (void)fclose(t->re_fp);

    /* Free any backing source file name. */
    if (t->re_source != NULL)
        free(t->re_source);

    /* Free root snapshots: the current copy and all retired copies. */
    {
        BAM_RSNAP *s, *snext;

        for (s = t->bt_rsnap; s != NULL; s = snext) {
            snext = s->next;
            free(s);
        }
        for (s = t->bt_rsnap_free; s != NULL; s = snext) {
            snext = s->next;
            free(s);
        }
    }

    free(t);
    dbp->bt_internal = NULL;

    return 0;
}

/*
 *	Map Btree specific flags from public to the internal values.
 */
void __bam_map_flags( struct db *dbp __attribute__((unused)), uint32_t *inflagsp, uint32_t *outflagsp)
{

    if (fld_isset(*inflagsp, DB_DUP)) {
        fld_set(&(*outflagsp), DB_AM_DUP);
        fld_clear(&(*inflagsp), DB_DUP);
    }
    if (fld_isset(*inflagsp, DB_DUPSORT)) {
        fld_set(&(*outflagsp), DB_AM_DUP | DB_AM_DUPSORT);
        fld_clear(&(*inflagsp), DB_DUPSORT);
    }
    if (fld_isset(*inflagsp, DB_RECNUM)) {
        fld_set(&(*outflagsp), DB_AM_RECNUM);
        fld_clear(&(*inflagsp), DB_RECNUM);
    }
    if (fld_isset(*inflagsp, DB_REVSPLITOFF)) {
        fld_set(&(*outflagsp), DB_AM_REVSPLITOFF);
        fld_clear(&(*inflagsp), DB_REVSPLITOFF);
    }
}

/*
 *	Set Btree specific flags.
 */
int __bam_set_flags(struct db *dbp, uint32_t *flagsp)
{

    BTREE *t = dbp->bt_internal;

    uint32_t flags = *flagsp;
    if (flags_isset(flags, DB_DUP | DB_DUPSORT | DB_RECNUM | DB_REVSPLITOFF))
        DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_flags");

    /*
     * The DB_DUP and DB_DUPSORT flags are shared by the Hash
     * and Btree access methods.
     */
    if (flags_isset(flags, DB_DUP | DB_DUPSORT))
        DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE | DB_OK_HASH);

    if (flags_isset(flags, DB_RECNUM | DB_REVSPLITOFF))
        DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE | DB_OK_HASH);

    /* DB_DUP/DB_DUPSORT is incompatible with DB_RECNUM. */
    if (flags_isset(flags, DB_DUP | DB_DUPSORT) && f_isset(dbp->flags, DB_AM_RECNUM))
        goto incompat;

    /* DB_RECNUM is incompatible with DB_DUP/DB_DUPSORT. */
    if (flags_isset(flags, DB_RECNUM) && f_isset(dbp->flags, DB_AM_DUP))
        goto incompat;

    /* DB_RECNUM is incompatible with DB_DUP/DB_DUPSORT. */
    if (flags_isset(flags, DB_RECNUM) && flags_isset(flags, DB_DUP | DB_DUPSORT))
        goto incompat;

#ifdef HAVE_COMPRESSION
    /* DB_RECNUM is incompatible with compression */
    if (flags_isset(flags, DB_RECNUM) && DB_IS_COMPRESSED(dbp)) {
        __db_errx(dbp->env, DB_STR("1024", "DB_RECNUM cannot be used with compression"));
        return EINVAL;
    }

    /* DB_DUP without DB_DUPSORT is incompatible with compression */
    if (flags_isset(flags, DB_DUP) && !flags_isset(flags, DB_DUPSORT) && !f_isset(dbp->flags, DB_AM_DUPSORT) &&
        DB_IS_COMPRESSED(dbp)) {
        __db_errx(dbp->env,
                  DB_STR("1025", "DB_DUP cannot be used with compression without DB_DUPSORT"));
        return EINVAL;
    }
#endif

    if (flags_isset(flags, DB_DUPSORT) && dbp->dup_compare == NULL) {
#ifdef HAVE_COMPRESSION
        if (DB_IS_COMPRESSED(dbp)) {
            dbp->dup_compare = __bam_compress_dupcmp;
            t->compress_dup_compare = __bam_defcmp;
        } else
#endif
            dbp->dup_compare = __bam_defcmp;
    }

    __bam_map_flags(dbp, flagsp, &dbp->flags);
    return 0;

incompat:
    return (__db_ferr(dbp->env, "struct db->set_flags", 1));
}

/*
 *	Set the comparison function.
 */
int __bam_set_bt_compare(struct db *dbp, int (*func)(struct db *, const struct db_dbt *, const struct db_dbt *))
{

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_bt_compare");
    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;

    /*
     * Can't default the prefix routine if the user supplies a comparison
     * routine; shortening the keys can break their comparison algorithm.
     */
    t->bt_compare = func;
    if (t->bt_prefix == __bam_defpfx)
        t->bt_prefix = NULL;

    return 0;
}

/*
 *	Set the compression functions.
 */
int __bam_set_bt_compress(struct db *dbp,
    int (*compress)(struct db *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *),
    int (*decompress)(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *, struct db_dbt *, struct db_dbt *))
{
#ifdef HAVE_COMPRESSION

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_bt_compress");
    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;

    /* compression is incompatible with DB_RECNUM */
    if (f_isset(dbp->flags, DB_AM_RECNUM)) {
        __db_errx(dbp->env, DB_STR("1027", "compression cannot be used with DB_RECNUM"));
        return EINVAL;
    }

    /* compression is incompatible with DB_DUP without DB_DUPSORT */
    if (f_isset(dbp->flags, DB_AM_DUP) && !f_isset(dbp->flags, DB_AM_DUPSORT)) {
        __db_errx(dbp->env,
                  DB_STR("1028", "compression cannot be used with DB_DUP without DB_DUPSORT"));
        return EINVAL;
    }

    if (compress != 0 && decompress != 0) {
        t->bt_compress = compress;
        t->bt_decompress = decompress;
    } else if (compress == 0 && decompress == 0) {
        t->bt_compress = __bam_defcompress;
        t->bt_decompress = __bam_defdecompress;
    } else {
        __db_errx(
            dbp->env,
            DB_STR("1029", "to enable compression you need to supply both function arguments"));
        return EINVAL;
    }
    f_set(&dbp->flags, DB_AM_COMPRESS);

    /* Copy dup_compare to compress_dup_compare, and use the compression
       duplicate compare */
    if (f_isset(dbp->flags, DB_AM_DUPSORT)) {
        t->compress_dup_compare = dbp->dup_compare;
        dbp->dup_compare = __bam_compress_dupcmp;
    }

    return 0;
#else
    __db_errx(dbp->env, DB_STR("1030", "compression support has not been compiled in"));
    return EINVAL;
#endif
}

/*
 *	Get the minimum keys per page.
 */
int __bam_get_bt_minkey(struct db *dbp, uint32_t *bt_minkeyp)
{

    DB_ILLEGAL_METHOD(dbp, DB_OK_BTREE);

    BTREE *t = dbp->bt_internal;
    *bt_minkeyp = t->bt_minkey;
    return 0;
}

/*
 *	Copy the configuration of one struct db handle to another.
 */
void __bam_copy_config(struct db *src, struct db *dst, uint32_t nparts  __attribute__((unused)))
{

    BTREE *s = src->bt_internal;
    BTREE *d = dst->bt_internal;
    d->bt_compare = s->bt_compare;
    d->bt_minkey = s->bt_minkey;
    d->bt_minkey = s->bt_minkey;
    d->bt_prefix = s->bt_prefix;
#ifdef HAVE_COMPRESSION
    d->bt_compress = s->bt_compress;
    d->bt_decompress = s->bt_decompress;
    d->compress_dup_compare = s->compress_dup_compare;
#endif
}

/*
 *	Map Recno specific flags from public to the internal values.
 */
void __ram_map_flags(struct db *dbp __attribute__((unused)), uint32_t *inflagsp, uint32_t *outflagsp)
{
    if (fld_isset(*inflagsp, DB_RENUMBER)) {
        fld_set(&(*outflagsp), DB_AM_RENUMBER);
        fld_clear(&(*inflagsp), DB_RENUMBER);
    }
    if (fld_isset(*inflagsp, DB_SNAPSHOT)) {
        fld_set(&(*outflagsp), DB_AM_SNAPSHOT);
        fld_clear(&(*inflagsp), DB_SNAPSHOT);
    }
}

/*
 *	Set Recno specific flags.
 */
int __ram_set_flags(struct db *dbp, uint32_t *flagsp)
{

    uint32_t flags = *flagsp;
    if (flags_isset(flags, DB_RENUMBER | DB_SNAPSHOT)) {
        DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_flags");
        DB_ILLEGAL_METHOD(dbp, DB_OK_RECNO);
    }

    __ram_map_flags(dbp, flagsp, &dbp->flags);
    return 0;
}

/*
 *	Get the variable-length input record length.
 */
int __ram_get_re_len(struct db *dbp, uint32_t *re_lenp)
{
    BTREE *t;
    QUEUE *q;

    DB_ILLEGAL_METHOD(dbp, DB_OK_QUEUE | DB_OK_RECNO);

    /*
     * This has to work for all access methods, before or after opening the
     * database.  When the record length is set with __ram_set_re_len, the
     * value in both the BTREE and QUEUE structs will be correct.
     * Otherwise, this only makes sense after the database in opened, in
     * which case we know the type.
     */
    if (dbp->type == DB_QUEUE) {
        q = dbp->q_internal;
        *re_lenp = q->re_len;
    } else {
        t = dbp->bt_internal;
        *re_lenp = t->re_len;
    }

    return 0;
}

/*
 *	Get the fixed-length record pad character.
 */
int __ram_get_re_pad(struct db *dbp, int *re_padp)
{
    BTREE *t;
    QUEUE *q;

    DB_ILLEGAL_METHOD(dbp, DB_OK_QUEUE | DB_OK_RECNO);

    /*
     * This has to work for all access methods, before or after opening the
     * database.  When the record length is set with __ram_set_re_pad, the
     * value in both the BTREE and QUEUE structs will be correct.
     * Otherwise, this only makes sense after the database in opened, in
     * which case we know the type.
     */
    if (dbp->type == DB_QUEUE) {
        q = dbp->q_internal;
        *re_padp = q->re_pad;
    } else {
        t = dbp->bt_internal;
        *re_padp = t->re_pad;
    }

    return 0;
}

