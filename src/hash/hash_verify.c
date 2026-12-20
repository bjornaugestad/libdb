#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1999, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_dbt.h"
#include "dbinc/db_page.h"
#include "dbinc/db_verify.h"
#include "dbinc/btree.h"
#include "dbinc/hash.h"
#include "dbinc/lock.h"
#include "dbinc/mp.h"

static int __ham_dups_unsorted(struct db *, uint8_t *, uint32_t);
static int __ham_vrfy_bucket __P((struct db *, VRFY_DBINFO *, HMETA *, uint32_t, uint32_t));
static int __ham_vrfy_item __P((struct db *, VRFY_DBINFO *, db_pgno_t, PAGE *, uint32_t, uint32_t));

/*
 *	Verify the hash-specific part of a metadata page.
 *
 *	Note that unlike btree, we don't save things off, because we
 *	will need most everything again to verify each page and the
 *	amount of state here is significant.
 */
int __ham_vrfy_meta(struct db *dbp, VRFY_DBINFO *vdp, HMETA *m, db_pgno_t pgno, uint32_t flags)
{
    struct __env *env;
    HASH *hashp;
    VRFY_PAGEINFO *pip;
    int i, ret, t_ret, isbad;
    uint32_t pwr, mbucket;
    uint32_t (*hfunc)(struct db *, const void *, uint32_t);

    env = dbp->env;
    isbad = 0;

    ret = __db_vrfy_getpageinfo(vdp, pgno, &pip);
    if (ret != 0)
        return ret;

    hashp = dbp->h_internal;

    if (hashp != NULL && hashp->h_hash != NULL)
        hfunc = hashp->h_hash;
    else
        hfunc = __ham_func5;

    /*
     * If we came through __db_vrfy_pagezero, we have already checked the
     * common fields.  However, we used the on-disk metadata page, it may
     * have been stale.  We now have the page from mpool, so check that.
     */
    ret = __db_vrfy_meta(dbp, vdp, &m->dbmeta, pgno, flags);
    if (ret != 0) {
        if (ret == DB_VERIFY_BAD)
            isbad = 1;
        else
            goto err;
    }

    /* h_charkey */
    if (!flags_isset(flags, DB_NOORDERCHK))
        if (m->h_charkey != hfunc(dbp, CHARKEY, sizeof(CHARKEY))) {
            EPRINT(
                (env,
                 DB_STR_A(
                     "1096",
                     "Page %lu: database has custom hash function; reverify with DB_NOORDERCHK set",
                     "%lu"),
                 (unsigned long)pgno));
            /*
             * Return immediately;  this is probably a sign of user
             * error rather than database corruption, so we want to
             * avoid extraneous errors.
             */
            isbad = 1;
            goto err;
        }

    /* max_bucket must be less than the last pgno. */
    if (m->max_bucket > vdp->last_pgno) {
        EPRINT((env,
                DB_STR_A("1097", "Page %lu: Impossible max_bucket %lu on meta page", "%lu %lu"),
                (unsigned long)pgno, (unsigned long)m->max_bucket));
        /*
         * Most other fields depend somehow on max_bucket, so
         * we just return--there will be lots of extraneous
         * errors.
         */
        isbad = 1;
        goto err;
    }

    /*
     * max_bucket, high_mask and low_mask: high_mask must be one
     * less than the next power of two above max_bucket, and
     * low_mask must be one less than the power of two below it.
     */
    pwr = (m->max_bucket == 0) ? 1 : 1 << __db_log2(m->max_bucket + 1);
    if (m->high_mask != pwr - 1) {
        EPRINT((env,
                DB_STR_A("1098", "Page %lu: incorrect high_mask %lu, should be %lu", "%lu %lu %lu"),
                (unsigned long)pgno, (unsigned long)m->high_mask, (unsigned long)pwr - 1));
        isbad = 1;
    }
    pwr >>= 1;
    if (m->low_mask != pwr - 1) {
        EPRINT((env,
                DB_STR_A("1099", "Page %lu: incorrect low_mask %lu, should be %lu", "%lu %lu %lu"),
                (unsigned long)pgno, (unsigned long)m->low_mask, (unsigned long)pwr - 1));
        isbad = 1;
    }

    /* ffactor: no check possible. */
    pip->h_ffactor = m->ffactor;

    /*
     * nelem: just make sure it's not astronomical for now. This is the
     * same check that hash_upgrade does, since there was a bug in 2.X
     * which could make nelem go "negative".
     */
    if (m->nelem > 0x80000000) {
        EPRINT((env, DB_STR_A("1100", "Page %lu: suspiciously high nelem of %lu", "%lu %lu"),
                (unsigned long)pgno, (unsigned long)m->nelem));
        isbad = 1;
        pip->h_nelem = 0;
    } else
        pip->h_nelem = m->nelem;

    /* flags */
    if (f_isset((&m->dbmeta)->flags, DB_HASH_DUP))
        f_set(&pip->flags, VRFY_HAS_DUPS);
    if (f_isset((&m->dbmeta)->flags, DB_HASH_DUPSORT))
        f_set(&pip->flags, VRFY_HAS_DUPSORT);
    /* XXX: Why is the DB_HASH_SUBDB flag necessary? */

    /* spares array */
    for (i = 0; i < NCACHED && m->spares[i] != 0; i++) {
        /*
         * We set mbucket to the maximum bucket that would use a given
         * spares entry;  we want to ensure that it's always less
         * than last_pgno.
         */
        mbucket = (1 << i) - 1;
        if (BS_TO_PAGE(mbucket, m->spares) > vdp->last_pgno) {
            EPRINT((env, DB_STR_A("1101", "Page %lu: spares array entry %d is invalid", "%lu %d"),
                    (unsigned long)pgno, i));
            isbad = 1;
        }
    }

err:
    if ((t_ret = __db_vrfy_putpageinfo(env, vdp, pip)) != 0 && ret == 0)
        ret = t_ret;
    if (flags_isset(flags, DB_SALVAGE) && (t_ret = __db_salvage_markdone(vdp, pgno)) != 0 && ret == 0)
        ret = t_ret;
    return ((ret == 0 && isbad == 1) ? DB_VERIFY_BAD : ret);
}

