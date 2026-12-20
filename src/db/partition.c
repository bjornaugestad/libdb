#include "dbinc/db_dbt.h"
#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_lock.h"
#include "dbinc/db_compact.h"
#include "dbinc/db_key_range.h"
#include "dbinc/db_env.h"
#include "dbinc/db_page.h"
#include "dbinc/db_verify.h"
#include "dbinc/btree.h"
#ifdef HAVE_HASH
#include "dbinc/hash.h"
#endif
#include "dbinc/lock.h"
#include "dbinc/mp.h"
#include "dbinc/partition.h"
#include "dbinc/txn.h"
#include "dbinc/db_am.h"
#ifdef HAVE_PARTITION

static void partition_alloc_error(struct __env *env, size_t size)
{
    __db_errx(env, DB_STR_A("0644", "Partition open failed to allocate %zu bytes", "%zu"), size);
}

/*
 * Support for sorting keys.  Keys must be sorted using the btree
 * compare function so if we call qsort in __partition_setup_keys
 * we use this structure to pass the DBP and compare function.
 */
struct key_sort {
    struct db *dbp;
    struct db_dbt *key;
    int (*compare)(struct db *, const struct db_dbt *, const struct db_dbt *);
};

/*
 * Allocate a partition cursor and copy flags to the partition cursor.
 * Not passed:
 *	DBC_PARTITIONED -- the subcursors are not.
 *	DBC_OWN_LID -- the arg dbc owns the lock id.
 *	DBC_WRITECURSOR DBC_WRITER -- CDS locking happens on
 *				the whole struct db, not the partition.
 */
#define GET_PART_CURSOR(dbc, new_dbc, part_id)                                                     \
    do {                                                                                           \
        struct db *__part_dbp;                                                                            \
        __part_dbp = part->handles[part_id];                                                       \
        if ((ret = __db_cursor_int(__part_dbp, (dbc)->thread_info, (dbc)->txn, __part_dbp->type,   \
                                   PGNO_INVALID, 0, (dbc)->locker, &new_dbc)) != 0)                \
            goto err;                                                                              \
        (new_dbc)->flags =                                                                         \
            (dbc)->flags & ~(DBC_PARTITIONED | DBC_OWN_LID | DBC_WRITECURSOR | DBC_WRITER);        \
    } while (0)

/*
 * Search for the correct partition.
 */
static inline void __part_search( struct db *dbp, DB_PARTITION *part, struct db_dbt *key, uint32_t *part_idp)
{
    db_indx_t base, limit;
    int (*func)(struct db *, const struct db_dbt *, const struct db_dbt *);

    DB_ASSERT(dbp->env, part->nparts != 0);

    func = ((BTREE *)dbp->bt_internal)->bt_compare;
    DB_BINARY_SEARCH_FOR(base, limit, part->nparts, O_INDX)
    {
        db_indx_t indx;
        DB_BINARY_SEARCH_INCR(indx, base, limit, O_INDX);
        int cmp = func(dbp, key, &part->keys[indx]);
        if (cmp == 0) {
            *part_idp = indx;
            return;
        }
        if (cmp > 0)
            DB_BINARY_SEARCH_SHIFT_BASE(indx, base, limit, O_INDX);
    }
    *part_idp = base == 0 ? 0 : base - 1;
}

/*
 *	Initialize the partition structure.
 * Called when the meta data page is read in during database open or
 * when partition keys or a callback are set.
 */
int __partition_init( struct db *dbp, uint32_t flags)
{
    DB_PARTITION *part;
    int ret;

    if ((part = dbp->p_internal) != NULL) {
        if ((flags_isset(flags, DBMETA_PART_RANGE) && f_isset(part->flags, PART_CALLBACK)) ||
            (flags_isset(flags, DBMETA_PART_CALLBACK) && f_isset(part->flags, PART_RANGE))) {
            __db_errx(dbp->env, DB_STR("0645", "Cannot specify callback and range keys."));
            return EINVAL;
        }
    } else {
        part = calloc(1, sizeof(*part));
        ret = 0;
        if (part == NULL) {
            ret = errno;
            __db_err(dbp->env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(*part)));
        }
        if (ret != 0)
            return ret;
    }

    if (flags_isset(flags, DBMETA_PART_RANGE))
        f_set(&part->flags, PART_RANGE);
    if (flags_isset(flags, DBMETA_PART_CALLBACK))
        f_set(&part->flags, PART_CALLBACK);
    dbp->p_internal = part;
    /* Set up AM-specific methods that do not require an open. */
    dbp->db_am_rename = __part_rename;
    dbp->db_am_remove = __part_remove;
    return 0;
}
/*
 *	Set the partitioning keys or callback function.
 * This routine must be called prior to creating the database.
 */

int __partition_set(struct db *dbp, uint32_t parts, struct db_dbt *keys, uint32_t (*callback)(struct db *, struct db_dbt *key))
{
    DB_PARTITION *part;
    int ret;

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_partition");
    struct __env *env = dbp->dbenv->env;

    if (parts < 2) {
        __db_errx(env, DB_STR("0646", "Must specify at least 2 partitions."));
        return EINVAL;
    }

    if (keys == NULL && callback == NULL) {
        __db_errx(env, DB_STR("0647", "Must specify either keys or a callback."));
        return EINVAL;
    }
    if (keys != NULL && callback != NULL) {
bad:
        __db_errx(env, DB_STR("0648", "May not specify both keys and a callback."));
        return EINVAL;
    }

    if ((ret = __partition_init(dbp, keys != NULL ? DBMETA_PART_RANGE : DBMETA_PART_CALLBACK)) != 0)
        return ret;
    part = dbp->p_internal;

    if ((part->keys != NULL && callback != NULL) || (part->callback != NULL && keys != NULL))
        goto bad;

    part->nparts = parts;
    part->keys = keys;
    part->callback = callback;

    return 0;
}

/*
 *	Set the directories for creating the partition databases.
 * They must be in the environment.
 */
int __partition_set_dirs(struct db *dbp, const char **dirp)
{
    DB_PARTITION *part;
    int i, ret;
    const char **dir;
    char *cp, **part_dirs, **pd;

    DB_ILLEGAL_AFTER_OPEN(dbp, "struct db->set_partition_dirs");
    DB_ENV *dbenv = dbp->dbenv;
    struct __env *env = dbp->env;

    uint32_t ndirs = 1;
    uint32_t slen = 0;
    for (dir = dirp; *dir != NULL; dir++) {
        if (env_isset_flags(env, ENV_DBLOCAL))
            slen += (uint32_t)strlen(*dir) + 1;
        ndirs++;
    }

    slen += sizeof(char *) * ndirs;
    ret = __os_malloc(env, slen, &part_dirs);
    if (ret != 0)
        return EINVAL;
    memset(part_dirs, 0, slen);

    cp = (char *)part_dirs + (sizeof(char *) * ndirs);
    pd = part_dirs;
    for (dir = dirp; *dir != NULL; dir++, pd++) {
        if (env_isset_flags(env, ENV_DBLOCAL)) {
            (void)strcpy(cp, *dir);
            *pd = cp;
            cp += strlen(*dir) + 1;
            continue;
        }
        for (i = 0; i < dbenv->data_next; i++)
            if (strcmp(*dir, dbenv->db_data_dir[i]) == 0)
                break;
        if (i == dbenv->data_next) {
            __db_errx(dbp->env, DB_STR_A("0649", "Directory not in environment list %s", "%s"),
                      *dir);
            free(part_dirs);
            return EINVAL;
        }
        *pd = dbenv->db_data_dir[i];
    }

    if ((part = dbp->p_internal) == NULL) {
        ret = __partition_init(dbp, 0);
        if (ret != 0)
            return ret;
        part = dbp->p_internal;
    }

    part->dirs = (const char **)part_dirs;

    return 0;
}

