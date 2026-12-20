#include "dbinc/db_lsn.h"
#include <stddef.h>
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
#include "dbinc/db_stat_print.h"
#include "dbinc/db_msgbuf.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

#ifdef HAVE_STATISTICS
static void __memp_print_bh __P((ENV *, DB_MPOOL *, const char *, BH *, roff_t *));
static int __memp_print_all(ENV *, uint32_t);
static int __memp_print_stats(ENV *, uint32_t);
static int __memp_print_hash __P((ENV *, DB_MPOOL *, REGINFO *, roff_t *, uint32_t));
static int __memp_stat __P((ENV *, struct db_mpool_stat **, struct db_mpool_fstat ***, uint32_t));
static void __memp_stat_wait(ENV *, REGINFO *, MPOOL *, struct db_mpool_stat *, uint32_t);
static int __memp_file_stats __P((ENV *, MPOOLFILE *, void *, uint32_t *, uint32_t));
static int __memp_count_files __P((ENV *, MPOOLFILE *, void *, uint32_t *, uint32_t));
static int __memp_get_files __P((ENV *, MPOOLFILE *, void *, uint32_t *, uint32_t));
static int __memp_print_files __P((ENV *, MPOOLFILE *, void *, uint32_t *, uint32_t));

/*
 *	DB_ENV->memp_stat pre/post processing.
 */