/*
 *	Verify hash page.
 */
int __ham_vrfy(struct db *dbp, VRFY_DBINFO *vdp, PAGE *h, db_pgno_t pgno, uint32_t flags)
{
    DBC *dbc;
    VRFY_PAGEINFO *pip;
    uint32_t ent, himark, inpend;
    db_indx_t *inp;
    int isbad, ret, t_ret;

    struct __env *env = dbp->env;
    isbad = 0;

    ret = __db_vrfy_getpageinfo(vdp, pgno, &pip);
    if (ret != 0)
        return ret;

    if (page_get_type(h) != P_HASH && page_get_type(h) != P_HASH_UNSORTED) {
        ret = __db_unknown_path(env, "__ham_vrfy");
        goto err;
    }

    /* Verify and save off fields common to all PAGEs. */
    ret = __db_vrfy_datapage(dbp, vdp, h, pgno, flags);
    if (ret != 0) {
        if (ret == DB_VERIFY_BAD)
            isbad = 1;
        else
            goto err;
    }

    /*
     * Verify inp[].  Each offset from 0 to NUM_ENT(h) must be lower
     * than the previous one, higher than the current end of the inp array,
     * and lower than the page size.
     *
     * In any case, we return immediately if things are bad, as it would
     * be unsafe to proceed.
     */
    inp = p_inp(dbp, h);
    for (ent = 0, himark = dbp->pgsize, inpend = (uint32_t)((uint8_t *)inp - (uint8_t *)h);
         ent < page_get_entries(h); ent++)
        if (inp[ent] >= himark) {
            EPRINT(
                (env,
                 DB_STR_A("1102", "Page %lu: item %lu is out of order or nonsensical", "%lu %lu"),
                 (unsigned long)pgno, (unsigned long)ent));
            isbad = 1;
            goto err;
        } else if (inpend >= himark) {
            EPRINT((env, DB_STR_A("1103", "Page %lu: entries array collided with data", "%lu"),
                    (unsigned long)pgno));
            isbad = 1;
            goto err;

        } else {
            himark = inp[ent];
            inpend += sizeof(db_indx_t);
            ret = __ham_vrfy_item(dbp, vdp, pgno, h, ent, flags);
            if (ret != 0)
                goto err;
        }

    if ((ret = __db_cursor_int(dbp, vdp->thread_info, NULL, DB_HASH, PGNO_INVALID, 0,
                               DB_LOCK_INVALIDID, &dbc)) != 0)
        return ret;
    if (!flags_isset(flags, DB_NOORDERCHK) && page_get_type(h) == P_HASH &&
        (ret = __ham_verify_sorted_page(dbc, h)) != 0)
        isbad = 1;

err:
    if ((t_ret = __db_vrfy_putpageinfo(env, vdp, pip)) != 0 && ret == 0)
        ret = t_ret;
    return ret == 0 && isbad == 1 ? DB_VERIFY_BAD : ret;
}

/*
 *	Given a hash page and an offset, sanity-check the item itself,
 *	and save off any overflow items or off-page dup children as necessary.
 */