static int __part_key_cmp(const void *a, const void *b)
{

    const struct key_sort *ka = a;
    const struct key_sort *kb = b;
    return (ka->compare(ka->dbp, ka->key, kb->key));
}

/*
 *	Get the partition keys into memory, or put them to disk if we
 * are creating a partitioned database.
 */
static int __partition_setup_keys(DBC *dbc, DB_PARTITION *part, DBMETA *meta, uint32_t flags)
{
    BTREE *t;
    struct db_dbt data = { 0 }, key = { 0 }, *keys, *kp;
    uint32_t ds, j;
    void *dd;
    struct key_sort *ks = NULL;
    int have_keys, ret;
    int (*compare)(struct db *, const struct db_dbt *, const struct db_dbt *);
    void *dp;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    /* Need to just read the main database. */
    dbp->p_internal = NULL;
    have_keys = 0;

    /* First verify that things what we expect. */
    if ((ret = __dbc_get(dbc, &key, &data, DB_FIRST)) != 0) {
        if (ret != DB_NOTFOUND)
            goto err;
        if (f_isset(part->flags, PART_CALLBACK)) {
            ret = 0;
            goto done;
        }
        if (!flags_isset(flags, DB_CREATE) && !f_isset(dbp->flags, DB_AM_RECOVER) && !flags_isset(flags, DB_RDWRMASTER)) {
            __db_errx(env, DB_STR("0659", "No range keys found."));
            ret = EINVAL;
            goto err;
        }
    } else {
        if (f_isset(part->flags, PART_CALLBACK)) {
            __db_errx(env, DB_STR("0660", "Keys found and callback set."));
            ret = EINVAL;
            goto err;
        }
        if (key.size != 0) {
            __db_errx(env, DB_STR("0661", "Partition key 0 is not empty."));
            ret = EINVAL;
            goto err;
        }
        have_keys = 1;
    }

    if (flags_isset(flags, DB_CREATE) && have_keys == 0) {
        /* Insert the keys into the master database. */
        for (uint32_t i = 0; i < part->nparts - 1; i++) {
            ret = __db_put(dbp, dbc->thread_info, dbc->txn, &part->keys[i], &data, 0);
            if (ret != 0)
                goto err;
        }

        /*
         * Insert the "0" pointer.  All records less than the first
         * given key go into this partition.  We must use the default
         * compare to insert this key, otherwise it might not be first.
         */
        t = dbc->dbp->bt_internal;
        compare = t->bt_compare;
        t->bt_compare = __bam_defcmp;
        memset(&key, 0, sizeof(key));
        ret = __db_put(dbp, dbc->thread_info, dbc->txn, &key, &data, 0);
        t->bt_compare = compare;
        if (ret != 0)
            goto err;
    }
done:
    if (f_isset(part->flags, PART_RANGE)) {
        /*
         * Allocate one page to hold the keys plus space at the
         * end of the buffer to put an array of DBTs.  If there
         * is not enough space __dbc_get will return how much
         * is needed and we realloc.
         */
        size_t alloc_size = meta->pagesize + sizeof(struct db_dbt) * part->nparts;
        ret = __os_malloc(env, alloc_size, &part->data);
        if (ret != 0) {
            partition_alloc_error(env, alloc_size);
            goto err;
        }
        memset(&key, 0, sizeof key);
        memset(&data, 0, sizeof data);
        data.data = part->data;
        data.ulen = meta->pagesize;
        data.flags = DB_DBT_USERMEM;
again:
        if ((ret = __dbc_get(dbc, &key, &data, DB_FIRST | DB_MULTIPLE_KEY)) == DB_BUFFER_SMALL) {
            ret = __os_realloc(env, data.size + (sizeof(struct db_dbt) * part->nparts), &part->data);
            if (ret !=
                0)
                goto err;
            data.data = part->data;
            data.ulen = data.size;
            goto again;
        }
        if (ret == 0) {
            /*
             * They passed in keys, they must match.
             */
            keys = NULL;
            compare = NULL;
            if (have_keys == 1 && (keys = part->keys) != NULL) {
                t = dbc->dbp->bt_internal;
                compare = t->bt_compare;
                ret = __os_malloc(env, (part->nparts - 1) * sizeof(struct key_sort), &ks);
                if (ret !=
                    0)
                    goto err;
                for (j = 0; j < part->nparts - 1; j++) {
                    ks[j].dbp = dbc->dbp;
                    ks[j].compare = compare;
                    ks[j].key = &keys[j];
                }

                qsort(ks, (size_t)part->nparts - 1, sizeof(struct key_sort), __part_key_cmp);
            }
            dp = db_multiple_init(&data);
            part->keys = (struct db_dbt *)((uint8_t *)part->data + data.size);
            j = 0;
            for (kp = part->keys; kp < &part->keys[part->nparts]; kp++, j++) {
                db_multiple_key_next(&dp, &data, &kp->data, &kp->size, &dd, &ds);
                if (dp == NULL) {
                    ret = DB_NOTFOUND;
                    break;
                }
                /* Only the key is needed here; the iterator also returns data. */
                (void)dd;
                (void)ds;
                if (keys != NULL && j != 0 && compare(dbc->dbp, ks[j - 1].key, kp) != 0) {
                    if (kp->data == NULL && f_isset(dbp->flags, DB_AM_RECOVER))
                        goto err;
                    __db_errx(env, DB_STR_A("0662", "Partition key %d does not match", "%d"), j);
                    ret = EINVAL;
                    goto err;
                }
            }
        }
    }
    if (ret == DB_NOTFOUND && f_isset(dbp->flags, DB_AM_RECOVER))
        ret = 0;

err:
    dbp->p_internal = part;
    free(ks);
    return ret;
}


/*
 * Check for a consistent meta data page and parameters when opening a
 * partitioned database.
 */