int __memp_stat_pp(DB_ENV *dbenv, struct db_mpool_stat **gspp, struct db_mpool_fstat ***fspp, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_mpool_on(env))
        return __env_not_config(env, "DB_ENV->memp_stat", DB_INIT_MPOOL);

    if ((ret = __db_fchk(env, "DB_ENV->memp_stat", flags, DB_STAT_CLEAR)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__memp_stat(env, gspp, fspp, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	ENV->memp_stat
 */
static int __memp_stat(ENV *env, struct db_mpool_stat **gspp, struct db_mpool_fstat ***fspp, uint32_t flags)
{
    struct db_mpool_fstat **tfsp;
    struct db_mpool_stat *sp;
    MPOOL *c_mp, *mp;
    size_t len;
    int ret;
    uint32_t i;
    uintmax_t tmp_wait, tmp_nowait;

    DB_MPOOL *dbmp = env->env_mp_handle;
    mp = dbmp->reginfo[0].primary;

    /* Global statistics. */
    if (gspp != NULL) {
        *gspp = NULL;

        ret = __os_umalloc(env, sizeof(**gspp), gspp);
        if (ret != 0)
            return ret;
        memset(*gspp, 0, sizeof(**gspp));
        sp = *gspp;

        /*
         * Initialization and information that is not maintained on
         * a per-cache basis.  Note that configuration information
         * may be modified at any time, and so we have to lock.
         */
        sp->st_gbytes = mp->gbytes;
        sp->st_bytes = mp->bytes;
        sp->st_pagesize = mp->pagesize;
        sp->st_ncache = mp->nreg;
        sp->st_max_ncache = mp->max_nreg;
        sp->st_regsize = dbmp->reginfo[0].rp->size;
        sp->st_regmax = dbmp->reginfo[0].rp->max;
        sp->st_sync_interrupted = mp->stat.st_sync_interrupted;

        MPOOL_SYSTEM_LOCK(env);
        sp->st_mmapsize = mp->mp_mmapsize;
        sp->st_maxopenfd = mp->mp_maxopenfd;
        sp->st_maxwrite = mp->mp_maxwrite;
        sp->st_maxwrite_sleep = mp->mp_maxwrite_sleep;
        MPOOL_SYSTEM_UNLOCK(env);

        /* Walk the cache list and accumulate the global information. */
        for (i = 0; i < mp->nreg; ++i) {
            c_mp = dbmp->reginfo[i].primary;

            sp->st_map += c_mp->stat.st_map;
            sp->st_cache_hit += c_mp->stat.st_cache_hit;
            sp->st_cache_miss += c_mp->stat.st_cache_miss;
            sp->st_page_create += c_mp->stat.st_page_create;
            sp->st_page_in += c_mp->stat.st_page_in;
            sp->st_page_out += c_mp->stat.st_page_out;
            sp->st_ro_evict += c_mp->stat.st_ro_evict;
            sp->st_rw_evict += c_mp->stat.st_rw_evict;
            sp->st_page_trickle += c_mp->stat.st_page_trickle;
            sp->st_pages += c_mp->pages;
            /*
             * st_page_dirty	calculated by __memp_stat_hash
             * st_page_clean	calculated here
             */
            __memp_stat_hash(&dbmp->reginfo[i], c_mp, &sp->st_page_dirty);
            sp->st_page_clean = sp->st_pages - sp->st_page_dirty;
            sp->st_hash_buckets += c_mp->htab_buckets;
            sp->st_hash_mutexes += c_mp->htab_mutexes;
            sp->st_hash_searches += c_mp->stat.st_hash_searches;
            sp->st_hash_longest += c_mp->stat.st_hash_longest;
            sp->st_hash_examined += c_mp->stat.st_hash_examined;
            /*
             * st_hash_nowait	calculated by __memp_stat_wait
             * st_hash_wait
             */
            __memp_stat_wait(env, &dbmp->reginfo[i], c_mp, sp, flags);
            __mutex_set_wait_info(env, c_mp->mtx_region, &tmp_wait, &tmp_nowait);
            sp->st_region_nowait += tmp_nowait;
            sp->st_region_wait += tmp_wait;
            sp->st_alloc += c_mp->stat.st_alloc;
            sp->st_alloc_buckets += c_mp->stat.st_alloc_buckets;
            if (sp->st_alloc_max_buckets < c_mp->stat.st_alloc_max_buckets)
                sp->st_alloc_max_buckets = c_mp->stat.st_alloc_max_buckets;
            sp->st_alloc_pages += c_mp->stat.st_alloc_pages;
            if (sp->st_alloc_max_pages < c_mp->stat.st_alloc_max_pages)
                sp->st_alloc_max_pages = c_mp->stat.st_alloc_max_pages;

            if (flags_isset(flags, DB_STAT_CLEAR)) {
                if (!flags_isset(flags, DB_STAT_SUBSYSTEM))
                    __mutex_clear(env, c_mp->mtx_region);

                memset(&c_mp->stat, 0, sizeof(c_mp->stat));
            }
        }

        /*
         * We have duplicate statistics fields in per-file structures
         * and the cache.  The counters are only incremented in the
         * per-file structures, except if a file is flushed from the
         * mpool, at which time we copy its information into the cache
         * statistics.  We added the cache information above, now we
         * add the per-file information.
         */
        if ((ret = __memp_walk_files(env, mp, __memp_file_stats, sp, NULL,
                                     fspp == NULL ? flags_isset(flags, DB_STAT_CLEAR) : 0)) != 0)
            return ret;
    }

    /* Per-file statistics. */
    if (fspp != NULL) {
        *fspp = NULL;

        /* Count the MPOOLFILE structures. */
        i = 0;
        len = 0;
        ret = __memp_walk_files(env, mp, __memp_count_files, &len, &i, flags);
        if (ret != 0)
            return ret;

        if (i == 0)
            return 0;
        len += sizeof(struct db_mpool_fstat *); /* Trailing NULL */

        /* Allocate space */
        ret = __os_umalloc(env, len, fspp);
        if (ret != 0)
            return ret;

        tfsp = *fspp;
        *tfsp = NULL;

        /*
         * Files may have been opened since we counted, don't walk
         * off the end of the allocated space.
         */
        ret = __memp_walk_files(env, mp, __memp_get_files, &tfsp, &i, flags);
        if (ret != 0)
            return ret;

        *++tfsp = NULL;
    }

    return 0;
}

static int __memp_file_stats(ENV *env __attribute__((unused)), MPOOLFILE *mfp, void *argp, uint32_t *countp __attribute__((unused)), uint32_t flags)
{


    struct db_mpool_stat *sp = argp;

    sp->st_map += mfp->stat.st_map;
    sp->st_cache_hit += mfp->stat.st_cache_hit;
    sp->st_cache_miss += mfp->stat.st_cache_miss;
    sp->st_page_create += mfp->stat.st_page_create;
    sp->st_page_in += mfp->stat.st_page_in;
    sp->st_page_out += mfp->stat.st_page_out;
    if (flags_isset(flags, DB_STAT_CLEAR))
        memset(&mfp->stat, 0, sizeof(mfp->stat));

    return 0;
}

static int __memp_count_files(ENV *env, MPOOLFILE *mfp, void *argp, uint32_t *countp,
    uint32_t flags __attribute__((unused)))
{

    DB_MPOOL *dbmp = env->env_mp_handle;
    size_t len = *(size_t *)argp;

    (*countp)++;
    len += sizeof(struct db_mpool_fstat *) + sizeof(struct db_mpool_fstat) + strlen(__memp_fns(dbmp, mfp)) + 1;

    *(size_t *)argp = len;
    return 0;
}

/*
 *	get file specific statistics
 *
 * Build each individual entry.  We assume that an array of pointers are
 * aligned correctly to be followed by an array of structures, which should
 * be safe (in this particular case, the first element of the structure
 * is a pointer, so we're doubly safe).  The array is followed by space
 * for the text file names.
 */
static int __memp_get_files(ENV *env, MPOOLFILE *mfp, void *argp, uint32_t *countp, uint32_t flags)
{
    struct db_mpool_fstat **tfsp, *tstruct;
    char *name, *tname;

    if (*countp == 0)
        return 0;

    DB_MPOOL *dbmp = env->env_mp_handle;
    tfsp = *(struct db_mpool_fstat ***)argp;

    if (*tfsp == NULL) {
        /* Add 1 to count because we need to skip over the NULL. */
        tstruct = (struct db_mpool_fstat *)(tfsp + *countp + 1);
        tname = (char *)(tstruct + *countp);
        *tfsp = tstruct;
    } else {
        tstruct = *tfsp + 1;
        tname = (*tfsp)->file_name + strlen((*tfsp)->file_name) + 1;
        *++tfsp = tstruct;
    }

    name = __memp_fns(dbmp, mfp);
    size_t nlen = strlen(name) + 1;
    memcpy(tname, name, nlen);
    memcpy(tstruct, &mfp->stat, sizeof(mfp->stat));
    tstruct->file_name = tname;

    /* Grab the pagesize from the mfp. */
    tstruct->st_pagesize = mfp->pagesize;

    *(struct db_mpool_fstat ***)argp = tfsp;
    (*countp)--;

    if (flags_isset(flags, DB_STAT_CLEAR))
        memset(&mfp->stat, 0, sizeof(mfp->stat));

    return 0;
}

/*
 *	ENV->memp_stat_print pre/post processing.
 */
int __memp_stat_print_pp(DB_ENV *dbenv, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    ENV *env = dbenv->env;

    if (!env_mpool_on(env))
        return __env_not_config(env, "DB_ENV->memp_stat_print", DB_INIT_MPOOL);

#define DB_STAT_MEMP_FLAGS (DB_STAT_ALL | DB_STAT_ALLOC | DB_STAT_CLEAR | DB_STAT_MEMP_HASH)
    if ((ret = __db_fchk(env, "DB_ENV->memp_stat_print", flags, DB_STAT_MEMP_FLAGS)) != 0)
        return ret;

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__memp_stat_print(env, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

#define FMAP_ENTRIES 200 /* Files we map. */

/*
 *	ENV->memp_stat_print method.
 */
int __memp_stat_print(ENV *env, uint32_t flags)
{
    int ret;

    uint32_t orig_flags = flags;
    flags_clear(&flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM);
    if (flags == 0 || flags_isset(flags, DB_STAT_ALL)) {
        ret = __memp_print_stats(env, flags_isset(flags, DB_STAT_ALL) ? flags : orig_flags);
        if (flags == 0 || ret != 0)
            return ret;
    }

    if (flags_isset(flags, DB_STAT_ALL | DB_STAT_MEMP_HASH) && (ret = __memp_print_all(env, orig_flags)) != 0)
        return ret;

    return 0;
}

/*
 *	Display default mpool region statistics.
 */
static int __memp_print_stats(ENV *env, uint32_t flags)
{
    struct db_mpool_fstat **fsp, **tfsp;
    struct db_mpool_stat *gsp;
    int ret;

    ret = __memp_stat(env, &gsp, &fsp, flags);
    if (ret != 0)
        return ret;

    if (flags_isset(flags, DB_STAT_ALL))
        __db_msg(env, "Default cache region information:");
    __db_dlbytes(env, "Total cache size", (unsigned long)gsp->st_gbytes, (unsigned long)0, (unsigned long)gsp->st_bytes);
    __db_dl(env, "Number of caches", (unsigned long)gsp->st_ncache);
    __db_dl(env, "Maximum number of caches", (unsigned long)gsp->st_max_ncache);
    __db_dlbytes(env, "Pool individual cache size", (unsigned long)0, (unsigned long)0, (unsigned long)gsp->st_regsize);
    __db_dlbytes(env, "Pool individual cache max", (unsigned long)0, (unsigned long)0, (unsigned long)gsp->st_regmax);
    __db_dlbytes(env, "Maximum memory-mapped file size", (unsigned long)0, (unsigned long)0,
                 (unsigned long)gsp->st_mmapsize);
    stat_print_long(env, "Maximum open file descriptors", (long)gsp->st_maxopenfd);
    stat_print_long(env, "Maximum sequential buffer writes", (long)gsp->st_maxwrite);
    stat_print_long(env, "Sleep after writing maximum sequential buffers", (long)gsp->st_maxwrite_sleep);
    __db_dl(env, "Requested pages mapped into the process' address space", (unsigned long)gsp->st_map);
    __db_dl_pct(env, "Requested pages found in the cache", (unsigned long)gsp->st_cache_hit,
                DB_PCT(gsp->st_cache_hit, gsp->st_cache_hit + gsp->st_cache_miss), NULL);
    __db_dl(env, "Requested pages not found in the cache", (unsigned long)gsp->st_cache_miss);
    __db_dl(env, "Pages created in the cache", (unsigned long)gsp->st_page_create);
    __db_dl(env, "Pages read into the cache", (unsigned long)gsp->st_page_in);
    __db_dl(env, "Pages written from the cache to the backing file", (unsigned long)gsp->st_page_out);
    __db_dl(env, "Clean pages forced from the cache", (unsigned long)gsp->st_ro_evict);
    __db_dl(env, "Dirty pages forced from the cache", (unsigned long)gsp->st_rw_evict);
    __db_dl(env, "Dirty pages written by trickle-sync thread", (unsigned long)gsp->st_page_trickle);
    __db_dl(env, "Current total page count", (unsigned long)gsp->st_pages);
    __db_dl(env, "Current clean page count", (unsigned long)gsp->st_page_clean);
    __db_dl(env, "Current dirty page count", (unsigned long)gsp->st_page_dirty);
    __db_dl(env, "Number of hash buckets used for page location", (unsigned long)gsp->st_hash_buckets);
    __db_dl(env, "Number of mutexes for the hash buckets", (unsigned long)gsp->st_hash_mutexes);
    __db_dl(env, "Assumed page size used", (unsigned long)gsp->st_pagesize);
    __db_dl(env, "Total number of times hash chains searched for a page",
            (unsigned long)gsp->st_hash_searches);
    __db_dl(env, "The longest hash chain searched for a page", (unsigned long)gsp->st_hash_longest);
    __db_dl(env, "Total number of hash chain entries checked for page",
            (unsigned long)gsp->st_hash_examined);
    __db_dl_pct(env, "The number of hash bucket locks that required waiting",
                (unsigned long)gsp->st_hash_wait,
                DB_PCT(gsp->st_hash_wait, gsp->st_hash_wait + gsp->st_hash_nowait), NULL);
    __db_dl_pct(env, "The maximum number of times any hash bucket lock was waited for",
                (unsigned long)gsp->st_hash_max_wait,
                DB_PCT(gsp->st_hash_max_wait, gsp->st_hash_max_wait + gsp->st_hash_max_nowait),
                NULL);
    __db_dl_pct(env, "The number of region locks that required waiting",
                (unsigned long)gsp->st_region_wait,
                DB_PCT(gsp->st_region_wait, gsp->st_region_wait + gsp->st_region_nowait), NULL);
    __db_dl(env, "The number of buffers frozen", (unsigned long)gsp->st_mvcc_frozen);
    __db_dl(env, "The number of buffers thawed", (unsigned long)gsp->st_mvcc_thawed);
    __db_dl(env, "The number of frozen buffers freed", (unsigned long)gsp->st_mvcc_freed);
    __db_dl(env, "The number of page allocations", (unsigned long)gsp->st_alloc);
    __db_dl(env, "The number of hash buckets examined during allocations",
            (unsigned long)gsp->st_alloc_buckets);
    __db_dl(env, "The maximum number of hash buckets examined for an allocation",
            (unsigned long)gsp->st_alloc_max_buckets);
    __db_dl(env, "The number of pages examined during allocations", (unsigned long)gsp->st_alloc_pages);
    __db_dl(env, "The max number of pages examined for an allocation",
            (unsigned long)gsp->st_alloc_max_pages);
    __db_dl(env, "Threads waited on page I/O", (unsigned long)gsp->st_io_wait);
    __db_dl(env, "The number of times a sync is interrupted", (unsigned long)gsp->st_sync_interrupted);

    for (tfsp = fsp; fsp != NULL && *tfsp != NULL; ++tfsp) {
        if (flags_isset(flags, DB_STAT_ALL))
            __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Pool File: %s", (*tfsp)->file_name);
        __db_dl(env, "Page size", (unsigned long)(*tfsp)->st_pagesize);
        __db_dl(env, "Requested pages mapped into the process' address space",
                (unsigned long)(*tfsp)->st_map);
        __db_dl_pct(env, "Requested pages found in the cache", (unsigned long)(*tfsp)->st_cache_hit,
                    DB_PCT((*tfsp)->st_cache_hit, (*tfsp)->st_cache_hit + (*tfsp)->st_cache_miss),
                    NULL);
        __db_dl(env, "Requested pages not found in the cache", (unsigned long)(*tfsp)->st_cache_miss);
        __db_dl(env, "Pages created in the cache", (unsigned long)(*tfsp)->st_page_create);
        __db_dl(env, "Pages read into the cache", (unsigned long)(*tfsp)->st_page_in);
        __db_dl(env, "Pages written from the cache to the backing file",
                (unsigned long)(*tfsp)->st_page_out);
        if ((*tfsp)->st_backup_spins != 0)
            __db_dl(env, "Spins while trying to backup the file", (unsigned long)(*tfsp)->st_backup_spins);
    }

    free(fsp);
    free(gsp);
    return 0;
}

/*
 *	Display debugging mpool region statistics.
 */
static int __memp_print_all(ENV *env, uint32_t flags)
{
    static const FN cfn[] = {
        {DB_MPOOL_NOFILE, "DB_MPOOL_NOFILE"}, {DB_MPOOL_UNLINK, "DB_MPOOL_UNLINK"}, {0, NULL}};
    DB_MPOOL *dbmp;
    DB_MPOOLFILE *dbmfp;
    MPOOL *mp;
    roff_t fmap[FMAP_ENTRIES + 1];
    uint32_t i, cnt;

    dbmp = env->env_mp_handle;
    mp = dbmp->reginfo[0].primary;
    int ret = 0;

    MPOOL_SYSTEM_LOCK(env);

    __db_print_reginfo(env, dbmp->reginfo, "Mpool", flags);
    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));

    __db_msg(env, "MPOOL structure:");
    __mutex_print_debug_single(env, "MPOOL region mutex", mp->mtx_region, flags);
    stat_print_lsn(env, "Maximum checkpoint LSN", &mp->lsn);
    stat_print_ulong(env, "Hash table entries", (unsigned long)mp->htab_buckets);
    stat_print_ulong(env, "Hash table mutexes", (unsigned long)mp->htab_mutexes);

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "DB_MPOOL handle information:");
    __mutex_print_debug_single(env, "DB_MPOOL handle mutex", dbmp->mutex, flags);
    stat_print_ulong(env, "Underlying cache regions", (unsigned long)mp->nreg);

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "DB_MPOOLFILE structures:");
    for (cnt = 0, dbmfp = dbmfq_first(&dbmp->dbmfq); dbmfp != NULL;
         dbmfp = dbmfq_next(dbmfp), ++cnt) {
        __db_msg(env, "File #%lu: %s: per-process, %s", (unsigned long)cnt + 1, __memp_fn(dbmfp),
                 f_isset(dbmfp->flags, MP_READONLY) ? "readonly" : "read/write");
        stat_print_ulong(env, "Reference count", (unsigned long)dbmfp->ref);
        stat_print_ulong(env, "Pinned block reference count", (unsigned long)dbmfp->ref);
        stat_print_ulong(env, "Clear length", (unsigned long)dbmfp->clear_len);
        __db_print_fileid(env, dbmfp->fileid, "\tID");
        stat_print_ulong(env, "File type", (unsigned long)dbmfp->ftype);
        stat_print_ulong(env, "LSN offset", (unsigned long)dbmfp->lsn_offset);
        stat_print_ulong(env, "Max gbytes", (unsigned long)dbmfp->gbytes);
        stat_print_ulong(env, "Max bytes", (unsigned long)dbmfp->bytes);
        stat_print_ulong(env, "Cache priority", (unsigned long)dbmfp->priority);
        stat_print_pointer(env, "mmap address", dbmfp->addr);
        stat_print_ulong(env, "mmap length", (unsigned long)dbmfp->len);
        __db_prflags(env, NULL, dbmfp->flags, cfn, NULL, "\tFlags");
        __db_print_fh(env, "File handle", dbmfp->fhp, flags);
    }

    __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
    __db_msg(env, "MPOOLFILE structures:");
    cnt = 0;
    ret = __memp_walk_files(env, mp, __memp_print_files, fmap, &cnt, flags);
    MPOOL_SYSTEM_UNLOCK(env);
    if (ret != 0)
        return ret;

    if (cnt < FMAP_ENTRIES)
        fmap[cnt] = INVALID_ROFF;
    else
        fmap[FMAP_ENTRIES] = INVALID_ROFF;

    /* Dump the individual caches. */
    for (i = 0; i < mp->nreg; ++i) {
        __db_msg(env, "%s", DB_GLOBAL(gl_db_line));
        __db_msg(env, "Cache #%d:", i + 1);
        if (i > 0)
            __env_alloc_print(&dbmp->reginfo[i], flags);
        ret = __memp_print_hash(env, dbmp, &dbmp->reginfo[i], fmap, flags);
        if (ret != 0)
            break;
    }

    return ret;
}

static int __memp_print_files(ENV *env, MPOOLFILE *mfp, void *argp, uint32_t *countp,
    uint32_t flags)
{
    roff_t *fmap;
    DB_MPOOL *dbmp;
    uint32_t mfp_flags;
    static const FN fn[] = {{MP_CAN_MMAP, "MP_CAN_MMAP"},
                            {MP_DIRECT, "MP_DIRECT"},
                            {MP_EXTENT, "MP_EXTENT"},
                            {MP_FAKE_DEADFILE, "deadfile"},
                            {MP_FAKE_FILEWRITTEN, "file written"},
                            {MP_FAKE_NB, "no backing file"},
                            {MP_FAKE_UOC, "unlink on close"},
                            {MP_NOT_DURABLE, "not durable"},
                            {MP_TEMP, "MP_TEMP"},
                            {0, NULL}};

    dbmp = env->env_mp_handle;
    fmap = argp;

    __db_msg(env, "File #%d: %s", *countp + 1, __memp_fns(dbmp, mfp));
    __mutex_print_debug_single(env, "Mutex", mfp->mutex, flags);

    if ((mfp->mutex) != MUTEX_INVALID && mutex_lock(env, mfp->mutex, __FILE__, __LINE__) != 0)
        return DB_RUNRECOVERY;
    stat_print_ulong(env, "Revision count", (unsigned long)mfp->revision);
    stat_print_ulong(env, "Reference count", (unsigned long)mfp->mpf_cnt);
    stat_print_ulong(env, "Sync/read only open count", (unsigned long)mfp->neutral_cnt);
    stat_print_ulong(env, "Block count", (unsigned long)mfp->block_cnt);
    stat_print_ulong(env, "Last page number", (unsigned long)mfp->last_pgno);
    stat_print_ulong(env, "Original last page number", (unsigned long)mfp->orig_last_pgno);
    stat_print_ulong(env, "Maximum page number", (unsigned long)mfp->maxpgno);
    stat_print_long(env, "Type", (long)mfp->ftype);
    stat_print_long(env, "Priority", (long)mfp->priority);
    stat_print_long(env, "Page's LSN offset", (long)mfp->lsn_off);
    stat_print_long(env, "Page's clear length", (long)mfp->clear_len);

    __db_print_fileid(env, R_ADDR(dbmp->reginfo, mfp->fileid_off), "\tID");

    mfp_flags = 0;
    if (mfp->deadfile)
        fld_set(&(mfp_flags), MP_FAKE_DEADFILE);
    if (mfp->file_written)
        fld_set(&(mfp_flags), MP_FAKE_FILEWRITTEN);
    if (mfp->no_backing_file)
        fld_set(&(mfp_flags), MP_FAKE_NB);
    if (mfp->unlink_on_close)
        fld_set(&(mfp_flags), MP_FAKE_UOC);
    __db_prflags(env, NULL, mfp_flags, fn, NULL, "\tFlags");

    if (*countp < FMAP_ENTRIES)
        fmap[*countp] = R_OFFSET(dbmp->reginfo, mfp);
    (*countp)++;
    if ((mfp->mutex) != MUTEX_INVALID && mutex_unlock(env, mfp->mutex) != 0)
        return DB_RUNRECOVERY;
    return 0;
}

/*
 *	Display hash bucket statistics for a cache.
 */
static int __memp_print_hash(ENV *env, DB_MPOOL *dbmp, REGINFO *reginfo, roff_t *fmap,
    uint32_t flags)
{
    BH *bhp, *vbhp;
    DB_MPOOL_HASH *hp;
    struct db_msgbuf mb;
    uint32_t bucket;

    MPOOL *c_mp = reginfo->primary;
    db_msgbuf_init(&mb);
    stat_print_ulong(env, "Hash table last-checked", (unsigned long)c_mp->last_checked);
    stat_print_ulong(env, "Wired buffers (non-evictable)", (unsigned long)(atomic_read_relaxed(&c_mp->wired_pages)));
    stat_print_ulong(env, "Put counter", (unsigned long)c_mp->put_counter);

    /* Display the hash table list of BH's. */
    __db_msg(env, "BH hash table (%lu hash slots)", (unsigned long)c_mp->htab_buckets);
    __db_msg(env, "bucket #: priority, I/O wait, [mutex]");
    __db_msg(env, "\tpageno, file, ref, LSN, address, warmth, flags");

    for (hp = R_ADDR(reginfo, c_mp->htab), bucket = 0; bucket < c_mp->htab_buckets;
         ++hp, ++bucket) {
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_readlock(env, hp->mtx_hash, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        if ((bhp = SH_TAILQ_FIRST(&hp->hash_bucket, __bh)) != NULL) {
            __db_msgadd(env, &mb, "bucket %lu: %lu (%lu dirty)", (unsigned long)bucket,
                        (unsigned long)hp->hash_io_wait,
                        (unsigned long)atomic_read_relaxed(&hp->hash_page_dirty));
            if (hp->hash_frozen != 0)
                __db_msgadd(env, &mb, "(MVCC %lu/%lu/%lu) ", (unsigned long)hp->hash_frozen,
                            (unsigned long)hp->hash_thawed, (unsigned long)hp->hash_frozen_freed);
            __mutex_print_debug_stats(env, &mb, hp->mtx_hash, flags);
            db_msgbuf_flush(env, &mb);
        }
        for (; bhp != NULL; bhp = SH_TAILQ_NEXT(bhp, hq, __bh)) {
            __memp_print_bh(env, dbmp, NULL, bhp, fmap);

            /* Print the version chain, if it exists. */
            for (vbhp = SH_CHAIN_PREV(bhp, vc, __bh); vbhp != NULL;
                 vbhp = SH_CHAIN_PREV(vbhp, vc, __bh)) {
                __memp_print_bh(env, dbmp, " next:\t", vbhp, fmap);
            }
        }
        if ((hp->mtx_hash) != MUTEX_INVALID && mutex_unlock(env, hp->mtx_hash) != 0)
            return DB_RUNRECOVERY;
    }

    return 0;
}

/*
 *	Display a BH structure.
 */
static void __memp_print_bh(ENV *env, DB_MPOOL *dbmp, const char *prefix, BH *bhp, roff_t *fmap)
{
    static const FN fn[] = {{BH_CALLPGIN, "callpgin"},    {BH_DIRTY, "dirty"},
                            {BH_DIRTY_CREATE, "created"}, {BH_DISCARD, "discard"},
                            {BH_EXCLUSIVE, "exclusive"},  {BH_FREED, "freed"},
                            {BH_FROZEN, "frozen"},        {BH_TRASH, "trash"},
                            {BH_THAWED, "thawed"},        {0, NULL}};
    struct db_msgbuf mb;
    int i;

    db_msgbuf_init(&mb);

    if (prefix != NULL)
        __db_msgadd(env, &mb, "%s", prefix);
    else
        __db_msgadd(env, &mb, "\t");

    for (i = 0; i < FMAP_ENTRIES; ++i)
        if (fmap[i] == INVALID_ROFF || fmap[i] == bhp->mf_offset)
            break;

    if (fmap[i] == INVALID_ROFF)
        __db_msgadd(env, &mb, "%5lu, %lu, ", (unsigned long)bhp->pgno, (unsigned long)bhp->mf_offset);
    else
        __db_msgadd(env, &mb, "%5lu, #%d, ", (unsigned long)bhp->pgno, i + 1);

    struct db_lsn lsn = {0};
    /* Preserve the historical offset-zero LSN display for unfrozen buffers. */
    if (!f16_isset(bhp->flags, BH_FROZEN))
        memcpy(&lsn, bhp->buf, sizeof(lsn));
    __db_msgadd(env, &mb, "%2lu, %lu/%lu", (unsigned long)atomic_read(&bhp->ref),
                (unsigned long)lsn.file, (unsigned long)lsn.offset);
    if (bhp->td_off != INVALID_ROFF)
        __db_msgadd(env, &mb, " (@%lu/%lu 0x%x)", (unsigned long)VISIBLE_LSN(env, bhp)->file,
                    (unsigned long)VISIBLE_LSN(env, bhp)->offset, BH_OWNER(env, bhp)->txnid);
    __db_msgadd(env, &mb, ", %#08lx, %lu", (unsigned long)R_OFFSET(dbmp->reginfo, bhp),
                (unsigned long)bhp->priority);
    __db_prflags(env, &mb, bhp->flags, fn, " (", ")");
    db_msgbuf_flush(env, &mb);
}

/*
 *	Total hash bucket wait stats into the region.
 */
static void __memp_stat_wait(ENV *env, REGINFO *reginfo, MPOOL *mp, struct db_mpool_stat *mstat,
    uint32_t flags)
{
    uint32_t i;
    uintmax_t tmp_nowait, tmp_wait;

    mstat->st_hash_max_wait = 0;
    DB_MPOOL_HASH *hp = R_ADDR(reginfo, mp->htab);
    for (i = 0; i < mp->htab_buckets; i++, hp++) {
        __mutex_set_wait_info(env, hp->mtx_hash, &tmp_wait, &tmp_nowait);
        mstat->st_hash_nowait += tmp_nowait;
        mstat->st_hash_wait += tmp_wait;
        if (tmp_wait > mstat->st_hash_max_wait) {
            mstat->st_hash_max_wait = tmp_wait;
            mstat->st_hash_max_nowait = tmp_nowait;
        }
        if (flags_isset(flags, DB_STAT_CLEAR | DB_STAT_SUBSYSTEM) == DB_STAT_CLEAR)
            __mutex_clear(env, hp->mtx_hash);

        mstat->st_io_wait += hp->hash_io_wait;
        mstat->st_mvcc_frozen += hp->hash_frozen;
        mstat->st_mvcc_thawed += hp->hash_thawed;
        mstat->st_mvcc_freed += hp->hash_frozen_freed;
        if (flags_isset(flags, DB_STAT_CLEAR)) {
            hp->hash_io_wait = 0;
            hp->hash_frozen = 0;
            hp->hash_thawed = 0;
            hp->hash_frozen_freed = 0;
        }
    }
}

#else /* !HAVE_STATISTICS */

int __memp_stat_pp(DB_ENV *dbenv, struct db_mpool_stat **gspp __attribute__((unused)), struct db_mpool_fstat ***fspp __attribute__((unused)), uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}

int __memp_stat_print_pp(DB_ENV *dbenv, uint32_t flags __attribute__((unused)))
{
    return (__db_stat_not_built(dbenv->env));
}
#endif

/*
 *	Total hash bucket stats (other than mutex wait) into the region.
 */
void __memp_stat_hash(REGINFO *reginfo, MPOOL *mp, uint32_t *dirtyp)
{
    uint32_t dirty, i;

    DB_MPOOL_HASH *hp = R_ADDR(reginfo, mp->htab);
    for (i = 0, dirty = 0; i < mp->htab_buckets; i++, hp++)
        dirty += (uint32_t)atomic_read_relaxed(&hp->hash_page_dirty);
    *dirtyp = dirty;
}