static int __ham_vrfy_item(struct db *dbp, VRFY_DBINFO *vdp, db_pgno_t pgno, PAGE *h, uint32_t i,
    uint32_t flags)
{
    HOFFDUP hod;
    HOFFPAGE hop;
    VRFY_CHILDINFO child;
    VRFY_PAGEINFO *pip;
    db_indx_t offset, len, dlen, elen;
    int ret, t_ret;
    uint8_t *databuf;

    ret = __db_vrfy_getpageinfo(vdp, pgno, &pip);
    if (ret != 0)
        return ret;

    switch (HPAGE_TYPE(dbp, h, i)) {
    case H_KEYDATA:
        /* Nothing to do here--everything but the type field is data */
        break;
    case H_DUPLICATE:
        /* Are we a datum or a key?  Better be the former. */
        if (i % 2 == 0) {
            EPRINT((dbp->env,
                    DB_STR_A("1104", "Page %lu: hash key stored as duplicate item %lu", "%lu %lu"),
                    (unsigned long)pip->pgno, (unsigned long)i));
        }
        /*
         * Dups are encoded as a series within a single HKEYDATA,
         * in which each dup is surrounded by a copy of its length
         * on either side (so that the series can be walked in either
         * direction.  We loop through this series and make sure
         * each dup is reasonable.
         *
         * Note that at this point, we've verified item i-1, so
         * it's safe to use LEN_HKEYDATA (which looks at inp[i-1]).
         */
        len = LEN_HKEYDATA(dbp, h, dbp->pgsize, i);
        databuf = HKEYDATA_DATA(p_entry(dbp, h, i));
        for (offset = 0; offset < len; offset += DUP_SIZE(dlen)) {
            memcpy(&dlen, databuf + offset, sizeof(db_indx_t));

            /* Make sure the length is plausible. */
            if (offset + DUP_SIZE(dlen) > len) {
                EPRINT((dbp->env,
                        DB_STR_A("1105", "Page %lu: duplicate item %lu has bad length", "%lu %lu"),
                        (unsigned long)pip->pgno, (unsigned long)i));
                ret = DB_VERIFY_BAD;
                goto err;
            }

            /*
             * Make sure the second copy of the length is the
             * same as the first.
             */
            memcpy(&elen, databuf + offset + dlen + sizeof(db_indx_t), sizeof(db_indx_t));
            if (elen != dlen) {
                EPRINT((dbp->env,
                        DB_STR_A("1106", "Page %lu: duplicate item %lu has two different lengths",
                                 "%lu %lu"),
                        (unsigned long)pip->pgno, (unsigned long)i));
                ret = DB_VERIFY_BAD;
                goto err;
            }
        }
        f_set(&pip->flags, VRFY_HAS_DUPS);
        if (!flags_isset(flags, DB_NOORDERCHK) && __ham_dups_unsorted(dbp, databuf, len))
            f_set(&pip->flags, VRFY_DUPS_UNSORTED);
        break;
    case H_OFFPAGE:
        /* Offpage item.  Make sure pgno is sane, save off. */
        memcpy(&hop, p_entry(dbp, h, i), HOFFPAGE_SIZE);
        if (!IS_VALID_PGNO(hop.pgno) || hop.pgno == pip->pgno || hop.pgno == PGNO_INVALID) {
            EPRINT((dbp->env,
                    DB_STR_A("1107", "Page %lu: offpage item %lu has bad pgno %lu", "%lu %lu %lu"),
                    (unsigned long)pip->pgno, (unsigned long)i, (unsigned long)hop.pgno));
            ret = DB_VERIFY_BAD;
            goto err;
        }
        memset(&child, 0, sizeof(VRFY_CHILDINFO));
        child.pgno = hop.pgno;
        child.type = V_OVERFLOW;
        child.tlen = hop.tlen; /* This will get checked later. */
        ret = __db_vrfy_childput(vdp, pip->pgno, &child);
        if (ret != 0)
            goto err;
        break;
    case H_OFFDUP:
        /* Offpage duplicate item.  Same drill. */
        memcpy(&hod, p_entry(dbp, h, i), HOFFDUP_SIZE);
        if (!IS_VALID_PGNO(hod.pgno) || hod.pgno == pip->pgno || hod.pgno == PGNO_INVALID) {
            EPRINT((dbp->env,
                    DB_STR_A("1108", "Page %lu: offpage item %lu has bad page number", "%lu %lu"),
                    (unsigned long)pip->pgno, (unsigned long)i));
            ret = DB_VERIFY_BAD;
            goto err;
        }
        memset(&child, 0, sizeof(VRFY_CHILDINFO));
        child.pgno = hod.pgno;
        child.type = V_DUPLICATE;
        ret = __db_vrfy_childput(vdp, pip->pgno, &child);
        if (ret != 0)
            goto err;
        f_set(&pip->flags, VRFY_HAS_DUPS);
        break;
    default:
        EPRINT((dbp->env, DB_STR_A("1109", "Page %lu: item %lu has bad type", "%lu %lu"),
                (unsigned long)pip->pgno, (unsigned long)i));
        ret = DB_VERIFY_BAD;
        break;
    }

err:
    if ((t_ret = __db_vrfy_putpageinfo(dbp->env, vdp, pip)) != 0 && ret == 0)
        ret = t_ret;
    return ret;
}

/*
 *	Verify the structure of a hash database.
 */