static int __partition_chk_meta(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, uint32_t flags)
{
    struct db_lock metalock;
    int ret, t_ret;

    DBC *dbc = NULL;
    DBMETA *meta = NULL;
    lock_init(&metalock);
    DB_PARTITION *part = dbp->p_internal;
    DB_MPOOLFILE *mpf = dbp->mpf;
    struct __env *env = dbp->env;
    ret = 0;

    /* Get a cursor on the main db.  */
    dbp->p_internal = NULL;
    ret = __db_cursor(dbp, ip, txn, &dbc, 0);
    if (ret != 0)
        goto err;

    /* Get the metadata page. */
    db_pgno_t base_pgno = PGNO_BASE_MD;
    ret = __db_lget(dbc, 0, base_pgno, DB_LOCK_READ, 0, &metalock);
    if (ret != 0)
        goto err;
    ret = __memp_fget(mpf, &base_pgno, ip, dbc->txn, 0, &meta);
    if (ret != 0)
        goto err;

    if (meta->magic != DB_HASHMAGIC && (meta->magic != DB_BTREEMAGIC || f_isset(meta->flags, BTM_RECNO))) {
        __db_errx(env,
                  DB_STR("0650", "Partitioning may only specified on BTREE and HASH databases."));
        ret = EINVAL;
        goto err;
    }
    if (!fld_isset(meta->metaflags, DBMETA_PART_RANGE | DBMETA_PART_CALLBACK)) {
        __db_errx(env, DB_STR("0651", "Partitioning specified on a non-partitioned database."));
        ret = EINVAL;
        goto err;
    }

    if ((f_isset(part->flags, PART_RANGE) && fld_isset(meta->metaflags, DBMETA_PART_CALLBACK)) ||
        (f_isset(part->flags, PART_CALLBACK) && fld_isset(meta->metaflags, DBMETA_PART_RANGE))) {
        __db_errx(env, DB_STR("0652", "Incompatible partitioning specified."));
        ret = EINVAL;
        goto err;
    }

    if (fld_isset(meta->metaflags, DBMETA_PART_CALLBACK) && part->callback == NULL &&
        !env_is_recovering(env) && !f_isset(dbp->flags, DB_AM_RECOVER) && !flags_isset(flags, DB_RDWRMASTER)) {
        __db_errx(env, DB_STR("0653", "Partition callback not specified."));
        ret = EINVAL;
        goto err;
    }

    if (f_isset(dbp->flags, DB_AM_RECNUM)) {
        __db_errx(env,
                  DB_STR("0654", "Record numbers are not supported in partitioned databases."));
        ret = EINVAL;
        goto err;
    }

    if (part->nparts == 0) {
        if (flags_isset(flags, DB_CREATE) && meta->nparts == 0) {
            __db_errx(env, DB_STR("0655", "Zero paritions specified."));
            ret = EINVAL;
            goto err;
        } else
            part->nparts = meta->nparts;
    } else if (meta->nparts != 0 && part->nparts != meta->nparts) {
        __db_errx(env, DB_STR("0656", "Number of partitions does not match."));
        ret = EINVAL;
        goto err;
    }

    if (meta->magic == DB_HASHMAGIC) {
        if (!f_isset(part->flags, PART_CALLBACK)) {
            __db_errx(env, DB_STR("0657", "Hash database must specify a partition callback."));
            ret = EINVAL;
        }
    } else if (meta->magic != DB_BTREEMAGIC) {
        __db_errx(env, DB_STR("0658", "Partitioning only supported on BTREE nad HASH."));
        ret = EINVAL;
    } else
        ret = __partition_setup_keys(dbc, part, meta, flags);

err: /* Put the metadata page back. */
    if (meta != NULL && (t_ret = __memp_fput(mpf, ip, meta, dbc->priority)) != 0 && ret == 0)
        ret = t_ret;
    if ((t_ret = __LPUT(dbc, metalock)) != 0 && ret == 0)
        ret = t_ret;

    if (dbc != NULL && (t_ret = __dbc_close(dbc)) != 0 && ret == 0)
        ret = t_ret;

    dbp->p_internal = part;
    return ret;
}

/*
 *	Open/create a partitioned database.
 */