int __ham_vrfy_structure(struct db *dbp, VRFY_DBINFO *vdp, db_pgno_t meta_pgno, uint32_t flags)
{
    HMETA *m;
    VRFY_PAGEINFO *pip;
    int isbad, p, ret, t_ret;
    db_pgno_t pgno;
    uint32_t bucket, spares_entry;

    DB_MPOOLFILE *mpf = dbp->mpf;
    struct db *pgset = vdp->pgset;
    PAGE *h = NULL;
    ret = isbad = 0;

    ret = __db_vrfy_pgset_get(pgset, vdp->thread_info, vdp->txn, meta_pgno, &p);
    if (ret != 0)
        return ret;
    if (p != 0) {
        EPRINT((dbp->env, DB_STR_A("1110", "Page %lu: Hash meta page referenced twice", "%lu"),
                (unsigned long)meta_pgno));
        return DB_VERIFY_BAD;
    }
    ret = __db_vrfy_pgset_inc(pgset, vdp->thread_info, vdp->txn, meta_pgno);
    if (ret != 0)
        return ret;

    /* Get the meta page;  we'll need it frequently. */
    if ((ret = __memp_fget(mpf, &meta_pgno, vdp->thread_info, NULL, 0, &m)) != 0)
        return ret;

    /* Loop through bucket by bucket. */
    for (bucket = 0; bucket <= m->max_bucket; bucket++)
        if ((ret = __ham_vrfy_bucket(dbp, vdp, m, bucket, flags)) != 0) {
            if (ret == DB_VERIFY_BAD)
                isbad = 1;
            else
                goto err;
        }

    /*
     * There may be unused hash pages corresponding to buckets
     * that have been allocated but not yet used.  These may be
     * part of the current doubling above max_bucket, or they may
     * correspond to buckets that were used in a transaction
     * that then aborted.
     *
     * Loop through them, as far as the spares array defines them,
     * and make sure they're all empty.
     *
     * Note that this should be safe, since we've already verified
     * that the spares array is sane.
     */
    for (bucket = m->max_bucket + 1; spares_entry = __db_log2(bucket + 1),
        spares_entry < NCACHED && m->spares[spares_entry] != 0;
         bucket++) {
        pgno = BS_TO_PAGE(bucket, m->spares);
        ret = __db_vrfy_getpageinfo(vdp, pgno, &pip);
        if (ret != 0)
            goto err;

        /* It's okay if these pages are totally zeroed;  unmark it. */
        f_clear(&pip->flags, VRFY_IS_ALLZEROES);

        /* It's also OK if this page is simply invalid. */
        if (pip->type == P_INVALID) {
            ret = __db_vrfy_putpageinfo(dbp->env, vdp, pip);
            if (ret != 0)
                goto err;
            continue;
        }

        if (pip->type != P_HASH && pip->type != P_HASH_UNSORTED) {
            EPRINT((dbp->env,
                    DB_STR_A("1111", "Page %lu: hash bucket %lu maps to non-hash page", "%lu %lu"),
                    (unsigned long)pgno, (unsigned long)bucket));
            isbad = 1;
        } else if (pip->entries != 0) {
            EPRINT(
                (dbp->env,
                 DB_STR_A("1112", "Page %lu: non-empty page in unused hash bucket %lu", "%lu %lu"),
                 (unsigned long)pgno, (unsigned long)bucket));
            isbad = 1;
        } else {
            ret = __db_vrfy_pgset_get(pgset, vdp->thread_info, vdp->txn, pgno, &p);
            if (ret != 0)
                goto err;
            if (p != 0) {
                EPRINT((dbp->env, DB_STR_A("1113", "Page %lu: above max_bucket referenced", "%lu"),
                        (unsigned long)pgno));
                isbad = 1;
            } else {
                ret = __db_vrfy_pgset_inc(pgset, vdp->thread_info, vdp->txn, pgno);
                if (ret != 0)
                    goto err;
                ret = __db_vrfy_putpageinfo(dbp->env, vdp, pip);
                if (ret != 0)
                    goto err;
                continue;
            }
        }

        /* If we got here, it's an error. */
        (void)__db_vrfy_putpageinfo(dbp->env, vdp, pip);
        goto err;
    }

err:
    if ((t_ret = __memp_fput(mpf, vdp->thread_info, m, dbp->priority)) != 0)
        return t_ret;
    if (h != NULL && (t_ret = __memp_fput(mpf, vdp->thread_info, h, dbp->priority)) != 0)
        return t_ret;
    return ((isbad == 1 && ret == 0) ? DB_VERIFY_BAD : ret);
}

/*
 *	Verify a given bucket.
 */
static int __ham_vrfy_bucket(struct db *dbp, VRFY_DBINFO *vdp, HMETA *m, uint32_t bucket, uint32_t flags)
{
    struct __env *env;
    HASH *hashp;
    VRFY_CHILDINFO *child;
    VRFY_PAGEINFO *mip, *pip;
    int ret, t_ret, isbad, p;
    db_pgno_t pgno, next_pgno;
    DBC *cc;
    uint32_t (*hfunc)(struct db *, const void *, uint32_t);

    env = dbp->env;
    isbad = 0;
    pip = NULL;
    cc = NULL;

    hashp = dbp->h_internal;
    if (hashp != NULL && hashp->h_hash != NULL)
        hfunc = hashp->h_hash;
    else
        hfunc = __ham_func5;

    ret = __db_vrfy_getpageinfo(vdp, dbmeta_get_pgno(&m->dbmeta), &mip);
    if (ret != 0)
        return ret;

    /* Calculate the first pgno for this bucket. */
    pgno = BS_TO_PAGE(bucket, m->spares);

    ret = __db_vrfy_getpageinfo(vdp, pgno, &pip);
    if (ret != 0)
        goto err;

    /*
     * Hash pages that nothing has ever hashed to may never have actually
     * come into existence, it is possible, and legal, for the first page in
     * a bucket to not exist.  This flag would have been set in
     * __db_vrfy_walkpages.
     */
    if (f_isset(pip->flags, VRFY_NONEXISTENT))
        goto err;

    /* Make sure we got a plausible page number. */
    if (pgno > vdp->last_pgno || (pip->type != P_HASH && pip->type != P_HASH_UNSORTED)) {
        EPRINT((env, DB_STR_A("1114", "Page %lu: impossible first page in bucket %lu", "%lu %lu"),
                (unsigned long)pgno, (unsigned long)bucket));
        /* Unsafe to continue. */
        isbad = 1;
        goto err;
    }

    if (pip->prev_pgno != PGNO_INVALID) {
        EPRINT(
            (env,
             DB_STR_A("1115", "Page %lu: first page in hash bucket %lu has a prev_pgno", "%lu %lu"),
             (unsigned long)pgno, (unsigned long)bucket));
        isbad = 1;
    }

    /*
     * Set flags for dups and sorted dups.
     */
    flags |= f_isset(mip->flags, VRFY_HAS_DUPS) ? DB_ST_DUPOK : 0;
    flags |= f_isset(mip->flags, VRFY_HAS_DUPSORT) ? DB_ST_DUPSORT : 0;

    /* Loop until we find a fatal bug, or until we run out of pages. */
    for (;;) {
        /* Provide feedback on our progress to the application. */
        if (!flags_isset(flags, DB_SALVAGE))
            __db_vrfy_struct_feedback(dbp, vdp);

        ret = __db_vrfy_pgset_get(vdp->pgset, vdp->thread_info, vdp->txn, pgno, &p);
        if (ret != 0)
            goto err;
        if (p != 0) {
            EPRINT((env, DB_STR_A("1116", "Page %lu: hash page referenced twice", "%lu"),
                    (unsigned long)pgno));
            isbad = 1;
            /* Unsafe to continue. */
            goto err;
        } else if ((ret = __db_vrfy_pgset_inc(vdp->pgset, vdp->thread_info, vdp->txn, pgno)) != 0)
            goto err;

        /*
         * Hash pages that nothing has ever hashed to may never
         * have actually come into existence, and may appear to be
         * entirely zeroed.  This is acceptable, and since there's
         * no real way for us to know whether this has actually
         * occurred, we clear the "wholly zeroed" flag on every
         * hash page.  A wholly zeroed page, by nature, will appear
         * to have no flags set and zero entries, so should
         * otherwise verify correctly.
         */
        f_clear(&pip->flags, VRFY_IS_ALLZEROES);

        /* If we have dups, our meta page had better know about it. */
        if (f_isset(pip->flags, VRFY_HAS_DUPS) && !f_isset(mip->flags, VRFY_HAS_DUPS)) {
            EPRINT(
                (env,
                 DB_STR_A("1117", "Page %lu: duplicates present in non-duplicate database", "%lu"),
                 (unsigned long)pgno));
            isbad = 1;
        }

        /*
         * If the database has sorted dups, this page had better
         * not have unsorted ones.
         */
        if (f_isset(mip->flags, VRFY_HAS_DUPSORT) && f_isset(pip->flags, VRFY_DUPS_UNSORTED)) {
            EPRINT((env, DB_STR_A("1118", "Page %lu: unsorted dups in sorted-dup database", "%lu"),
                    (unsigned long)pgno));
            isbad = 1;
        }

        /* Walk overflow chains and offpage dup trees. */
        ret = __db_vrfy_childcursor(vdp, &cc);
        if (ret != 0)
            goto err;
        for (ret = __db_vrfy_ccset(cc, pip->pgno, &child); ret == 0;
             ret = __db_vrfy_ccnext(cc, &child))
            if (child->type == V_OVERFLOW) {
                if ((ret = __db_vrfy_ovfl_structure(dbp, vdp, child->pgno, child->tlen,
                                                    flags | DB_ST_OVFL_LEAF)) != 0) {
                    if (ret == DB_VERIFY_BAD)
                        isbad = 1;
                    else
                        goto err;
                }
            } else if (child->type == V_DUPLICATE) {
                ret = __db_vrfy_duptype(dbp, vdp, child->pgno, flags);
                if (ret != 0) {
                    isbad = 1;
                    continue;
                }
                if ((ret = __bam_vrfy_subtree(dbp, vdp, child->pgno, NULL, NULL,
                                              flags | DB_ST_RECNUM | DB_ST_DUPSET | DB_ST_TOPLEVEL,
                                              NULL, NULL, NULL)) != 0) {
                    if (ret == DB_VERIFY_BAD)
                        isbad = 1;
                    else
                        goto err;
                }
            }
        /* Close the cursor on vdp, open one on dbp */
        ret = __db_vrfy_ccclose(cc);
        if (ret != 0)
            goto err;
        if ((ret = __db_cursor_int(dbp, vdp->thread_info, NULL, DB_HASH, PGNO_INVALID, 0,
                                   DB_LOCK_INVALIDID, &cc)) != 0)
            goto err;
        /* If it's safe to check that things hash properly, do so. */
        if (isbad == 0 && !flags_isset(flags, DB_NOORDERCHK) &&
            (ret = __ham_vrfy_hashing(cc, pip->entries, m, bucket, pgno, flags, hfunc)) != 0) {
            if (ret == DB_VERIFY_BAD)
                isbad = 1;
            else
                goto err;
        }

        next_pgno = pip->next_pgno;
        ret = __db_vrfy_putpageinfo(env, vdp, pip);

        pip = NULL;
        if (ret != 0)
            goto err;

        if (next_pgno == PGNO_INVALID)
            break; /* End of the bucket. */

        /* We already checked this, but just in case... */
        if (!IS_VALID_PGNO(next_pgno)) {
            EPRINT((env, DB_STR_A("1119", "Page %lu: hash page has bad next_pgno", "%lu"),
                    (unsigned long)pgno));
            isbad = 1;
            goto err;
        }

        ret = __db_vrfy_getpageinfo(vdp, next_pgno, &pip);
        if (ret != 0)
            goto err;

        if (pip->prev_pgno != pgno) {
            EPRINT((env, DB_STR_A("1120", "Page %lu: hash page has bad prev_pgno", "%lu"),
                    (unsigned long)next_pgno));
            isbad = 1;
        }
        pgno = next_pgno;
    }

err:
    if (cc != NULL && ((t_ret = __db_vrfy_ccclose(cc)) != 0) && ret == 0)
        ret = t_ret;
    if (mip != NULL && ((t_ret = __db_vrfy_putpageinfo(env, vdp, mip)) != 0) && ret == 0)
        ret = t_ret;
    if (pip != NULL && ((t_ret = __db_vrfy_putpageinfo(env, vdp, pip)) != 0) && ret == 0)
        ret = t_ret;
    return ((ret == 0 && isbad == 1) ? DB_VERIFY_BAD : ret);
}