int __partition_open(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *fname, DBTYPE type,
    uint32_t flags, int mode, int do_open)
{
    struct db *part_db;
    DBC *dbc;
    uint32_t cq_i, part_id;
    int ret;

    DB_PARTITION *part = dbp->p_internal;
    struct __env *env = dbp->dbenv->env;
    char *name = NULL;

    if ((ret = __partition_chk_meta(dbp, ip, txn, flags)) != 0 && do_open)
        goto err;

    {
        size_t alloc_num = part->nparts;
        size_t alloc_size = sizeof(*part->handles);
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        part->handles = calloc(alloc_num, alloc_size);
        ret = 0;
        if (part->handles == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0) {
        partition_alloc_error(env, part->nparts * sizeof(*part->handles));
        goto err;
    }

    DB_ASSERT(env, fname != NULL);
    if ((ret = __os_malloc(env, strlen(fname) + PART_LEN + 1, &name)) != 0) {
        partition_alloc_error(env, strlen(fname) + PART_LEN + 1);
        goto err;
    }

    char *sp = name;
    const char *np = __db_rpath(fname);
    if (np == NULL)
        np = fname;
    else {
        np++;
        (void)strncpy(name, fname, (size_t)(np - fname));
        sp = name + (np - fname);
    }

    if (f_isset(dbp->flags, DB_AM_RECOVER))
        goto done;
    const char **dirp = part->dirs;
    for (part_id = 0; part_id < part->nparts; part_id++) {
        ret = __db_create_internal(&part->handles[part_id], dbp->env, 0);
        if (ret != 0)
            goto err;

        part_db = part->handles[part_id];
        part_db->flags = f_isset(dbp->flags, ~(DB_AM_CREATED | DB_AM_CREATED_MSTR | DB_AM_OPEN_CALLED));
        f_set(&part_db->flags, DB_AM_PARTDB);
        part_db->adj_fileid = dbp->adj_fileid;
        part_db->pgsize = dbp->pgsize;
        part_db->priority = dbp->priority;
        part_db->db_append_recno = dbp->db_append_recno;
        part_db->db_feedback = dbp->db_feedback;
        part_db->dup_compare = dbp->dup_compare;
        part_db->app_private = dbp->app_private;
        part_db->api_internal = dbp->api_internal;

        if (dbp->type == DB_BTREE)
            __bam_copy_config(dbp, part_db, part->nparts);
#ifdef HAVE_HASH
        if (dbp->type == DB_HASH)
            __ham_copy_config(dbp, part_db, part->nparts);
#endif

        (void)sprintf(sp, PART_NAME, np, part_id);
        if (do_open) {
            /*
             * Cycle through the directory names passed in,
             * if any.
             */
            if (dirp != NULL && (part_db->dirname = *dirp++) == NULL) {
                part_db->dirname = *(dirp = part->dirs);
                dirp++;
            }
            if ((ret = __db_open(part_db, ip, txn, name, NULL, type, flags, mode, PGNO_BASE_MD)) !=
                0)
                goto err;
        } else if ((ret = __os_strdup(env, name, &part_db->fname)) != 0)
            goto err;
    }

    /* Get rid of the cursor used to open the database its the wrong type */
done:
    for (cq_i = 0; cq_i < DB_CURSOR_NPART; cq_i++)
        while ((dbc = cq_free_first(&dbp->cq_parts[cq_i].free_queue)) != NULL)
            if ((ret = __dbc_destroy(dbc)) != 0)
                goto donebreak;
donebreak:

    if (0) {
err:
        (void)__partition_close(dbp, txn, 0);
    }
    free(name);
    return ret;
}

/*
 *	Get the partition callback function.
 */
int __partition_get_callback(struct db *dbp, uint32_t *parts, uint32_t (**callback)(struct db *, struct db_dbt *key))
{

    DB_PARTITION *part = dbp->p_internal;
    /* Only return populated results if partitioned using callbacks. */
    if (part != NULL && !f_isset(part->flags, PART_CALLBACK))
        part = NULL;
    if (parts != NULL)
        *parts = (part != NULL ? part->nparts : 0);
    if (callback != NULL)
        *callback = (part != NULL ? part->callback : NULL);

    return 0;
}

/*
 *	Get partition keys.
 */
int __partition_get_keys(struct db *dbp, uint32_t *parts, struct db_dbt **keys)
{

    DB_PARTITION *part = dbp->p_internal;
    /* Only return populated results if partitioned using ranges. */
    if (part != NULL && !f_isset(part->flags, PART_RANGE))
        part = NULL;
    if (parts != NULL)
        *parts = (part != NULL ? part->nparts : 0);
    if (keys != NULL)
        *keys = (part != NULL ? &part->keys[1] : NULL);

    return 0;
}

/*
 *	Get partition dirs.
 */
int __partition_get_dirs( struct db *dbp, const char ***dirpp)
{
    DB_PARTITION *part;
    uint32_t i;
    int ret;

    struct __env *env = dbp->env;
    if ((part = dbp->p_internal) == NULL) {
        *dirpp = NULL;
        return 0;
    }
    if (!f_isset(dbp->flags, DB_AM_OPEN_CALLED)) {
        *dirpp = part->dirs;
        return 0;
    }

    /*
     * We build a list once when asked.  The original directory list,
     * if any, was discarded at open time.
     */
    if ((*dirpp = part->dirs) != NULL)
        return 0;

    {
        size_t alloc_num = sizeof(char *);
        size_t alloc_size = part->nparts + 1;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        part->dirs = calloc(alloc_num, alloc_size);
        ret = 0;
        if (part->dirs == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0)
        return ret;

    for (i = 0; i < part->nparts; i++)
        part->dirs[i] = part->handles[i]->dirname;

    *dirpp = part->dirs;
    return 0;
}

/*
 *	Close interface to partitioned cursors.
 */
static int __partc_close(DBC *dbc, db_pgno_t root_pgno __attribute__((unused)),
    int *rmroot __attribute__((unused)))
{

    PART_CURSOR *cp = (PART_CURSOR *)dbc->internal;

    if (cp->sub_cursor == NULL)
        return 0;
    int ret = __dbc_close(cp->sub_cursor);
    cp->sub_cursor = NULL;
    return ret;
}

/*
 *	Delete interface to partitioned cursors.
 */
static int __partc_del(DBC *dbc, uint32_t flags)
{
    PART_CURSOR *cp = (PART_CURSOR *)dbc->internal;

    if (f_isset(dbc->flags, DBC_WRITER | DBC_WRITECURSOR))
        f_set(&(cp->sub_cursor)->flags, DBC_WRITER);
    return (__dbc_del(cp->sub_cursor, flags));
}

/*
 *	Destroy a single cursor.
 */
static int __partc_destroy(DBC *dbc)
{

    PART_CURSOR *cp = (PART_CURSOR *)dbc->internal;

    /* Discard the structure. Don't recurse. */
    free(cp);

    return 0;
}

/*
 *	cursor get opeartion on a partitioned database.
 */
static int __partc_get_pp(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ignore_lease, ret;

    struct db *dbp = dbc->dbp;
    struct __env *env = dbp->env;

    ignore_lease = flags_isset(flags, DB_IGNORE_LEASE) ? 1 : 0;
    flags_clear(&flags, DB_IGNORE_LEASE);
    ret = __dbc_get_arg(dbc, key, data, flags);
    if (ret != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    DEBUG_LREAD(dbc, dbc->txn, "DBcursor->get",
                flags == DB_SET || flags == DB_SET_RANGE ? key : NULL, NULL, flags);

    ret = __partc_get(dbc, key, data, flags);
    /*
     * Check for master leases.
     */
    if (ret == 0 && IS_REP_MASTER(env) && IS_USING_LEASES(env) && !ignore_lease)
        ret = __rep_lease_check(env, 1);

    env_leave(env, ip);
    __dbt_userfree(key, NULL, data);
    return ret;
}

/*
 *	cursor put opeartion on a partitioned cursor.
 */
static int __partc_put(DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags, db_pgno_t *pgnop)
{
    DBC *new_dbc;
    int ret;

    struct db *dbp = dbc->dbp;
    PART_CURSOR *cp = (PART_CURSOR *)dbc->internal;
    uint32_t part_id = cp->part_id;
    DB_PARTITION *part = dbp->p_internal;
    *pgnop = PGNO_INVALID;

    switch (flags) {
    case DB_KEYFIRST:
    case DB_KEYLAST:
    case DB_NODUPDATA:
    case DB_NOOVERWRITE:
    case DB_OVERWRITE_DUP:
        if (f_isset(part->flags, PART_CALLBACK)) {
            part_id = part->callback(dbp, key) % part->nparts;
            break;
        }
        __part_search(dbp, part, key, &part_id);
        break;
    default:
        break;
    }

    if ((new_dbc = cp->sub_cursor) == NULL || cp->part_id != part_id) {
        if ((ret = __db_cursor_int(part->handles[part_id], dbc->thread_info, dbc->txn,
                                   part->handles[part_id]->type, PGNO_INVALID, 0, dbc->locker,
                                   &new_dbc)) != 0)
            goto err;
    }

    if (f_isset(dbc->flags, DBC_WRITER | DBC_WRITECURSOR))
        f_set(&new_dbc->flags, DBC_WRITER);
    ret = __dbc_put(new_dbc, key, data, flags);
    if (ret != 0)
        goto err;

    if (new_dbc != cp->sub_cursor) {
        if (cp->sub_cursor != NULL) {
            ret = __dbc_close(cp->sub_cursor);
            if (ret != 0)
                goto err;
            cp->sub_cursor = NULL;
        }
        cp->sub_cursor = new_dbc;
        cp->part_id = part_id;
    }

    return 0;

err:
    if (new_dbc != NULL && cp->sub_cursor != new_dbc)
        (void)__dbc_close(new_dbc);
    return ret;
}

/*
 *	Writelock interface to partitioned cursors.
 */
static int __partc_writelock(DBC *dbc)
{
    PART_CURSOR *cp = (PART_CURSOR *)dbc->internal;

    return (cp->sub_cursor->am_writelock(cp->sub_cursor));
}

/*
 *	Initialize the access private portion of a cursor
 */
int __partc_init( DBC *dbc)
{
    int ret;

    struct __env *env = dbc->env;

    /* Allocate/initialize the internal structure. */
    if (dbc->internal == NULL) {
        dbc->internal = calloc(1, sizeof(PART_CURSOR));
        ret = 0;
        if (dbc->internal == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", (size_t)(1), (size_t)(sizeof(PART_CURSOR)));
        }
        if (ret != 0)
            return ret;
    }

    /* Initialize methods. */
    dbc->close = dbc->c_close = __dbc_close_pp;
    dbc->cmp = __dbc_cmp_pp;
    dbc->count = dbc->c_count = __dbc_count_pp;
    dbc->del = dbc->c_del = __dbc_del_pp;
    dbc->dup = dbc->c_dup = __dbc_dup_pp;
    dbc->get = dbc->c_get = __partc_get_pp;
    dbc->pget = dbc->c_pget = __dbc_pget_pp;
    dbc->put = dbc->c_put = __dbc_put_pp;
    dbc->am_bulk = NULL;
    dbc->am_close = __partc_close;
    dbc->am_del = __partc_del;
    dbc->am_destroy = __partc_destroy;
    dbc->am_get = NULL;
    dbc->am_put = __partc_put;
    dbc->am_writelock = __partc_writelock;

    /* We avoid swapping partition cursors since we swap the sub cursors */
    f_set(&dbc->flags, DBC_PARTITIONED);

    return 0;
}
/*
 *	cursor get opeartion on a partitioned database.
 */
int __partc_get( DBC *dbc, struct db_dbt *key, struct db_dbt *data, uint32_t flags)
{
    int ret, retry, search;

    struct db *dbp = dbc->dbp;
    PART_CURSOR *cp = (PART_CURSOR *)dbc->internal;
    DBC *orig_dbc = cp->sub_cursor;
    DB_PARTITION *part = dbp->p_internal;

    DBC *new_dbc = NULL;
    retry = search = 0;
    uint32_t part_id = cp->part_id;
    uint32_t multi = flags & ~DB_OPFLAGS_MASK;

    switch (flags & DB_OPFLAGS_MASK) {
    case DB_CURRENT:
        break;
    case DB_FIRST:
        part_id = 0;
        retry = 1;
        break;
    case DB_GET_BOTH:
    case DB_GET_BOTHC:
    case DB_GET_BOTH_RANGE:
        search = 1;
        break;
    case DB_SET_RANGE:
        search = 1;
        retry = 1;
        break;
    case DB_LAST:
        part_id = part->nparts - 1;
        retry = 1;
        break;
    case DB_NEXT:
    case DB_NEXT_NODUP:
        if (orig_dbc == NULL)
            part_id = 0;
        else
            part_id = cp->part_id;
        retry = 1;
        break;
    case DB_NEXT_DUP:
        break;
    case DB_PREV:
    case DB_PREV_NODUP:
        if (orig_dbc == NULL)
            part_id = part->nparts - 1;
        else
            part_id = cp->part_id;
        retry = 1;
        break;
    case DB_PREV_DUP:
        break;
    case DB_SET:
        search = 1;
        break;
    default:
        return (__db_unknown_flag(dbp->env, "__partc_get", flags));
    }

    /*
     * If we need to find the partition to start on, then
     * do a binary search of the in memory partition table.
     */
    if (search == 1 && f_isset(part->flags, PART_CALLBACK))
        part_id = part->callback(dbp, key) % part->nparts;
    else if (search == 1)
        __part_search(dbp, part, key, &part_id);

    /* Get a new cursor if necessary */
    if (orig_dbc == NULL || cp->part_id != part_id) {
        GET_PART_CURSOR(dbc, new_dbc, part_id);
    } else
        new_dbc = orig_dbc;

    while ((ret = __dbc_get(new_dbc, key, data, flags)) == DB_NOTFOUND && retry == 1) {
        switch (flags & DB_OPFLAGS_MASK) {
        case DB_FIRST:
        case DB_NEXT:
        case DB_NEXT_NODUP:
        case DB_SET_RANGE:
            if (++part_id < part->nparts) {
                flags = DB_FIRST | multi;
                break;
            }
            goto err;
        case DB_LAST:
        case DB_PREV:
        case DB_PREV_NODUP:
            if (part_id-- > 0) {
                flags = DB_LAST | multi;
                break;
            }
            goto err;
        default:
            goto err;
        }

        if (new_dbc != orig_dbc && (ret = __dbc_close(new_dbc)) != 0)
            goto err;
        GET_PART_CURSOR(dbc, new_dbc, part_id);
    }

    if (ret != 0)
        goto err;

    /* Success: swap original and new cursors. */
    if (new_dbc != orig_dbc) {
        if (orig_dbc != NULL) {
            cp->sub_cursor = NULL;
            ret = __dbc_close(orig_dbc);
            if (ret != 0)
                goto err;
        }
        cp->sub_cursor = new_dbc;
        cp->part_id = part_id;
    }

    return 0;

err:
    if (new_dbc != NULL && new_dbc != orig_dbc)
        (void)__dbc_close(new_dbc);
    return ret;
}

/*
 *	Close a partitioned database.
 */
int __partition_close( struct db *dbp, DB_TXN *txn, uint32_t flags)
{
    struct db **pdbp;
    DB_PARTITION *part;
    uint32_t i;
    int ret, t_ret;

    if ((part = dbp->p_internal) == NULL)
        return 0;

    ret = 0;

    if ((pdbp = part->handles) != NULL) {
        for (i = 0; i < part->nparts; i++, pdbp++)
            if (*pdbp != NULL && (t_ret = __db_close(*pdbp, txn, flags)) != 0 && ret == 0)
                ret = t_ret;
        free(part->handles);
    }
    free((char **)part->dirs);
    free((char **)part->data);
    free(part);
    dbp->p_internal = NULL;

    return ret;
}

/*
 *	Sync a partitioned database.
 */
int __partition_sync(struct db *dbp)
{
    struct db **pdbp;
    uint32_t i;
    int ret, t_ret;

    ret = 0;
    DB_PARTITION *part = dbp->p_internal;

    if ((pdbp = part->handles) != NULL) {
        for (i = 0; i < part->nparts; i++, pdbp++)
            if (*pdbp != NULL && f_isset((*pdbp)->flags, DB_AM_OPEN_CALLED) &&
                (t_ret = __memp_fsync((*pdbp)->mpf)) != 0 && ret == 0)
                ret = t_ret;
    }
    if ((t_ret = __memp_fsync(dbp->mpf)) != 0 && ret == 0)
        ret = t_ret;

    return ret;
}

/*
 *	Stat a partitioned database.
 */
int __partition_stat( DBC *dbc, void *spp, uint32_t flags)
{
    struct db *dbp, **pdbp;
    struct db_btree_stat *fsp, *bsp;
#ifdef HAVE_HASH
    struct db_hash_stat *hfsp, *hsp;
#endif
    DBC *new_dbc;
    uint32_t i;
    int ret;

    dbp = dbc->dbp;
    DB_PARTITION *part = dbp->p_internal;
    fsp = NULL;
#ifdef HAVE_HASH
    hfsp = NULL;
#endif

    pdbp = part->handles;
    for (i = 0; i < part->nparts; i++, pdbp++) {
        if ((ret = __db_cursor_int(*pdbp, dbc->thread_info, dbc->txn, (*pdbp)->type, PGNO_INVALID,
                                   0, dbc->locker, &new_dbc)) != 0)
            goto err;
        switch (new_dbc->dbtype) {
        case DB_BTREE:
            if ((ret = __bam_stat(new_dbc, &bsp, flags)) != 0)
                goto err;
            if (fsp == NULL) {
                fsp = bsp;
                *(struct db_btree_stat **)spp = fsp;
            } else {
                fsp->bt_nkeys += bsp->bt_nkeys;
                fsp->bt_ndata += bsp->bt_ndata;
                fsp->bt_pagecnt += bsp->bt_pagecnt;
                if (fsp->bt_levels < bsp->bt_levels)
                    fsp->bt_levels = bsp->bt_levels;
                fsp->bt_int_pg += bsp->bt_int_pg;
                fsp->bt_leaf_pg += bsp->bt_leaf_pg;
                fsp->bt_dup_pg += bsp->bt_dup_pg;
                fsp->bt_over_pg += bsp->bt_over_pg;
                fsp->bt_free += bsp->bt_free;
                fsp->bt_int_pgfree += bsp->bt_int_pgfree;
                fsp->bt_leaf_pgfree += bsp->bt_leaf_pgfree;
                fsp->bt_dup_pgfree += bsp->bt_dup_pgfree;
                fsp->bt_over_pgfree += bsp->bt_over_pgfree;
                free(bsp);
            }
            break;
#ifdef HAVE_HASH
        case DB_HASH:
            if ((ret = __ham_stat(new_dbc, &hsp, flags)) != 0)
                goto err;
            if (hfsp == NULL) {
                hfsp = hsp;
                *(struct db_hash_stat **)spp = hfsp;
            } else {
                hfsp->hash_nkeys += hsp->hash_nkeys;
                hfsp->hash_ndata += hsp->hash_ndata;
                hfsp->hash_pagecnt += hsp->hash_pagecnt;
                hfsp->hash_ffactor += hsp->hash_ffactor;
                hfsp->hash_buckets += hsp->hash_buckets;
                hfsp->hash_free += hsp->hash_free;
                hfsp->hash_bfree += hsp->hash_bfree;
                hfsp->hash_bigpages += hsp->hash_bigpages;
                hfsp->hash_big_bfree += hsp->hash_big_bfree;
                hfsp->hash_overflows += hsp->hash_overflows;
                hfsp->hash_ovfl_free += hsp->hash_ovfl_free;
                hfsp->hash_dup += hsp->hash_dup;
                hfsp->hash_dup_free += hsp->hash_dup_free;
                free(hsp);
            }
            break;
#endif
        default:
            break;
        }
        ret = __dbc_close(new_dbc);
        if (ret != 0)
            goto err;
    }
    return 0;

err:
    if (fsp != NULL)
        free(fsp);
    *(struct db_btree_stat **)spp = NULL;
    return ret;
}

/*
 *	Truncate a database.
 */
int __part_truncate( DBC *dbc, uint32_t *countp)
{
    DBC *new_dbc;
    uint32_t count, i;
    int ret, t_ret;

    struct db *dbp = dbc->dbp;
    DB_PARTITION *part = dbp->p_internal;
    struct db **pdbp = part->handles;
    ret = 0;

    if (countp != NULL)
        *countp = 0;
    for (i = 0; ret == 0 && i < part->nparts; i++, pdbp++) {
        if ((ret = __db_cursor_int(*pdbp, dbc->thread_info, dbc->txn, (*pdbp)->type, PGNO_INVALID,
                                   0, dbc->locker, &new_dbc)) != 0)
            break;
        switch (dbp->type) {
        case DB_BTREE:
        case DB_RECNO:
            ret = __bam_truncate(new_dbc, &count);
            break;
        case DB_HASH:
#ifdef HAVE_HASH
            ret = __ham_truncate(new_dbc, &count);
            break;
#endif
        case DB_QUEUE:
        case DB_UNKNOWN:
        default:
            ret = __db_unknown_type(dbp->env, "struct db->truncate", dbp->type);
            count = 0;
            break;
        }
        if ((t_ret = __dbc_close(new_dbc)) != 0 && ret == 0)
            ret = t_ret;
        if (countp != NULL)
            *countp += count;
    }

    return ret;
}

/*
 * compact a partitioned database.
 */
int __part_compact( struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, struct db_dbt *start, struct db_dbt *stop, struct db_compact *c_data, uint32_t flags, struct db_dbt *end)
{
    uint32_t i;

    DB_PARTITION *part = dbp->p_internal;
    struct db **pdbp = part->handles;
    int ret = 0;

    for (i = 0; ret == 0 && i < part->nparts; i++, pdbp++) {
        switch (dbp->type) {
        case DB_HASH:
        case DB_BTREE:
        case DB_RECNO:
            ret = __db_compact_int(*pdbp, ip, txn, start, stop, c_data, flags, end);
            break;

        default:
            ret = __dbh_am_chk(dbp, DB_OK_BTREE);
            break;
        }
    }
    return ret;
}

/*
 *	reset the lsns on each partition.
 */
int __part_lsn_reset( struct db *dbp, DB_THREAD_INFO *ip)
{
    uint32_t i;

    DB_PARTITION *part = dbp->p_internal;
    struct db **pdbp = part->handles;
    int ret = 0;

    for (i = 0; ret == 0 && i < part->nparts; i++, pdbp++)
        ret = __db_lsn_reset((*pdbp)->mpf, ip);

    return ret;
}

/*
 *	reset the fileid on each partition.
 */
int __part_fileid_reset( struct __env *env, DB_THREAD_INFO *ip, const char *fname, uint32_t nparts, int encrypted)
{
    int ret;
    uint32_t part_id;
    char *name, *sp;

    if ((ret = __os_malloc(env, strlen(fname) + PART_LEN + 1, &name)) != 0) {
        partition_alloc_error(env, strlen(fname) + PART_LEN + 1);
        return ret;
    }

    sp = name;
    const char *np = __db_rpath(fname);
    if (np == NULL)
        np = fname;
    else {
        np++;
        (void)strncpy(name, fname, (size_t)(np - fname));
        sp = name + (np - fname);
    }

    for (part_id = 0; ret == 0 && part_id < nparts; part_id++) {
        (void)sprintf(sp, PART_NAME, np, part_id);
        ret = __env_fileid_reset(env, ip, sp, encrypted);
    }

    free(name);
    return ret;
}

/*
 *	Return proportion of keys relative to given key.
 */
int __part_key_range( DBC *dbc, struct db_dbt *dbt, struct db_key_range *kp, uint32_t flags)
{
    DBC *new_dbc;
    PAGE *h;
    uint32_t id, part_id;
    uint32_t elems, empty, less_elems, my_elems, greater_elems;
    uint32_t levels, max_levels, my_levels;
    int ret;
    double total_elems;

    DB_PARTITION *part = dbc->dbp->p_internal;

    /*
     * First we find the key range for the partition that contains the
     * key.  Then we scale based on estimates of the other partitions.
     */
    if (f_isset(part->flags, PART_CALLBACK))
        part_id = part->callback(dbc->dbp, dbt) % part->nparts;
    else
        __part_search(dbc->dbp, part, dbt, &part_id);
    GET_PART_CURSOR(dbc, new_dbc, part_id);

    ret = __bam_key_range(new_dbc, dbt, kp, flags);
    if (ret != 0)
        goto err;

    BTREE_CURSOR *cp = (BTREE_CURSOR *)new_dbc->internal;

    db_pgno_t root_pgno = BAM_ROOT_PGNO(new_dbc);
    ret = __memp_fget(new_dbc->dbp->mpf, &root_pgno, new_dbc->thread_info, new_dbc->txn, 0,
                           &h);
    if (ret != 0)
        goto c_err;

    my_elems = page_get_entries(h);
    my_levels = page_get_level(h);
    max_levels = my_levels;

    ret = __memp_fput(new_dbc->dbp->mpf, new_dbc->thread_info, h, new_dbc->priority);
    if (ret != 0)
        goto c_err;

    ret = __dbc_close(new_dbc);
    if (ret != 0)
        goto err;
    /*
     * We have the range within one subtree.  Now estimate
     * what part of the whole range that subtree is.  Figure
     * out how many levels each part has and how many entries
     * in the level below the root.
     */
    empty = less_elems = greater_elems = 0;
    for (id = 0; id < part->nparts; id++) {
        if (id == part_id) {
            empty = 0;
            continue;
        }
        GET_PART_CURSOR(dbc, new_dbc, id);
        cp = (BTREE_CURSOR *)new_dbc->internal;
        ret = __memp_fget(new_dbc->dbp->mpf, &cp->common.root, new_dbc->thread_info, new_dbc->txn, 0,
                               &h);
        if (ret != 0)
            goto c_err;

        elems = page_get_entries(h);
        levels = page_get_level(h);
        if (levels == 1)
            elems /= 2;

        ret = __memp_fput(new_dbc->dbp->mpf, new_dbc->thread_info, h, new_dbc->priority);
        if (ret != 0)
            goto c_err;

        ret = __dbc_close(new_dbc);
        if (ret != 0)
            goto err;

        /* If the tree is empty, ignore it. */
        if (elems == 0) {
            empty++;
            continue;
        }

        /*
         * If a tree has fewer levels than the max just count
         * it as a single element in the higher level.
         */
        if (id < part_id) {
            if (levels > max_levels) {
                max_levels = levels;
                less_elems = id + elems - empty;
            } else if (levels < max_levels)
                less_elems++;
            else
                less_elems += elems;
        } else {
            if (levels > max_levels) {
                max_levels = levels;
                greater_elems = (id - part_id) + elems - empty;
            } else if (levels < max_levels)
                greater_elems++;
            else
                greater_elems += elems;
        }
    }

    if (my_levels < max_levels) {
        /*
         * The subtree containing the key is not the tallest one.
         * Reduce its share by the number of records at the highest
         * level.  Scale the greater and lesser components up
         * by  the number of records on either side of this
         * subtree.
         */
        total_elems = 1 + greater_elems + less_elems;
        kp->equal /= total_elems;
        kp->less /= total_elems;
        kp->less += less_elems / total_elems;
        kp->greater /= total_elems;
        kp->greater += greater_elems / total_elems;
    } else if (my_levels == max_levels) {
        /*
         * The key is in one of the tallest subtrees.  We will
         * scale the values by the ratio of the records at the
         * top of this stubtree to the number of records at the
         * highest level.
         */
        total_elems = greater_elems + less_elems;
        if (total_elems != 0) {
            /*
             * First scale down by the fraction of elements
             * in this subtree.
             */
            total_elems += my_elems;
            kp->equal *= my_elems;
            kp->equal /= total_elems;
            kp->less *= my_elems;
            kp->less /= total_elems;
            kp->greater *= my_elems;
            kp->greater /= total_elems;
            /*
             * Proportionally add weight from the subtrees to the
             * left and right of this one.
             */
            kp->less += less_elems / total_elems;
            kp->greater += greater_elems / total_elems;
        }
    }

    if (0) {
c_err:
        (void)__dbc_close(new_dbc);
    }

err:
    return ret;
}

/*
 *	Remove/Rename method for a partitioned database.
 */
static int __part_rr( struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, const char *subdb, const char *newname, uint32_t flags)
{
    struct db **pdbp, *ptmpdbp, *tmpdbp;
    uint32_t i;
    int ret, t_ret;
    char *np;

    struct __env *env = dbp->env;
    ret = 0;

    if (subdb != NULL && name != NULL) {
        __db_errx(env,
                  DB_STR("0663", "A partitioned database can not be in a multiple databases file"));
        return EINVAL;
    }
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;

    /*
     * Since rename no longer opens the database, we have
     * to do it here.
     */
    ret = __db_create_internal(&tmpdbp, env, 0);
    if (ret != 0)
        return ret;

    /*
     * We need to make sure we don't self-deadlock, so give
     * this dbp the same locker as the incoming one.
     */
    tmpdbp->locker = dbp->locker;
    if ((ret = __db_open(tmpdbp, ip, txn, name, NULL, dbp->type, DB_RDWRMASTER | DB_RDONLY, 0,
                         PGNO_BASE_MD)) != 0)
        goto err;

    DB_PARTITION *part = tmpdbp->p_internal;
    pdbp = part->handles;
    if (newname != NULL && (ret = __os_malloc(env, strlen(newname) + PART_LEN + 1, &np)) != 0) {
        partition_alloc_error(env, strlen(newname) + PART_LEN + 1);
        goto err;
    }
    for (i = 0; i < part->nparts; i++, pdbp++) {
        ret = __db_create_internal(&ptmpdbp, env, 0);
        if (ret != 0)
            break;
        ptmpdbp->locker = (*pdbp)->locker;
        if (newname == NULL)
            ret = __db_remove_int(ptmpdbp, ip, txn, (*pdbp)->fname, NULL, flags);
        else {
            DB_ASSERT(env, np != NULL);
            (void)sprintf(np, PART_NAME, newname, i);
            ret = __db_rename_int(ptmpdbp, ip, txn, (*pdbp)->fname, NULL, np, flags);
        }
        ptmpdbp->locker = NULL;
        (void)__db_close(ptmpdbp, NULL, DB_NOSYNC);
        if (ret != 0)
            break;
    }

    if (newname != NULL)
        free(np);

    if (!f_isset(dbp->flags, DB_AM_OPEN_CALLED)) {
err: /*
         * Since we copied the locker ID from the dbp, we'd better not
         * free it here.
         */
        tmpdbp->locker = NULL;

        /* We need to remove the lock event we associated with this. */
        if (txn != NULL)
            __txn_remlock(env, txn, &tmpdbp->handle_lock, DB_LOCK_INVALIDID);

        if ((t_ret = __db_close(tmpdbp, txn, DB_NOSYNC)) != 0 && ret == 0)
            ret = t_ret;
    }
    return ret;
}
/*
 *	Remove method for a partitioned database.
 */
int __part_remove(struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name,
                  const char *subdb, uint32_t flags)
{
    return (__part_rr(dbp, ip, txn, name, subdb, NULL, flags));
}

/*
 *	Rename method for a partitioned database.
 */
int __part_rename( struct db *dbp, DB_THREAD_INFO *ip, DB_TXN *txn, const char *name, const char *subdb, const char *newname)
{
    return (__part_rr(dbp, ip, txn, name, subdb, newname, 0));
}

#ifdef HAVE_VERIFY
/*
 *	Verify a partitioned database.
 */
int __part_verify( struct db *dbp, VRFY_DBINFO *vdp, const char *fname, void *handle, int (*callback)(void *, const void *), uint32_t flags)
{
    BINTERNAL *lp, *rp;
    struct db **pdbp;
    DB_PARTITION *part;
    struct db_dbt *key;
    uint32_t i;
    int ret, t_ret;

    struct __env *env = dbp->env;
    lp = rp = NULL;
    DBC *dbc = NULL;
    DB_THREAD_INFO *ip = vdp->thread_info;

    if (dbp->type == DB_BTREE || dbp->type == DB_RECNO) {
        if ((ret = __bam_open(dbp, ip, NULL, fname, PGNO_BASE_MD, flags)) != 0)
            goto err;
    }
#ifdef HAVE_HASH
    else if (dbp->type == DB_HASH) {
        if ((ret = __ham_open(dbp, ip, NULL, fname, PGNO_BASE_MD, flags)) != 0)
            goto err;
    }
#endif
    else {
        /*
         * Only Btree/Recno and Hash databases can be partitioned.  A
         * corrupt/hostile file whose meta page claims another type (e.g.
         * Heap or Queue) while setting the partition flag must not be
         * opened with the Hash access method: __db_cursor would allocate
         * a cursor sized for dbp->type, which __ham_get_meta then casts
         * to HASH_CURSOR, writing its hlock field past the end of the
         * smaller allocation (a heap-buffer-overflow / type confusion).
         * Reject the unexpected type instead.
         */
        ret = __db_unknown_type(env, "__part_verify", dbp->type);
        goto err;
    }

    /*
     * Initalize partition db handles and get the names. Set DB_RDWRMASTER
     * because we may not have the partition callback, but we can still
     * look at the structure of the tree.
     */
    if ((ret = __partition_open(dbp, ip, NULL, fname, dbp->type, flags | DB_RDWRMASTER, 0, 0)) != 0)
        goto err;
    part = dbp->p_internal;

    if (flags_isset(flags, DB_SALVAGE)) {
        /* If we are being aggressive we don't want to dump the keys. */
        if (flags_isset(flags, DB_AGGRESSIVE))
            dbp->p_internal = NULL;
        ret = __db_prheader(dbp, NULL, 0, 0, handle, callback, vdp, PGNO_BASE_MD);
        dbp->p_internal = part;
        if (ret != 0)
            goto err;
    }

    if ((ret = __db_cursor(dbp, ip, NULL, &dbc, 0)) != 0)
        goto err;

    pdbp = part->handles;
    for (i = 0; i < part->nparts; i++, pdbp++) {
        if (!f_isset(part->flags, PART_RANGE) || part->keys == NULL)
            goto vrfy;

        free(lp);
        lp = rp;
        rp = NULL;
        if (i + 1 < part->nparts) {
            key = &part->keys[i + 1];
            ret = __os_malloc(env, binternal_size(key->size), &rp);
            if (ret != 0)
                goto err;
            rp->len = key->size;
            memcpy(rp->data, key->data, key->size);
            b_tset(&(rp->type), B_KEYDATA);
        }
vrfy:
        if ((t_ret = __db_verify(*pdbp, ip, (*pdbp)->fname, NULL, handle, callback, lp, rp,
                                 flags | DB_VERIFY_PARTITION)) != 0 &&
            ret == 0)
            ret = t_ret;
    }

err:
    free(lp);
    free(rp);
    return ret;
}
#endif

#ifdef CONFIG_TEST
/*
 * copy all partitions for testing purposes.
 */
int __part_testdocopy(struct db *dbp, const char *name)
{
    struct db **pdbp;
    DB_PARTITION *part;
    uint32_t i;
    int ret;

    if ((ret = __db_testdocopy(dbp->env, name)) != 0)
        return ret;

    part = dbp->p_internal;
    pdbp = part->handles;
    for (i = 0; i < part->nparts; i++, pdbp++)
        if ((ret = __db_testdocopy(dbp->env, (*pdbp)->fname)) != 0)
            return ret;

    return 0;
}
#endif
#else
/*
 *	Error when a Berkeley struct db build doesn't include partitioning.
 */
int __db_no_partition(struct __env *env)
{
    __db_errx(
        env, DB_STR("0664", "library build did not include support for the database partitioning"));
    return DB_OPNOTSUP;
}

/*
 *	Set the partitioning keys or callback function.
 * This routine must be called prior to creating the database.
 */

int __partition_set( struct db *dbp, uint32_t parts, struct db_dbt *keys, uint32_t (*callback)(struct db *, struct db_dbt *key))
{
    return (__db_no_partition(dbp->env));
}

/*
 *	Set the partition callback function.  This routine must be called
 * prior to opening a partition database that requires a function.
 */
int __partition_get_callback(struct db *dbp, uint32_t *parts, uint32_t (**callback)(struct db *, struct db_dbt *key))
{
    return (__db_no_partition(dbp->env));
}

/*
 *	Get partition dirs.
 */
int __partition_get_dirs(struct db *dbp, const char ***dirpp)
{
    return (__db_no_partition(dbp->env));
}

/*
 *	Get partition keys.
 */
int __partition_get_keys( struct db *dbp, uint32_t *parts, struct db_dbt **keys)
{
    return (__db_no_partition(dbp->env));
}
/*
 *	Initialize the partition structure.
 * Called when the meta data page is read in during database open or
 * when partition keys or a callback are set.
 */
int __partition_init( struct db *dbp, uint32_t flags)
{
    return (__db_no_partition(dbp->env));
}

/*
 *	reset the fileid on each partition.
 */
int __part_fileid_reset( struct __env *env, DB_THREAD_INFO *ip, const char *fname, uint32_t nparts, int encrypted)
{
    return (__db_no_partition(env));
}

/*
 *	Set the directories for creating the partition databases.
 * They must be in the environment.
 */
int __partition_set_dirs(struct db *dbp, const char **dirp)
{
    return (__db_no_partition(dbp->env));
}
#endif