/*
 *	Verify that all items on a given hash page hash correctly.
 */
int __ham_vrfy_hashing(DBC *dbc, uint32_t nentries, HMETA *m, uint32_t thisbucket, db_pgno_t pgno,
    uint32_t flags, uint32_t (*hfunc)(struct db *, const void *, uint32_t))
{
    struct db_dbt dbt;
    DB_THREAD_INFO *ip;
    PAGE *h;
    db_indx_t i;
    int ret, t_ret, isbad;
    uint32_t hval, bucket;

    struct db *dbp = dbc->dbp;
    DB_MPOOLFILE *mpf = dbp->mpf;
    ret = isbad = 0;

    memset(&dbt, 0, sizeof(struct db_dbt));
    f_set(&(&dbt)->flags, DB_DBT_REALLOC);
    int enter_ret = env_enter(dbp->env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    if ((ret = __memp_fget(mpf, &pgno, ip, NULL, 0, &h)) != 0)
        return ret;

    for (i = 0; i < nentries; i += 2) {
        /*
         * We've already verified the page integrity and that of any
         * overflow chains linked off it;  it is therefore safe to use
         * __db_ret.  It's also not all that much slower, since we have
         * to copy every hash item to deal with alignment anyway;  we
         * can tweak this a bit if this proves to be a bottleneck,
         * but for now, take the easy route.
         */
        if ((ret = __db_ret(dbc, h, i, &dbt, NULL, NULL)) != 0)
            goto err;
        hval = hfunc(dbp, dbt.data, dbt.size);

        bucket = hval & m->high_mask;
        if (bucket > m->max_bucket)
            bucket = bucket & m->low_mask;

        if (bucket != thisbucket) {
            EPRINT((dbp->env, DB_STR_A("1121", "Page %lu: item %lu hashes incorrectly", "%lu %lu"),
                    (unsigned long)pgno, (unsigned long)i));
            isbad = 1;
        }
    }

err:
    if (dbt.data != NULL)
        free(dbt.data);
    t_ret = __memp_fput(mpf, ip, h, dbp->priority);
    if (t_ret != 0)
        return t_ret;

    return ((ret == 0 && isbad == 1) ? DB_VERIFY_BAD : ret);
}

/*
 *	Safely dump out anything that looks like a key on an alleged
 *	hash page.
 */
int __ham_salvage(struct db *dbp, VRFY_DBINFO *vdp, db_pgno_t pgno, PAGE *h, void *handle,
    int (*callback)(void *, const void *), uint32_t flags)
{
    struct db_dbt dbt, key_dbt, unkdbt;
    db_pgno_t dpgno;
    int ret, err_ret, t_ret;
    uint32_t himark, i, ovfl_bufsz;
    uint8_t *hk, *p;
    void *buf, *key_buf;
    db_indx_t dlen, len, tlen;

    memset(&dbt, 0, sizeof(struct db_dbt));
    dbt.flags = DB_DBT_REALLOC;

    dbt_init(&unkdbt, "UNKNOWN", sizeof("UNKNOWN") - 1);

    err_ret = 0;

    /*
     * Allocate a buffer for overflow items.  Start at one page;
     * __db_safe_goff will realloc as needed.
     */
    ret = __os_malloc(dbp->env, dbp->pgsize, &buf);
    if (ret != 0)
        return ret;
    ovfl_bufsz = dbp->pgsize;

    himark = dbp->pgsize;
    for (i = 0;; i++) {
        /* If we're not aggressive, break when we hit NUM_ENT(h). */
        if (!flags_isset(flags, DB_AGGRESSIVE) && i >= page_get_entries(h))
            break;

        /*
         * Verify the current item. If we're beyond NUM_ENT errors are
         * expected and ignored.
         */
        ret = __db_vrfy_inpitem(dbp, h, pgno, i, 0, flags, &himark, NULL);
        /* If this returned a fatality, it's time to break. */
        if (ret == DB_VERIFY_FATAL) {
            if (i >= page_get_entries(h))
                ret = 0;
            break;
        } else if (ret != 0 && i >= page_get_entries(h)) {
            /* Not a reportable error, but don't salvage item. */
            ret = 0;
        } else if (ret == 0) {
            /* Set len to total entry length. */
            len = LEN_HITEM(dbp, h, dbp->pgsize, i);
            hk = p_entry(dbp, h, i);
            if (len == 0 || len > dbp->pgsize ||
                (uint32_t)(hk + len - (uint8_t *)h) > dbp->pgsize) {
                /* Item is unsafely large; skip it. */
                err_ret = DB_VERIFY_BAD;
                continue;
            }
            switch (HPAGE_PTYPE(hk)) {
            case H_KEYDATA:
                /* Update len to size of item. */
                len = LEN_HKEYDATA(dbp, h, dbp->pgsize, i);
keydata:
                memcpy(buf, HKEYDATA_DATA(hk), len);
                dbt.size = len;
                dbt.data = buf;
                ret = __db_vrfy_prdbt(&dbt, 0, " ", handle, callback, 0, 0, vdp);
                if (ret != 0)
                    err_ret = ret;
                break;
            case H_OFFPAGE:
                if (len < HOFFPAGE_SIZE) {
                    err_ret = DB_VERIFY_BAD;
                    continue;
                }
                memcpy(&dpgno, HOFFPAGE_PGNO(hk), sizeof(dpgno));
                ret = __db_safe_goff(dbp, vdp, dpgno, &dbt, &buf, &ovfl_bufsz, flags);
                if (ret != 0) {
                    err_ret = ret;
                    (void)__db_vrfy_prdbt(&unkdbt, 0, " ", handle, callback, 0, 0, vdp);
                    /* fallthrough to end of case */
                } else if ((ret = __db_vrfy_prdbt(&dbt, 0, " ", handle, callback, 0, 0, vdp)) != 0)
                    err_ret = ret;
                break;
            case H_OFFDUP:
                if (len < HOFFDUP_SIZE) {
                    err_ret = DB_VERIFY_BAD;
                    continue;
                }
                memcpy(&dpgno, HOFFDUP_PGNO(hk), sizeof(dpgno));
                /* UNKNOWN iff pgno is bad or we're a key. */
                if (!IS_VALID_PGNO(dpgno) || (i % 2 == 0)) {
                    ret = __db_vrfy_prdbt(&unkdbt, 0, " ", handle, callback, 0, 0, vdp);
                    if (ret != 0)
                        err_ret = ret;
                } else if ((ret = __db_salvage_duptree(dbp, vdp, dpgno, &dbt, handle, callback,
                                                       flags | DB_SA_SKIPFIRSTKEY)) != 0)
                    err_ret = ret;
                break;
            case H_DUPLICATE:
                /*
                 * This is an on-page duplicate item, iterate
                 * over the duplicate set, printing out
                 * key/data pairs.
                 */
                len = LEN_HKEYDATA(dbp, h, dbp->pgsize, i);
                /*
                 * If this item is at an even index it must be
                 * a key item and it should never be of type
                 * H_DUPLICATE. If we are in aggressive mode,
                 * print the item out as a normal key, and let
                 * the user resolve the discrepancy.
                 */
                if (i % 2 == 0) {
                    err_ret = ret;
                    if (flags_isset(flags, DB_AGGRESSIVE))
                        goto keydata;
                    break;
                }

                /*
                 * Check to ensure that the item size is
                 * greater than the smallest possible on page
                 * duplicate.
                 */
                if (len < HKEYDATA_SIZE(2 * sizeof(db_indx_t))) {
                    err_ret = DB_VERIFY_BAD;
                    continue;
                }

                /*
                 * Copy out the key from the dbt, it is still
                 * present from the previous pass.
                 */
                memset(&key_dbt, 0, sizeof(key_dbt));
                ret = __os_malloc(dbp->env, dbt.size, &key_buf);
                if (ret != 0)
                    return ret;
                memcpy(key_buf, buf, dbt.size);
                key_dbt.data = key_buf;
                key_dbt.size = dbt.size;
                key_dbt.flags = DB_DBT_USERMEM;

                /* Loop until we hit the total length. */
                for (tlen = 0; tlen + sizeof(db_indx_t) < len;
                     tlen += dlen + 2 * sizeof(db_indx_t)) {
                    /*
                     * Print the key for every duplicate
                     * item. Except the first dup, since
                     * the key was already output once by
                     * the previous iteration.
                     */
                    if (tlen != 0) {
                        ret = __db_vrfy_prdbt(&key_dbt, 0, " ", handle, callback, 0, 0,
                                                   vdp);
                        if (ret != 0)
                            err_ret = ret;
                    }
                    p = HKEYDATA_DATA(hk) + tlen;
                    memcpy(&dlen, p, sizeof(db_indx_t));
                    p += sizeof(db_indx_t);
                    /*
                     * If dlen is too long, print all the
                     * rest of the dup set in a chunk.
                     */
                    if (dlen + tlen + sizeof(db_indx_t) > len) {
                        dlen = len - (tlen + sizeof(db_indx_t));
                        err_ret = DB_VERIFY_BAD;
                    }
                    memcpy(buf, p, dlen);
                    dbt.size = dlen;
                    dbt.data = buf;
                    ret = __db_vrfy_prdbt(&dbt, 0, " ", handle, callback, 0, 0, vdp);
                    if (ret != 0)
                        err_ret = ret;
                }
                free(key_buf);
                break;
            default:
                if (!flags_isset(flags, DB_AGGRESSIVE))
                    break;
                err_ret = DB_VERIFY_BAD;
                break;
            }
        }
    }

    free(buf);
    t_ret = __db_salvage_markdone(vdp, pgno);
    if (t_ret != 0)
        return t_ret;
    return ((ret == 0 && err_ret != 0) ? err_ret : ret);
}

/*
 *	Return the set of hash pages corresponding to the given
 *	known-good meta page.
 */
int __ham_meta2pgset(struct db *dbp, VRFY_DBINFO *vdp, HMETA *hmeta, struct db *pgset)
{
    PAGE *h;
    db_pgno_t pgno;
    uint32_t bucket, totpgs;
    int ret, val;

    DB_THREAD_INFO *ip = vdp->thread_info;

    DB_ASSERT(dbp->env, pgset != NULL);

    DB_MPOOLFILE *mpf = dbp->mpf;
    totpgs = 0;

    /*
     * Loop through all the buckets, pushing onto pgset the corresponding
     * page(s) for each one.
     */
    for (bucket = 0; bucket <= hmeta->max_bucket; bucket++) {
        pgno = BS_TO_PAGE(bucket, hmeta->spares);

        /*
         * We know the initial pgno is safe because the spares array has
         * been verified.
         *
         * Safely walk the list of pages in this bucket.
         */
        for (;;) {
            if ((ret = __memp_fget(mpf, &pgno, ip, NULL, 0, &h)) != 0)
                return ret;
            if (page_get_type(h) == P_HASH || page_get_type(h) == P_HASH_UNSORTED) {

                /*
                 * Make sure we don't go past the end of
                 * pgset.
                 */
                if (++totpgs > vdp->last_pgno) {
                    (void)__memp_fput(mpf, ip, h, dbp->priority);
                    return DB_VERIFY_BAD;
                }
                ret = __db_vrfy_pgset_inc(pgset, vdp->thread_info, vdp->txn, pgno);
                if (ret != 0) {
                    (void)__memp_fput(mpf, ip, h, dbp->priority);
                    return ret;
                }

                pgno = page_get_next_pgno(h);
            } else
                pgno = PGNO_INVALID;

            ret = __memp_fput(mpf, ip, h, dbp->priority);
            if (ret != 0)
                return ret;

            /* If the new pgno is wonky, go onto the next bucket. */
            if (!IS_VALID_PGNO(pgno) || pgno == PGNO_INVALID)
                break;

            /*
             * If we've touched this page before, we have a cycle;
             * go on to the next bucket.
             */
            ret = __db_vrfy_pgset_get(pgset, vdp->thread_info, vdp->txn, pgno, &val);
            if (ret != 0)
                return ret;
            if (val != 0)
                break;
        }
    }
    return 0;
}

/*
 *	Takes a known-safe hash duplicate set and its total length.
 *	Returns 1 if there are out-of-order duplicates in this set,
 *	0 if there are not.
 */
static int __ham_dups_unsorted(struct db *dbp, uint8_t *buf, uint32_t len)
{
    struct db_dbt a, b;
    db_indx_t offset, dlen;
    int (*func)(struct db *, const struct db_dbt *, const struct db_dbt *);

    memset(&a, 0, sizeof(struct db_dbt));
    memset(&b, 0, sizeof(struct db_dbt));

    func = (dbp->dup_compare == NULL) ? __bam_defcmp : dbp->dup_compare;

    /*
     * Loop through the dup set until we hit the end or we find
     * a pair of dups that's out of order.  b is always the current
     * dup, a the one before it.
     */
    for (offset = 0; offset < len; offset += DUP_SIZE(dlen)) {
        memcpy(&dlen, buf + offset, sizeof(db_indx_t));
        b.data = buf + offset + sizeof(db_indx_t);
        b.size = dlen;

        if (a.data != NULL && func(dbp, &a, &b) > 0)
            return 1;

        a.data = b.data;
        a.size = b.size;
    }

    return 0;
}
