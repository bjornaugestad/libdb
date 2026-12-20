#include <errno.h>
#include <stdio.h>
#include <stdarg.h>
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
#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
#include "dbinc/db_env.h"
#include "dbinc/crypto.h"
#include "dbinc/hmac.h"
#include "dbinc/log.h"
#include "dbinc/log_handoff_trace.h"
#include "dbinc/txn.h"
#include "dbinc/db_page.h"
#include "dbinc_auto/db_ext.h"

#ifdef HAVE_DST
#include "sim_inject.h"  /* DST planted-bug harness. */
#include "sim_buggify.h" /* DST buggify points. */
#endif

static int __log_encrypt_record(struct __env *, struct db_dbt *, HDR *, uint32_t);
static int __log_file(struct __env *, const struct db_lsn *, char *, size_t);
static int __log_fill(DB_LOG *, struct db_lsn *, void *, uint32_t);
static int __log_flush_commit(struct __env *, const struct db_lsn *, uint32_t);
static int __log_newfh(DB_LOG *, int);
static int __log_put_next __P((struct __env *, struct db_lsn *, const struct db_dbt *, HDR *, struct db_lsn *));
static int __log_put_record_int __P((struct __env *, struct db *, DB_TXN *, struct db_lsn *, uint32_t, uint32_t, uint32_t,
                                     uint32_t, DB_LOG_RECSPEC *, va_list));
static int __log_putr __P((DB_LOG *, struct db_lsn *, const struct db_dbt *, uint32_t, HDR *));
static int __log_write(DB_LOG *, void *, uint32_t);

/*
 *	struct __env->log_put pre/post processing.
 */
int __log_put_pp(DB_ENV *dbenv, struct db_lsn *lsnp, const struct db_dbt *udbt, uint32_t flags)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_put", DB_INIT_LOG);

    /* Validate arguments: check for allowed flags. */
    if ((ret = __db_fchk(env, "DB_ENV->log_put", flags,
                         DB_LOG_CHKPNT | DB_LOG_COMMIT | DB_FLUSH | DB_LOG_NOCOPY |
                             DB_LOG_WRNOSYNC)) != 0)
        return ret;

    /* DB_LOG_WRNOSYNC and DB_FLUSH are mutually exclusive. */
    if (flags_isset(flags, DB_LOG_WRNOSYNC) && flags_isset(flags, DB_FLUSH))
        return (__db_ferr(env, "DB_ENV->log_put", 1));

    /* Replication clients should never write log records. */
    if (IS_REP_CLIENT(env)) {
        __db_errx(env, DB_STR("2511", "DB_ENV->log_put is illegal on replication clients"));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__log_put(env, lsnp, udbt, flags)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->log_put.
 */
int __log_put(struct __env *env, struct db_lsn *lsnp, const struct db_dbt *udbt, uint32_t flags)
{
    struct db_dbt *dbt, t;
    struct db_lsn lsn, old_lsn;
    HDR hdr;
    REP *rep;
    int lock_held, need_free, ret;
    uint8_t *key;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    DB_CIPHER *db_cipher = env->env_crypto_handle;
    DB_REP *db_rep = env->env_rep_handle;
    if (db_rep != NULL)
        rep = db_rep->region;
    else
        rep = NULL;

    dbt = &t;
    t = *udbt;
    lock_held = need_free = 0;
    lsn_set_zero(&old_lsn);
    hdr.len = hdr.prev = 0;

    /*
     * In general, if we are not a rep application, but are sharing a master
     * rep env, we should not be writing log records.  However, we can allow
     * a non-replication-aware process to join a pre-existing repmgr
     * environment, if env handle meets repmgr's DB_THREAD requirement.
     */

    if (IS_REP_MASTER(env) && db_rep->send == NULL) {
#ifdef HAVE_REPLICATION_THREADS
        if (env_isset_flags(env, ENV_THREAD) && APP_IS_REPMGR(env)) {
            ret = __repmgr_autostart(env);
            if (ret != 0)
                return ret;
        } else
#endif
        {
#if !defined(DEBUG_ROP) && !defined(DEBUG_WOP)
            __db_errx(env, DB_STR("2512", "Non-replication DB_ENV handle attempting "
                                          "to modify a replicated environment"));
            return EINVAL;
#endif
        }
    }
    DB_ASSERT(env, !IS_REP_CLIENT(env));

    /*
     * If we are coming from the logging code, we use an internal flag,
     * DB_LOG_NOCOPY, because we know we can overwrite/encrypt the log
     * record in place.  Otherwise, if a user called log_put then we
     * must copy it to new memory so that we know we can write it.
     *
     * We also must copy it to new memory if we are a replication master
     * so that we retain an unencrypted copy of the log record to send
     * to clients.
     */
    if (!flags_isset(flags, DB_LOG_NOCOPY) || IS_REP_MASTER(env)) {
        if (env_crypto_on(env))
            t.size += db_cipher->adj_size(udbt->size);
        {
            size_t alloc_num = 1;
            size_t alloc_size = t.size;
            if (alloc_num == 0 || alloc_size == 0)
                alloc_num = alloc_size = 1;
            t.data = calloc(alloc_num, alloc_size);
            ret = 0;
            if (t.data == NULL) {
                ret = errno;
                __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
            }
        }
        if (ret != 0)
            goto err;
        need_free = 1;
        memcpy(t.data, udbt->data, udbt->size);
    }
    ret = __log_encrypt_record(env, dbt, &hdr, udbt->size);
    if (ret != 0)
        goto err;
    if (env_crypto_on(env))
        key = db_cipher->mac_key;
    else
        key = NULL;
#ifdef HAVE_LOG_CHECKSUM
    __db_chksum(&hdr, dbt->data, dbt->size, key, hdr.chksum);
#endif

    LOG_SYSTEM_LOCK(env);
    lock_held = 1;

    ret = __log_put_next(env, &lsn, dbt, &hdr, &old_lsn);
    if (ret != 0)
        goto panic_check;

    /*
     * Assign the return LSN before dropping the region lock.  Necessary
     * in case the lsn is a begin_lsn from a TXN_DETAIL structure passed in
     * by the logging routines.  We use atomic 32-bit operations because
     * during commit this will be a TXN_DETAIL visible_lsn field, and MVCC
     * relies on reading the fields atomically.
     */
    lsnp->file = lsn.file;
    lsnp->offset = lsn.offset;

#ifdef HAVE_REPLICATION
    if (IS_REP_MASTER(env)) {
        __rep_newfile_args nf_args;
        struct db_dbt newfiledbt;
        REP_BULK bulk;
        size_t len;
        uint32_t ctlflags;
        uint8_t buf[__REP_NEWFILE_SIZE];

        /*
         * Replication masters need to drop the lock to send messages,
         * but want to drop and reacquire it a minimal number of times.
         */
        ctlflags = flags_isset(flags, DB_LOG_COMMIT | DB_LOG_CHKPNT) ? REPCTL_PERM : 0;
        LOG_SYSTEM_UNLOCK(env);
        lock_held = 0;
        if (flags_isset(flags, DB_FLUSH))
            ctlflags |= REPCTL_FLUSH;

        /*
         * If we changed files and we're in a replicated environment,
         * we need to inform our clients now that we've dropped the
         * region lock.
         *
         * Note that a failed NEWFILE send is a dropped message that
         * our client can handle, so we can ignore it.  It's possible
         * that the record we already put is a commit, so we don't just
         * want to return failure.
         */
        if (!lsn_is_zero(old_lsn)) {
            memset(&newfiledbt, 0, sizeof(newfiledbt));
            nf_args.version = lp->persist.version;
            (void)__rep_newfile_marshal(env, &nf_args, buf, __REP_NEWFILE_SIZE, &len);
            dbt_init(&newfiledbt, buf, len);
            (void)__rep_send_message(env, DB_EID_BROADCAST, REP_NEWFILE, &old_lsn, &newfiledbt, 0,
                                     0);
        }

        /*
         * If we're doing bulk processing put it in the bulk buffer.
         */
        ret = 0;
        if (fld_isset(rep->rep_config, REP_C_BULK)) {
            /*
             * Bulk could have been turned on by another process.
             * If so, set the address into the bulk region now.
             */
            if (db_rep->bulk == NULL)
                db_rep->bulk = R_ADDR(&dblp->reginfo, lp->bulk_buf);
            memset(&bulk, 0, sizeof(bulk));
            bulk.addr = db_rep->bulk;
            bulk.offp = &lp->bulk_off;
            bulk.len = lp->bulk_len;
            bulk.lsn = lsn;
            bulk.type = REP_BULK_LOG;
            bulk.eid = DB_EID_BROADCAST;
            bulk.flagsp = &lp->bulk_flags;
            ret = __rep_bulk_message(env, &bulk, NULL, &lsn, udbt, ctlflags);
        }
        if (!fld_isset(rep->rep_config, REP_C_BULK) || ret == DB_REP_BULKOVF) {
            /*
             * Then send the log record itself on to our clients.
             */
            /*
             * !!!
             * In the crypto case, we MUST send the udbt, not the
             * now-encrypted dbt.  Clients have no way to decrypt
             * without the header.
             */
            ret = __rep_send_message(env, DB_EID_BROADCAST, REP_LOG, &lsn, udbt, ctlflags, 0);
        }
        if (fld_isset(ctlflags, REPCTL_PERM)) {
            LOG_SYSTEM_LOCK(env);
#ifdef HAVE_STATISTICS
            if (IS_USING_LEASES(env))
                rep->stat.st_lease_sends++;
#endif
            /*
             * Keep track of our last PERM lsn.  Set this on a
             * master under the log lock.  When using leases, if
             * we set max_perm_lsn too early (before the send)
             * then we hit a lot of false invalid lease checks
             * which all try to refresh and hurt performance.
             */
            if (log_compare(&lp->max_perm_lsn, &lsn) < 0)
                lp->max_perm_lsn = lsn;
            LOG_SYSTEM_UNLOCK(env);
        }
        /*
         * If the send fails and we're a commit or checkpoint,
         * there's nothing we can do;  the record's in the log.
         * Flush it, even if we're running with TXN_NOSYNC,
         * on the grounds that it should be in durable
         * form somewhere.
         */
        if (ret != 0 && fld_isset(ctlflags, REPCTL_PERM))
            flags_set(&flags, DB_FLUSH);
        /*
         * We ignore send failures so reset 'ret' to 0 here.
         * We needed to check special return values from
         * bulk transfer and errors from either bulk or normal
         * message sending need flushing on perm records.  But
         * otherwise we need to ignore it and reset it now.
         */
        ret = 0;
    }
#endif

    /*
     * If needed, do a flush.  Note that failures at this point
     * are only permissible if we know we haven't written a commit
     * record;  __log_flush_commit is responsible for enforcing this.
     *
     * If a flush is not needed, see if WRITE_NOSYNC was set and we
     * need to write out the log buffer.
     */
#ifdef HAVE_DST
    /*
     * BUGGIFY log.flush_now: force a synchronous log flush on a put
     * that would otherwise buffer.  Legal-but-pessimal: an EXTRA fsync
     * only makes more of the log durable sooner -- it can never lose or
     * reorder a record -- so correctness (and crash recovery) is
     * unchanged; it just exercises the flush path far more often than a
     * lazy WRNOSYNC workload would.
     */
    if (DB_BUGGIFY(BUGGIFY_LOG_FLUSH_NOW))
        flags_set(&flags, DB_FLUSH);
#endif
    if (flags_isset(flags, DB_FLUSH | DB_LOG_WRNOSYNC)) {
        if (!lock_held) {
            LOG_SYSTEM_LOCK(env);
            lock_held = 1;
        }
        ret = __log_flush_commit(env, &lsn, flags);
        if (ret != 0)
            goto panic_check;
    }

    /*
     * If flushed a checkpoint record, reset the "bytes since the last
     * checkpoint" counters.
     */
    if (flags_isset(flags, DB_LOG_CHKPNT))
        lp->stat.st_wc_bytes = lp->stat.st_wc_mbytes = 0;

    /* Increment count of records added to the log. */
    STAT(++lp->stat.st_record);

    if (0) {
panic_check: /*
         * Writing log records cannot fail if we're a replication
         * master.  The reason is that once we send the record to
         * replication clients, the transaction can no longer
         * abort, otherwise the master would be out of sync with
         * the rest of the replication group.  Panic the system.
         */
        if (ret != 0 && IS_REP_MASTER(env))
            ret = __env_panic(env, ret);
    }

err:
    if (lock_held)
        LOG_SYSTEM_UNLOCK(env);
    if (need_free)
        free(dbt->data);

    /*
     * If auto-remove is set and we switched files, remove unnecessary
     * log files.
     */
    if (ret == 0 && !lsn_is_zero(old_lsn) && lp->db_log_autoremove)
        __log_autoremove(env);

    return ret;
}

/*
 *	internal operations of __log_current_lsn
 */
int __log_current_lsn_int(struct __env *env, struct db_lsn *lsnp, uint32_t *mbytesp, uint32_t *bytesp)
{

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    LOG_SYSTEM_LOCK(env);

    /*
     * We need the LSN of the last entry in the log.
     *
     * Typically, it's easy to get the last written LSN, you simply look
     * at the current log pointer and back up the number of bytes of the
     * last log record.  However, if the last thing we did was write the
     * log header of a new log file, then, this doesn't work, so we return
     * the first log record that will be written in this new file.
     */
    *lsnp = lp->lsn;
    if (lp->lsn.offset > lp->len)
        lsnp->offset -= lp->len;

    /*
     * Since we're holding the log region lock, return the bytes put into
     * the log since the last checkpoint, transaction checkpoint needs it.
     *
     * We add the current buffer offset so as to count bytes that have not
     * yet been written, but are sitting in the log buffer.
     */
    if (mbytesp != NULL) {
        *mbytesp = lp->stat.st_wc_mbytes;
        *bytesp = (uint32_t)(lp->stat.st_wc_bytes + lp->b_off);
    }

    LOG_SYSTEM_UNLOCK(env);

    return 0;
}

/*
 *	Return the current LSN.
 */
int __log_current_lsn(struct __env *env, struct db_lsn *lsnp, uint32_t *mbytesp, uint32_t *bytesp)
{
    DB_THREAD_INFO *ip;

    int ret = 0;
    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    ret = __log_current_lsn_int(env, lsnp, mbytesp, bytesp);
    env_leave(env, ip);

    return ret;
}

/*
 *	Put the given record as the next in the log, wherever that may
 * turn out to be.
 */
static int __log_put_next(struct __env *env, struct db_lsn *lsn, const struct db_dbt *dbt, HDR *hdr, struct db_lsn *old_lsnp)
{
    int adv_file, newfile, ret;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    /*
     * Save a copy of lp->lsn before we might decide to switch log
     * files and change it.  If we do switch log files, and we're
     * doing replication, we'll need to tell our clients about the
     * switch, and they need to receive a NEWFILE message
     * with this "would-be" LSN in order to know they're not
     * missing any log records.
     */
    struct db_lsn old_lsn = lp->lsn;
    newfile = 0;
    adv_file = 0;
    /*
     * If our current log is at an older version and we want to write
     * a record then we need to advance the log.
     */
    if (lp->persist.version != DB_LOGVERSION) {
        __log_set_version(env, DB_LOGVERSION);
        adv_file = 1;
    }

#ifdef HAVE_DST
    /*
     * BUGGIFY log.newfile_early: roll over to a fresh log file before
     * the current one is actually full, to stress log-file switching
     * and the archive/rollover path (which a steady workload hits only
     * every few MB).  Legal-but-pessimal: a rollover is exactly what
     * the engine does when a file fills; forcing it early just yields
     * more, smaller files -- recovery and archiving handle any number
     * of files, so the result is unchanged.  Gated on the file already
     * being at least half full (offset*2 > log_size) so files stay a
     * bounded size (no one-record-per-file explosion that would swamp
     * the write-back crash model's fixed file table).
     */
    if (!adv_file && lp->lsn.offset != 0 && (uint32_t)lp->lsn.offset * 2 > lp->log_size &&
        hdr->size + sizeof(LOGP) + dbt->size <= lp->log_nsize &&
        DB_BUGGIFY(BUGGIFY_LOG_NEWFILE_EARLY))
        adv_file = 1;
#endif

    /*
     * If this information won't fit in the file, or if we're a
     * replication client environment and have been told to do so,
     * swap files.
     */
    if (adv_file || lp->lsn.offset == 0 || lp->lsn.offset + hdr->size + dbt->size > lp->log_size) {
        if (hdr->size + sizeof(LOGP) + dbt->size > lp->log_nsize) {
            __db_errx(env,
                      DB_STR_A("2513",
                               "DB_ENV->log_put: record larger than maximum file size (%lu > %lu)",
                               "%lu %lu"),
                      (unsigned long)hdr->size + sizeof(LOGP) + dbt->size, (unsigned long)lp->log_nsize);
            return EINVAL;
        }

        if ((ret = __log_newfile(dblp, NULL, 0, 0)) != 0)
            return ret;

        /*
         * Flag that we switched files, in case we're a master
         * and need to send this information to our clients.
         * We postpone doing the actual send until we can
         * safely release the log region lock and are doing so
         * anyway.
         */
        newfile = 1;
    }

    /* If we switched log files, let our caller know where. */
    if (newfile)
        *old_lsnp = old_lsn;

    /* Actually put the record. */
    return (__log_putr(dblp, lsn, dbt, lp->lsn.offset - lp->len, hdr));
}

/*
 *	Flush a record.
 */
static int __log_flush_commit(struct __env *env, const struct db_lsn *lsnp, uint32_t flags)
{
    HDR hdr;
    int ret, t_ret;
    size_t nr, nw;
    uint8_t *buffer;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    struct db_lsn flush_lsn = *lsnp;

    ret = 0;

    /*
     * DB_FLUSH:
     *	Flush a record for which the DB_FLUSH flag to log_put was set.
     *
     * DB_LOG_WRNOSYNC:
     *	If there's anything in the current log buffer, write it out.
     */
    if (flags_isset(flags, DB_FLUSH))
        ret = __log_flush_int(dblp, &flush_lsn, 1);
    else if (!lp->db_log_inmemory && lp->b_off != 0)
        if ((ret = __log_write(dblp, dblp->bufp, (uint32_t)lp->b_off)) == 0)
            lp->b_off = 0;

    /*
     * If a flush supporting a transaction commit fails, we must abort the
     * transaction.  (If we aren't doing a commit, return the failure; if
     * if the commit we care about made it to disk successfully, we just
     * ignore the failure, because there's no way to undo the commit.)
     */
    if (ret == 0 || !flags_isset(flags, DB_LOG_COMMIT))
        return ret;

    if (flags_isset(flags, DB_FLUSH) ? flush_lsn.file != lp->s_lsn.file || flush_lsn.offset < lp->s_lsn.offset
                           : flush_lsn.file != lp->lsn.file || flush_lsn.offset < lp->w_off)
        return 0;

    if (IS_REP_MASTER(env)) {
        __db_err(env, ret, DB_STR("2514", "Write failed on MASTER commit."));
        return (__env_panic(env, ret));
    }

    /*
     * Else, make sure that the commit record does not get out after we
     * abort the transaction.  Do this by overwriting the commit record
     * in the buffer.  (Note that other commits in this buffer will wait
     * until a successful write happens, we do not wake them.)  We point
     * at the right part of the buffer and write an abort record over the
     * commit.  We must then try and flush the buffer again, since the
     * interesting part of the buffer may have actually made it out to
     * disk before there was a failure, we can't know for sure.
     */
    if (flush_lsn.offset > lp->w_off) {
        t_ret = __txn_force_abort(env, dblp->bufp + flush_lsn.offset - lp->w_off);
        if (t_ret != 0)
            return (__env_panic(env, t_ret));
    } else {
        /*
         * The buffer was written, but its not on disk, we
         * must read it back and force things from a commit
         * state to an abort state.  Lots of things could fail
         * here and we will be left with a commit record but
         * a panic return.
         */
        if ((t_ret = __os_seek(env, dblp->lfhp, 0, 0, flush_lsn.offset)) != 0 ||
            (t_ret = __os_read(env, dblp->lfhp, &hdr, HDR_NORMAL_SZ, &nr)) != 0 ||
            nr != HDR_NORMAL_SZ)
            return (__env_panic(env, t_ret == 0 ? EIO : t_ret));
        if (LOG_SWAPPED(env))
            __log_hdrswap(&hdr, env_crypto_on(env));
        if ((t_ret = __os_malloc(env, hdr.len, &buffer)) != 0 ||
            (t_ret = __os_seek(env, dblp->lfhp, 0, 0, flush_lsn.offset)) != 0 ||
            (t_ret = __os_read(env, dblp->lfhp, buffer, hdr.len, &nr)) != 0 || nr != hdr.len ||
            (t_ret = __txn_force_abort(env, buffer)) != 0 ||
            (t_ret = __os_seek(env, dblp->lfhp, 0, 0, flush_lsn.offset)) != 0 ||
            (t_ret = __os_write(env, dblp->lfhp, buffer, nr, &nw)) != 0 || nw != nr)
            return (__env_panic(env, t_ret == 0 ? EIO : t_ret));
        free(buffer);
    }
    /*
     * Try to flush the log again, if the disk just bounced then we
     * want to be sure it does not go away again before we write the
     * abort record.
     */
    (void)__log_flush_int(dblp, &flush_lsn, 0);

    return ret;
}

/*
 *	Initialize and switch to a new log file.  (Note that this is
 * called both when no log yet exists and when we fill a log file.)
 */
int __log_newfile(DB_LOG *dblp, struct db_lsn *lsnp, uint32_t logfile, uint32_t version)
{
    struct db_dbt t;
    struct db_lsn lsn;
    HDR hdr;
    LOGP *tpersist;
    int need_free, ret;
    uint32_t lastoff;

    struct __env *env = dblp->env;
    LOG *lp = dblp->reginfo.primary;

    /*
     * If we're not specifying a specific log file number and we're
     * not at the beginning of a file already, start a new one.
     */
    if (logfile == 0 && lp->lsn.offset != 0) {
        /*
         * Flush the log so this file is out and can be closed.  We
         * cannot release the region lock here because we need to
         * protect the end of the file while we switch.  In
         * particular, a thread with a smaller record than ours
         * could detect that there is space in the log. Even
         * blocking that event by declaring the file full would
         * require all threads to wait here so that the lsn.file
         * can be moved ahead after the flush completes.  This
         * probably can be changed if we had an lsn for the
         * previous file and one for the current, but it does not
         * seem like this would get much more throughput, if any.
         */
        if ((ret = __log_flush_int(dblp, NULL, 0)) != 0)
            return ret;

        /*
         * Save the last known offset from the previous file, we'll
         * need it to initialize the persistent header information.
         */
        lastoff = lp->lsn.offset;

        /* Point the current LSN to the new file. */
        ++lp->lsn.file;
        lp->lsn.offset = 0;

        /* Reset the file write offset. */
        lp->w_off = 0;
    } else
        lastoff = 0;

    /*
     * Replication may require we reset the log file name space entirely.
     * In that case we also force a file switch so that replication can
     * clean up old files.
     */
    if (logfile != 0) {
        lp->lsn.file = logfile;
        lp->lsn.offset = 0;
        lp->w_off = 0;
        if (lp->db_log_inmemory) {
            lsn = lp->lsn;
            (void)__log_zero(env, &lsn);
        } else {
            lp->s_lsn = lp->lsn;
            ret = __log_newfh(dblp, 1);
            if (ret != 0)
                return ret;
        }
    }

    DB_ASSERT(env, lp->db_log_inmemory || lp->b_off == 0);
    if (lp->db_log_inmemory && (ret = __log_inmem_newfile(dblp, lp->lsn.file)) != 0)
        return ret;

    /*
     * Insert persistent information as the first record in every file.
     * Note that the previous length is wrong for the very first record
     * of the log, but that's okay, we check for it during retrieval.
     */
    memset(&t, 0, sizeof(t));
    memset(&hdr, 0, sizeof(HDR));

    need_free = 0;
    size_t tsize = sizeof(LOGP);
    DB_CIPHER *db_cipher = env->env_crypto_handle;
    if (env_crypto_on(env))
        tsize += db_cipher->adj_size(tsize);
    {
        size_t alloc_num = 1;
        size_t alloc_size = tsize;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        tpersist = calloc(alloc_num, alloc_size);
        ret = 0;
        if (tpersist == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0)
        return ret;
    need_free = 1;
    /*
     * If we're told what version to make this file, then we
     * need to be at that version.  Update here.
     */
    if (version != 0) {
        __log_set_version(env, version);
        ret = __env_init_rec(env, version);
        if (ret != 0)
            goto err;
    }
    lp->persist.log_size = lp->log_size = lp->log_nsize;
    memcpy(tpersist, &lp->persist, sizeof(LOGP));
    dbt_set(&t, tpersist, tsize);
    if (LOG_SWAPPED(env))
        __log_persistswap(tpersist);

    ret = __log_encrypt_record(env, &t, &hdr, (uint32_t)sizeof(LOGP));
    if (ret != 0)
        goto err;

    ret = __log_putr(dblp, &lsn, &t, lastoff == 0 ? 0 : lastoff - lp->len, &hdr);
    if (ret != 0)
        goto err;

    /* Update the LSN information returned to the caller. */
    if (lsnp != NULL)
        *lsnp = lp->lsn;

err:
    if (need_free)
        free(tpersist);
    return ret;
}

/*
 *	Actually put a record into the log.
 */
static int __log_putr(DB_LOG *dblp, struct db_lsn *lsn, const struct db_dbt *dbt, uint32_t prev, HDR *h)
{
    HDR tmp, *hdr;
    int ret, t_ret;
    size_t nr;

    struct __env *env = dblp->env;
    LOG *lp = dblp->reginfo.primary;

    /*
     * If we weren't given a header, use a local one.
     */
    DB_CIPHER *db_cipher = env->env_crypto_handle;
    if (h == NULL) {
        hdr = &tmp;
        memset(hdr, 0, sizeof(HDR));
        if (env_crypto_on(env))
            hdr->size = HDR_CRYPTO_SZ;
        else
            hdr->size = HDR_NORMAL_SZ;
    } else
        hdr = h;

    /* Save our position in case we fail. */
    size_t b_off = lp->b_off;
    uint32_t w_off = lp->w_off;
    struct db_lsn f_lsn = lp->f_lsn;

    /*
     * Initialize the header.  If we just switched files, lsn.offset will
     * be 0, and what we really want is the offset of the previous record
     * in the previous file.  Fortunately, prev holds the value we want.
     */
    hdr->prev = prev;
    hdr->len = (uint32_t)hdr->size + dbt->size;

#ifdef HAVE_LOG_CHECKSUM
    /*
     * If we were passed in a nonzero checksum, our caller calculated
     * the checksum before acquiring the log mutex, as an optimization.
     *
     * If our caller calculated a real checksum of 0, we'll needlessly
     * recalculate it.  C'est la vie;  there's no out-of-bounds value
     * here.
     */
    if (hdr->chksum[0] == 0) {
        if (lp->persist.version < DB_LOGCHKSUM)
            __db_chksum(NULL, dbt->data, dbt->size, (env_crypto_on(env)) ? db_cipher->mac_key : NULL,
                        hdr->chksum);
        else
            __db_chksum(hdr, dbt->data, dbt->size, (env_crypto_on(env)) ? db_cipher->mac_key : NULL,
                        hdr->chksum);
    } else if (lp->persist.version >= DB_LOGCHKSUM)
        /*
         * We need to include hdr->prev and len here, since they were
         * still zero at the time of the caller's __db_chksum() call.
         */
        log_hdr_sum(env_crypto_on(env), hdr, hdr->chksum);
#endif

    if (lp->db_log_inmemory &&
        (ret = __log_inmem_chkspace(dblp, (uint32_t)hdr->size + dbt->size)) != 0)
        goto err;

    /*
     * The offset into the log file at this point is the LSN where
     * we're about to put this record, and is the LSN the caller wants.
     */
    *lsn = lp->lsn;

    nr = hdr->size;
    if (LOG_SWAPPED(env))
        __log_hdrswap(hdr, env_crypto_on(env));

    /* nr can't overflow a 32 bit value - header size is internal. */
    ret = __log_fill(dblp, lsn, hdr, (uint32_t)nr);

    if (LOG_SWAPPED(env))
        __log_hdrswap(hdr, env_crypto_on(env));

    if (ret != 0)
        goto err;

    ret = __log_fill(dblp, lsn, dbt->data, dbt->size);
    if (ret != 0)
        goto err;

    lp->len = (uint32_t)(hdr->size + dbt->size);
    lp->lsn.offset += lp->len;
    return 0;
err:
    /*
     * If we wrote more than one buffer before failing, get the
     * first one back.  The extra buffers will fail the checksums
     * and be ignored.
     */
    if (w_off + lp->buffer_size < lp->w_off) {
        DB_ASSERT(env, !lp->db_log_inmemory);
        if ((t_ret = __os_seek(env, dblp->lfhp, 0, 0, w_off)) != 0 ||
            (t_ret = __os_read(env, dblp->lfhp, dblp->bufp, b_off, &nr)) != 0)
            return (__env_panic(env, t_ret));
        if (nr != b_off) {
            __db_errx(env, DB_STR("2515", "Short read while restoring log"));
            return (__env_panic(env, EIO));
        }
    }

    /* Reset to where we started. */
    lp->w_off = w_off;
    lp->b_off = b_off;
    lp->f_lsn = f_lsn;

    return ret;
}

/*
 *	struct __env->log_flush pre/post processing.
 */
int __log_flush_pp(DB_ENV *dbenv, const struct db_lsn *lsn)
{
    DB_THREAD_INFO *ip;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_flush", DB_INIT_LOG);

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__log_flush(env, lsn)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 * See if we need to wait.  s_lsn is not locked so some care is needed.
 * The sync point can only move forward.  The lsnp->file cannot be
 * greater than the s_lsn.file.  If the file we want is in the past
 * we are done.  If the file numbers are the same check the offset.
 * This all assumes we can read an 32-bit quantity in one state or
 * the other, not in transition.
 */
#define ALREADY_FLUSHED(lp, lsnp)                                                                  \
    (((lp)->s_lsn.file > (lsnp)->file) ||                                                          \
     ((lp)->s_lsn.file == (lsnp)->file && (lp)->s_lsn.offset > (lsnp)->offset))

/*
 *	Group commit (the leader/followers batching of commit-record flushes
 *	in __log_flush_int) is on by default; setting DB_NO_GROUP_COMMIT in
 *	the environment disables the waiter queue, so each committer performs
 *	its own flush.  Read once, cached process-wide.
 *
 *	This exists to make the value of group commit measurable from a single
 *	binary (A/B the same build with and without the variable) and to give
 *	a bisect switch if the coordination is ever suspected in a bug.  It
 *	does NOT weaken durability in either position: with the queue disabled
 *	every committer flushes for itself, which is strictly more flushing,
 *	and the "is my LSN durable" test at the top of the flush block is
 *	unchanged.  Same reasoning and same shape as DB_NO_RSNAP in
 *	src/btree/bt_search.c.
 */
static int __log_group_commit_enabled(void)
{
    static int cached = -1;

    if (cached == -1)
        cached = getenv("DB_NO_GROUP_COMMIT") != NULL ? 0 : 1;
    return cached;
}

/*
 *	struct __env->log_flush
 */
int __log_flush(struct __env *env, const struct db_lsn *lsn)
{

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;
    if (lsn != NULL && ALREADY_FLUSHED(lp, lsn))
        return 0;
    LOG_SYSTEM_LOCK(env);
    int ret = __log_flush_int(dblp, lsn, 1);
    LOG_SYSTEM_UNLOCK(env);
    return ret;
}

/*
 *	Write all records less than or equal to the specified LSN; internal
 *	version.
 */
int __log_flush_int(DB_LOG *dblp, const struct db_lsn *lsnp, int release)
{
    struct __db_commit *commit;
    struct db_lsn flush_lsn, f_lsn;
    size_t b_off;
    uint32_t w_off;
#ifdef HAVE_STATISTICS
    uint32_t ncommit;
#endif
    int do_flush, first, ret;
    DB_HOFF_DECL_WAIT;
    DB_HOFF_DECL_ROUND;

    struct __env *env = dblp->env;
    LOG *lp = dblp->reginfo.primary;
#ifdef HAVE_STATISTICS
    ncommit = 0;
#endif
    ret = 0;
#ifdef HAVE_HANDOFF_TRACE
    __db_hoff_init();
#endif

    if (lp->db_log_inmemory) {
        lp->s_lsn = lp->lsn;
        STAT(++lp->stat.st_scount);
        return 0;
    }

    /*
     * If no LSN specified, flush the entire log by setting the flush LSN
     * to the last LSN written in the log.  Otherwise, check that the LSN
     * isn't a non-existent record for the log.
     */
    if (lsnp == NULL) {
        flush_lsn.file = lp->lsn.file;
        flush_lsn.offset = lp->lsn.offset - lp->len;
    } else if (lsnp->file > lp->lsn.file ||
               (lsnp->file == lp->lsn.file && lsnp->offset > lp->lsn.offset - lp->len)) {
        __db_errx(
            env,
            DB_STR_A("2516", "DB_ENV->log_flush: LSN of %lu/%lu past current end-of-log of %lu/%lu",
                     "%lu %lu %lu %lu"),
            (unsigned long)lsnp->file, (unsigned long)lsnp->offset, (unsigned long)lp->lsn.file, (unsigned long)lp->lsn.offset);
        __db_errx(env, DB_STR("2517", "Database environment corrupt; the wrong log files may "
                                      "have been removed or incompatible database files "
                                      "imported from another environment"));
        return (__env_panic(env, DB_RUNRECOVERY));
    } else {
        if (ALREADY_FLUSHED(lp, lsnp))
            return 0;
        flush_lsn = *lsnp;
    }

    /*
     * If a flush is in progress and we're allowed to do so, drop
     * the region lock and block waiting for the next flush.
     *
     * This is group commit: the thread that is already flushing acts as
     * the leader and, when its fsync completes, wakes every queued waiter
     * whose commit LSN that fsync made durable (the log_compare against
     * lp->s_lsn in the wake pass below).  A waiter therefore only returns
     * success after the durable watermark has been observed to cover its
     * own LSN -- it never infers coverage from the mere fact that a flush
     * happened.
     */
    if (release && lp->in_flush != 0 && __log_group_commit_enabled()) {
        if ((commit = SH_TAILQ_FIRST(&lp->free_commits, __db_commit)) == NULL) {
            ret = __env_alloc(&dblp->reginfo, sizeof(struct __db_commit), &commit);
            if (ret != 0)
                goto flush;
            memset(commit, 0, sizeof(*commit));
            if ((ret = __mutex_alloc(env, MTX_TXN_COMMIT, DB_MUTEX_SELF_BLOCK,
                                     &commit->mtx_txnwait)) != 0) {
                __env_alloc_free(&dblp->reginfo, commit);
                return ret;
            }
            if ((commit->mtx_txnwait) != MUTEX_INVALID && mutex_lock(env, commit->mtx_txnwait, __FILE__, __LINE__) != 0)
                return DB_RUNRECOVERY;
        } else
            SH_TAILQ_REMOVE(&lp->free_commits, commit, links, __db_commit);

        lp->ncommit++;

        /*
         * Flushes may be requested out of LSN order;  be
         * sure we only move lp->t_lsn forward.
         */
        if (log_compare(&lp->t_lsn, &flush_lsn) < 0)
            lp->t_lsn = flush_lsn;

        commit->lsn = flush_lsn;
        SH_TAILQ_INSERT_HEAD(&lp->commits, commit, links, __db_commit);
        DB_HOFF_WAIT_ENQUEUE(env, lp);
        LOG_SYSTEM_UNLOCK(env);
        /* Wait here for the in-progress flush to finish. */
        if ((commit->mtx_txnwait) != MUTEX_INVALID && mutex_lock(env, commit->mtx_txnwait, __FILE__, __LINE__) != 0)
            return DB_RUNRECOVERY;
        DB_HOFF_WAIT_WOKEN(env);
        LOG_SYSTEM_LOCK(env);
        DB_HOFF_WAIT_DONE(env, lp);

        lp->ncommit--;
        /*
         * Grab the flag before freeing the struct to see if
         * we need to flush the log to commit.  If so,
         * use the maximal lsn for any committing thread.
         */
        do_flush = f_isset(commit->flags, DB_COMMIT_FLUSH);
        f_clear(&commit->flags, DB_COMMIT_FLUSH);
        SH_TAILQ_INSERT_HEAD(&lp->free_commits, commit, links, __db_commit);
        if (do_flush) {
            lp->in_flush--;
            flush_lsn = lp->t_lsn;
        } else if (ALREADY_FLUSHED(lp, &flush_lsn))
            /*
             * We were woken as a follower of somebody else's
             * flush, and the durable watermark lp->s_lsn now
             * covers our own commit LSN, so our record is on
             * stable storage and we may report success.
             *
             * The waker only unlocks a waiter's mtx_txnwait after
             * testing that same coverage (the log_compare against
             * lp->s_lsn in the wake pass at the end of this
             * function), and it does so holding the region lock,
             * which we have just reacquired.  s_lsn only ever
             * moves forward, so coverage once established cannot
             * be lost, and this test is expected to pass.
             *
             * We verify it rather than assume it.  This return is
             * the single place where a transaction whose commit
             * record might not be durable could be reported
             * committed, so a bug anywhere in the wake path would
             * become silent data loss instead of a detectable
             * failure.  Testing the watermark here makes the
             * durability of the return value depend only on
             * lp->s_lsn, never on having been woken correctly.
             */
            return 0;
        else {
            /*
             * Unreachable by the argument above: we were woken
             * without the baton and without coverage.  Rather than
             * return a commit we cannot prove is durable, fall
             * through and flush for ourselves.  Loud in a
             * DIAGNOSTIC build, correct in any build.
             */
            DB_ASSERT(env, ALREADY_FLUSHED(lp, &flush_lsn));
        }
    }

    /*
     * Protect flushing with its own mutex so we can release
     * the region lock except during file switches.
     */
flush:
    do { if ((lp->mtx_flush) != MUTEX_INVALID && mutex_lock(env, lp->mtx_flush, __FILE__, __LINE__) != 0) return DB_RUNRECOVERY; } while (0);

    /*
     * If the LSN is less than or equal to the last-sync'd LSN, we're done.
     * Note, the last-sync LSN saved in s_lsn is the LSN of the first byte
     * after the byte we absolutely know was written to disk, so the test
     * is <, not <=.
     */
    if (flush_lsn.file < lp->s_lsn.file ||
        (flush_lsn.file == lp->s_lsn.file && flush_lsn.offset < lp->s_lsn.offset)) {
        if ((lp->mtx_flush) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_flush) != 0)
            return DB_RUNRECOVERY;
        goto done;
    }

    /*
     * We may need to write the current buffer.  We have to write the
     * current buffer if the flush LSN is greater than or equal to the
     * buffer's starting LSN.
     *
     * Otherwise, it's still possible that this thread may never have
     * written to this log file.  Acquire a file descriptor if we don't
     * already have one.
     */
    if (lp->b_off != 0 && log_compare(&flush_lsn, &lp->f_lsn) >= 0) {
        ret = __log_write(dblp, dblp->bufp, (uint32_t)lp->b_off);
        if (ret != 0) {
            if ((lp->mtx_flush) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_flush) != 0)
                return DB_RUNRECOVERY;
            goto done;
        }

        lp->b_off = 0;
    } else if (dblp->lfhp == NULL || dblp->lfname != lp->lsn.file)
        if ((ret = __log_newfh(dblp, 0)) != 0) {
            if ((lp->mtx_flush) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_flush) != 0)
                return DB_RUNRECOVERY;
            goto done;
        }

    /*
     * We are going to flush, release the region.
     * First get the current state of the buffer since
     * another write may come in, but we may not flush it.
     */
    b_off = lp->b_off;
    w_off = lp->w_off;
    f_lsn = lp->f_lsn;
    lp->in_flush++;
    DB_HOFF_LEAD_BEGIN(env);
    if (release)
        LOG_SYSTEM_UNLOCK(env);

    /* Sync all writes to disk. */
    DB_HOFF_FSYNC_BEGIN(env);
#if defined(HAVE_DST)
#if DB_DST_BUG(1)
    /*
     * PLANTED BUG NODURABLE (DB_DST_INJECT_BUG=1): skip the log fsync
     * but still ack the commit as durable.  The write-back model's
     * durable frontier never advances past this record, so a crash
     * drops it -- and a commit the caller believes is durable is lost.
     * test_sim_crash_recover's "every committed txn survives" invariant
     * fires.  Compiled out of every normal build.
     */
    ret = 0;
#else
    if ((ret = __os_fsync(env, dblp->lfhp)) != 0) {
        if ((lp->mtx_flush) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_flush) != 0)
            return DB_RUNRECOVERY;
        if (release)
            LOG_SYSTEM_LOCK(env);
        lp->in_flush--;
        goto done;
    }
#endif
#else
    ret = __os_fsync(env, dblp->lfhp);
    if (ret != 0) {
        if ((lp->mtx_flush) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_flush) != 0)
            return DB_RUNRECOVERY;
        if (release)
            LOG_SYSTEM_LOCK(env);
        lp->in_flush--;
        goto done;
    }
#endif

    /*
     * Set the last-synced LSN.
     * This value must be set to the LSN past the last complete
     * record that has been flushed.  This is at least the first
     * lsn, f_lsn.  If the buffer is empty, b_off == 0, then
     * we can move up to write point since the first lsn is not
     * set for the new buffer.
     */
    DB_HOFF_FSYNC_END(env);
    lp->s_lsn = f_lsn;
    if (b_off == 0)
        lp->s_lsn.offset = w_off;

    if ((lp->mtx_flush) != MUTEX_INVALID && mutex_unlock(env, lp->mtx_flush) != 0)
        return DB_RUNRECOVERY;
    if (release)
        LOG_SYSTEM_LOCK(env);

    lp->in_flush--;
    STAT(++lp->stat.st_scount);

    /*
     * How many flush calls (usually commits) did this call actually sync?
     * At least one, if it got here.
     */
#ifdef HAVE_STATISTICS
    ncommit = 1;
#endif
done:
    if (lp->ncommit != 0) {
        first = 1;
        SH_TAILQ_FOREACH(commit, &lp->commits, links, __db_commit)
        if (log_compare(&lp->s_lsn, &commit->lsn) > 0) {
            if ((commit->mtx_txnwait) != MUTEX_INVALID && mutex_unlock(env, commit->mtx_txnwait) != 0)
                return DB_RUNRECOVERY;
            SH_TAILQ_REMOVE(&lp->commits, commit, links, __db_commit);
#ifdef HAVE_STATISTICS
            ncommit++;
#endif
            DB_HOFF_WOKE_ONE;
        } else if (first == 1) {
            f_set(&commit->flags, DB_COMMIT_FLUSH);
            if ((commit->mtx_txnwait) != MUTEX_INVALID && mutex_unlock(env, commit->mtx_txnwait) != 0)
                return DB_RUNRECOVERY;
            SH_TAILQ_REMOVE(&lp->commits, commit, links, __db_commit);
            /*
                 * This thread will wake and flush.
                 * If another thread commits and flushes
                 * first we will waste a trip trough the
                 * mutex.
                 */
            lp->in_flush++;
            first = 0;
            DB_HOFF_BATON_ONE;
        }
    }
    DB_HOFF_LEAD_END(env, lp);
#ifdef HAVE_STATISTICS
    if (lp->stat.st_maxcommitperflush < ncommit)
        lp->stat.st_maxcommitperflush = ncommit;
    if (lp->stat.st_mincommitperflush > ncommit || lp->stat.st_mincommitperflush == 0)
        lp->stat.st_mincommitperflush = ncommit;
#endif

    return ret;
}

/*
 *	Write information into the log.
 */
static int __log_fill(DB_LOG *dblp, struct db_lsn *lsn, void *addr, uint32_t len)
{
    uint32_t bsize, nrec;
    size_t nw, remain;
    int ret;

    LOG *lp = dblp->reginfo.primary;
    bsize = lp->buffer_size;

    if (lp->db_log_inmemory) {
        __log_inmem_copyin(dblp, lp->b_off, addr, len);
        lp->b_off = (lp->b_off + len) % lp->buffer_size;
        return 0;
    }

    while (len > 0) { /* Copy out the data. */
        /*
         * If we're beginning a new buffer, note the user LSN to which
         * the first byte of the buffer belongs.  We have to know this
         * when flushing the buffer so that we know if the in-memory
         * buffer needs to be flushed.
         */
        if (lp->b_off == 0)
            lp->f_lsn = *lsn;

        /*
         * If we're on a buffer boundary and the data is big enough,
         * copy as many records as we can directly from the data.
         */
        if (lp->b_off == 0 && len >= bsize) {
            nrec = len / bsize;
            ret = __log_write(dblp, addr, nrec * bsize);
            if (ret != 0)
                return ret;
            addr = (uint8_t *)addr + nrec * bsize;
            len -= nrec * bsize;
            STAT(++lp->stat.st_wcount_fill);
            continue;
        }

        /* Figure out how many bytes we can copy this time. */
        remain = bsize - lp->b_off;
        nw = remain > len ? len : remain;
        memcpy(dblp->bufp + lp->b_off, addr, nw);
        addr = (uint8_t *)addr + nw;
        len -= (uint32_t)nw;
        lp->b_off += (uint32_t)nw;

        /* If we fill the buffer, flush it. */
        if (lp->b_off == bsize) {
            ret = __log_write(dblp, dblp->bufp, bsize);
            if (ret != 0)
                return ret;
            lp->b_off = 0;
            STAT(++lp->stat.st_wcount_fill);
        }
    }
    return 0;
}

/*
 *	Write the log buffer through a descriptor opened O_DIRECT.
 *
 * O_DIRECT constrains all three of the buffer address, the file offset and the
 * transfer length to be multiples of the device block size.  __log_write
 * satisfies none of them: `addr' is either the region log buffer or a caller's
 * record, `lp->w_off' is a byte-granular append frontier, and `len' is an
 * arbitrary record length.  That is defect P3 -- under DB_LOG_DIRECT the first
 * transactional struct db->open failed EINVAL on a 1-byte and then a 131-byte write.
 *
 * We restage each write into a block-aligned window:
 *
 *	base = w_off rounded DOWN to a block, head = w_off - base
 *
 * and emit whole blocks covering [base, w_off + len).  The head bytes are the
 * tail of a record a PREVIOUS write already placed in the file, so we read that
 * leading block back and rewrite it byte-for-byte identically; the trailing
 * partial block is zero-padded.
 *
 * Why the log stays readable:  the padding lies strictly beyond lp->w_off + len,
 * ground the reader already treats as end-of-log, and which a log file is
 * already zero/sparse over (__db_file_extend / DBLOG_ZERO preallocate it that
 * way).  The next write re-covers it with real data.  LSN space is untouched:
 * w_off still advances by exactly `len', so no offset, f_lsn, s_lsn or
 * buffer-index arithmetic anywhere else changes meaning.
 *
 * Why durability is unchanged:  rewriting the leading block with identical
 * bytes is what the buffered path already does -- the page cache writes back
 * whole pages, so a page holding an already-fsync'd record is rewritten when
 * the next record lands in it.  The only exposure is a torn sector, which is
 * exactly what the per-record log checksum exists to detect and which makes the
 * reader stop at that record.  Both __os_io error returns propagate.
 *
 * ponytail: one pwrite per block, so a flush larger than a block costs more I/O
 * operations than the single unaligned write it replaces, and a write that does
 * not start on a boundary costs one extra block read.  Caching the trailing
 * partial block across calls would remove the read, but needs a field in DB_LOG,
 * which __env_struct_sig hashes -- that would invalidate every existing
 * environment for an optional flag.  Revisit if DB_LOG_DIRECT throughput
 * matters more than on-disk compatibility.
 */
static int __log_write_direct(DB_LOG *dblp, uint8_t *addr, uint32_t len)
{
    struct __env *env;
    LOG *lp;
    size_t nio;
    uint32_t base, head, n, off, total;
    int ret;
    uint8_t *stage;
    /* One block, plus the slack ALIGNP_INC needs to round the base up. */
    uint8_t stagebuf[2 * DB_LG_DIRECT_ALIGN];

    env = dblp->env;
    lp = dblp->reginfo.primary;
    stage = ALIGNP_INC(stagebuf, DB_LG_DIRECT_ALIGN);

    base = lp->w_off & ~(uint32_t)(DB_LG_DIRECT_ALIGN - 1);
    head = lp->w_off - base;
    total = head + len;

    /*
     * Recover the bytes of the leading block that precede our data.  An
     * earlier write put them there, so the file is at least w_off long; a
     * read that cannot reach w_off means the log was truncated under us,
     * and rewriting the block from stack garbage would destroy a durable
     * record.  Fail instead.
     */
    if (head != 0) {
        if ((ret = __os_io(env, DB_IO_READ, dblp->lfhp, 0, 0, base, DB_LG_DIRECT_ALIGN, stage,
                           &nio)) != 0)
            return ret;
        if (nio < (size_t)head) {
            __db_errx(env, "Short read of the log block preceding offset %lu", (unsigned long)lp->w_off);
            return EIO;
        }
    }

    for (off = 0; off < total; off += n) {
        n = total - off;
        if (n > DB_LG_DIRECT_ALIGN)
            n = DB_LG_DIRECT_ALIGN;
        /*
         * stage[0, head) already holds the recovered head bytes; every
         * later block starts on a boundary, so it is all payload.
         */
        if (off == 0)
            memcpy(stage + head, addr, n - head);
        else
            memcpy(stage, addr + (off - head), n);
        /* Zero-pad a trailing partial block. */
        if (n != DB_LG_DIRECT_ALIGN)
            memset(stage + n, 0, DB_LG_DIRECT_ALIGN - n);
        if ((ret = __os_io(env, DB_IO_WRITE, dblp->lfhp, 0, 0, base + off, DB_LG_DIRECT_ALIGN,
                           stage, &nio)) != 0)
            return ret;
    }

    return 0;
}

/*
 *	Write the log buffer to disk.
 */
static int __log_write(DB_LOG *dblp, void *addr, uint32_t len)
{
    size_t nw;
    int ret;

    struct __env *env = dblp->env;
    LOG *lp = dblp->reginfo.primary;

    DB_ASSERT(env, !lp->db_log_inmemory);

    /*
     * If we haven't opened the log file yet or the current one has
     * changed, acquire a new log file.  We are creating the file if we're
     * about to write to the start of it, in other words, if the write
     * offset is zero.
     */
    if (dblp->lfhp == NULL || dblp->lfname != lp->lsn.file || dblp->lf_timestamp != lp->timestamp)
        if ((ret = __log_newfh(dblp, lp->w_off == 0)) != 0)
            return ret;

    /*
     * If we're writing the first block in a log file on a filesystem that
     * guarantees unwritten blocks are zero-filled, we set the size of the
     * file in advance.  This increases sync performance on some systems,
     * because they don't need to update metadata on every sync.
     *
     * Ignore any error -- we may have run out of disk space, but that's no
     * reason to quit.
     *
     * Skipped under DBLOG_DIRECT: both helpers do byte- and buffer_size-
     * granular I/O that O_DIRECT rejects (the 1-byte __db_file_extend write
     * is the first EINVAL P3 reported).  The errors are already ignored, so
     * the only thing lost is the optimization -- but the syserr each failed
     * call logged named the wrong culprit on every log file creation.
     */
#ifdef HAVE_FILESYSTEM_NOTZERO
    if (lp->w_off == 0 && !f_isset(dblp->flags, DBLOG_DIRECT) && !__os_fs_notzero()) {
#else
    if (lp->w_off == 0 && !f_isset(dblp->flags, DBLOG_DIRECT)) {
#endif
        (void)__db_file_extend(env, dblp->lfhp, lp->log_size);
        if (f_isset(dblp->flags, DBLOG_ZERO))
            (void)__db_zero_extend(env, dblp->lfhp, 0, lp->log_size / lp->buffer_size,
                                   lp->buffer_size);
    }

    /*
     * Seek to the offset in the file (someone may have written it
     * since we last did).
     */
    if ((ret = f_isset(dblp->flags, DBLOG_DIRECT)
                   ? __log_write_direct(dblp, addr, len)
                   : __os_io(env, DB_IO_WRITE, dblp->lfhp, 0, 0, lp->w_off, len, addr, &nw)) != 0) {
#if defined(HAVE_DST)
#if DB_DST_BUG(8)
        /*
         * PLANTED BUG LOGWRITEIGNORE (DB_DST_INJECT_BUG=8): swallow
         * the log write error (e.g. ENOSPC / EIO) and fall through as
         * if the record reached the file, advancing lp->w_off.  A
         * commit is then acked whose log bytes never persisted; after
         * a crash the record is gone.  test_sim_log_enospc's "an
         * acked commit whose log write failed must not silently
         * vanish" invariant fires.  Compiled out of every normal
         * build.
         */
        ret = 0;
#else
        return ret;
#endif
#else
        return ret;
#endif
    }

    /* Reset the buffer offset and update the seek offset. */
    lp->w_off += len;

    /* Update written statistics. */
    if ((lp->stat.st_wc_bytes += len) >= MEGABYTE) {
        lp->stat.st_wc_bytes -= MEGABYTE;
        ++lp->stat.st_wc_mbytes;
    }
#ifdef HAVE_STATISTICS
    if ((lp->stat.st_w_bytes += len) >= MEGABYTE) {
        lp->stat.st_w_bytes -= MEGABYTE;
        ++lp->stat.st_w_mbytes;
    }
    ++lp->stat.st_wcount;
#endif

    return 0;
}

/*
 *	struct __env->log_file pre/post processing.
 */
int __log_file_pp(DB_ENV *dbenv, const struct db_lsn *lsn, char *namep, size_t len)
{
    DB_THREAD_INFO *ip;
    int ret, set;

    struct __env *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_file", DB_INIT_LOG);

    if ((ret = __log_get_config(dbenv, DB_LOG_IN_MEMORY, &set)) != 0)
        return ret;
    if (set) {
        __db_errx(env, DB_STR("2518", "DB_ENV->log_file is illegal with in-memory logs"));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    REPLICATION_WRAP(env, (__log_file(env, lsn, namep, len)), 0, ret);
    env_leave(env, ip);
    return ret;
}

/*
 *	struct __env->log_file.
 */
static int __log_file(struct __env *env, const struct db_lsn *lsn, char *namep, size_t len)
{
    char *name;

    DB_LOG *dblp = env->env_lg_handle;
    LOG_SYSTEM_LOCK(env);
    int ret = __log_name(dblp, lsn->file, &name, NULL, 0);
    LOG_SYSTEM_UNLOCK(env);
    if (ret != 0)
        return ret;

    /* Check to make sure there's enough room and copy the name. */
    if (len < strlen(name) + 1) {
        *namep = '\0';
        __db_errx(env, DB_STR("2519", "DB_ENV->log_file: name buffer is too short"));
        return EINVAL;
    }
    (void)strcpy(namep, name);
    free(name);

    return 0;
}

/*
 *	Acquire a file handle for the current log file.
 */
static int __log_newfh(DB_LOG *dblp, int create)
{
    int ret;
    logfile_validity status;

    struct __env *env = dblp->env;
    LOG *lp = dblp->reginfo.primary;

    /* Close any previous file descriptor. */
    if (dblp->lfhp != NULL) {
        (void)__os_closehandle(env, dblp->lfhp);
        dblp->lfhp = NULL;
    }

    uint32_t flags = DB_OSO_SEQ | (create ? DB_OSO_CREATE : 0) |
            (f_isset(dblp->flags, DBLOG_DIRECT) ? DB_OSO_DIRECT : 0) |
            (f_isset(dblp->flags, DBLOG_DSYNC) ? DB_OSO_DSYNC : 0);

    /* Get the path of the new file and open it. */
    dblp->lfname = lp->lsn.file;
    if ((ret = __log_valid(dblp, dblp->lfname, 0, &dblp->lfhp, flags, &status, NULL)) != 0)
        __db_err(env, ret, "DB_ENV->log_newfh: %lu", (unsigned long)lp->lsn.file);
    else if (status != DB_LV_NORMAL && status != DB_LV_INCOMPLETE && status != DB_LV_OLD_READABLE)
        ret = DB_NOTFOUND;

    return ret;
}

/*
 *	Return the log name for a particular file, and optionally open it.
 */
int __log_name(DB_LOG *dblp, uint32_t filenumber, char **namep, DB_FH **fhpp, uint32_t flags)
{
    struct __env *env;
    LOG *lp;
    int mode, ret;
    char *oname;
    char old[sizeof(LFPREFIX) + 5 + 20], new[sizeof(LFPREFIX) + 10 + 20];

    env = dblp->env;
    lp = dblp->reginfo.primary;

    DB_ASSERT(env, !lp->db_log_inmemory);

    /*
     * !!!
     * The semantics of this routine are bizarre.
     *
     * The reason for all of this is that we need a place where we can
     * intercept requests for log files, and, if appropriate, check for
     * both the old-style and new-style log file names.  The trick is
     * that all callers of this routine that are opening the log file
     * read-only want to use an old-style file name if they can't find
     * a match using a new-style name.  The only down-side is that some
     * callers may check for the old-style when they really don't need
     * to, but that shouldn't mess up anything, and we only check for
     * the old-style name when we've already failed to find a new-style
     * one.
     *
     * Create a new-style file name, and if we're not going to open the
     * file, return regardless.
     */
    (void)snprintf(new, sizeof(new), LFNAME, filenumber);
    if ((ret = __db_appname(env, DB_APP_LOG, new, NULL, namep)) != 0 || fhpp == NULL)
        return ret;

    /* The application may have specified an absolute file mode. */
    if (lp->filemode == 0)
        mode = env->env_db_mode;
    else {
        flags_set(&flags, DB_OSO_ABSMODE);
        mode = lp->filemode;
    }

    /* Open the new-style file -- if we succeed, we're done. */
    dblp->lf_timestamp = lp->timestamp;
    ret = __os_open(env, *namep, 0, flags, mode, fhpp);
    if (ret == 0)
        return 0;

    /*
     * If the open failed for reason other than the file
     * not being there, complain loudly, the wrong user
     * probably started up the application.
     *
     * Transient, process-local resource limits (out of file descriptors)
     * are not corruption and must not panic the whole environment: return
     * the error so the caller can close handles and retry.  Panicking here
     * on EMFILE/ENFILE would take down every thread and process sharing
     * the environment for a condition local to this process and this
     * moment.
     */
    if (ret == EMFILE || ret == ENFILE) {
        __db_err(env, ret, DB_STR_A("5316", "%s: log file open ran out of file descriptors", "%s"),
                 *namep);
        return ret;
    }
    if (ret != ENOENT) {
        __db_err(env, ret, DB_STR_A("2520", "%s: log file unreadable", "%s"), *namep);
        return (__env_panic(env, ret));
    }

    /*
     * The open failed... if the DB_RDONLY flag isn't set, we're done,
     * the caller isn't interested in old-style files.
     */
    if (!flags_isset(flags, DB_OSO_RDONLY)) {
        __db_err(env, ret, DB_STR_A("2521", "%s: log file open failed", "%s"), *namep);
        return (__env_panic(env, ret));
    }

    /* Create an old-style file name. */
    (void)snprintf(old, sizeof(old), LFNAME_V1, filenumber);
    if ((ret = __db_appname(env, DB_APP_LOG, old, NULL, &oname)) != 0)
        goto err;

    /*
     * Open the old-style file -- if we succeed, we're done.  Free the
     * space allocated for the new-style name and return the old-style
     * name to the caller.
     */
    ret = __os_open(env, oname, 0, flags, mode, fhpp);
    if (ret == 0) {
        free(*namep);
        *namep = oname;
        return 0;
    }

    /*
     * Couldn't find either style of name -- return the new-style name
     * for the caller's error message.  If it's an old-style name that's
     * actually missing we're going to confuse the user with the error
     * message, but that implies that not only were we looking for an
     * old-style name, but we expected it to exist and we weren't just
     * looking for any log file.  That's not a likely error.
     */
err:
    free(oname);
    return ret;
}

/*
 *	Short-circuit way for replication clients to put records into the
 * log.  Replication clients' logs need to be laid out exactly as their masters'
 * are, so we let replication take responsibility for when the log gets
 * flushed, when log switches files, etc.  This is just a thin PUBLIC wrapper
 * for __log_putr with a slightly prettier interface.
 *
 * Note that the REP->mtx_clientdb should be held when this is called.
 * Note that we acquire the log region mutex while holding mtx_clientdb.
 */
int __log_rep_put(struct __env *env, struct db_lsn *lsnp, const struct db_dbt *rec, uint32_t flags)
{
    HDR hdr;
    int need_free, ret;

    DB_LOG *dblp = env->env_lg_handle;
    LOG *lp = dblp->reginfo.primary;

    LOG_SYSTEM_LOCK(env);
    memset(&hdr, 0, sizeof(HDR));
    struct db_dbt t = *rec;
    struct db_dbt *dbt = &t;
    need_free = 0;
    DB_CIPHER *db_cipher = env->env_crypto_handle;
    if (env_crypto_on(env))
        t.size += db_cipher->adj_size(rec->size);
    {
        size_t alloc_num = 1;
        size_t alloc_size = t.size;
        if (alloc_num == 0 || alloc_size == 0)
            alloc_num = alloc_size = 1;
        t.data = calloc(alloc_num, alloc_size);
        ret = 0;
        if (t.data == NULL) {
            ret = errno;
            __db_err(env, ret, "calloc: %zu * %zu", alloc_num, alloc_size);
        }
    }
    if (ret != 0)
        goto err;
    need_free = 1;
    memcpy(t.data, rec->data, rec->size);

    ret = __log_encrypt_record(env, dbt, &hdr, rec->size);
    if (ret != 0)
        goto err;

    DB_ASSERT(env, log_compare(lsnp, &lp->lsn) == 0);
    ret = __log_putr(dblp, lsnp, dbt, lp->lsn.offset - lp->len, &hdr);
err:
    /*
     * !!! Assume caller holds REP->mtx_clientdb to modify ready_lsn.
     */
    lp->ready_lsn = lp->lsn;

    if (flags_isset(flags, DB_LOG_CHKPNT))
        lp->stat.st_wc_bytes = lp->stat.st_wc_mbytes = 0;

    /* Increment count of records added to the log. */
    STAT(++lp->stat.st_record);
    LOG_SYSTEM_UNLOCK(env);
    if (need_free)
        free(t.data);
    return ret;
}

static int __log_encrypt_record(struct __env *env, struct db_dbt *dbt, HDR *hdr, uint32_t orig)
{
    DB_CIPHER *db_cipher;
    int ret;

    if (env_crypto_on(env)) {
        db_cipher = env->env_crypto_handle;
        hdr->size = HDR_CRYPTO_SZ;
        hdr->orig_size = orig;
        ret = db_cipher->encrypt(env, db_cipher->data, hdr->iv, dbt->data, dbt->size);
        if (ret != 0)
            return ret;
    } else {
        hdr->size = HDR_NORMAL_SZ;
    }
    return 0;
}
/*
 *	DB_ENV->log_put_record pre/post processing.
 */
int __log_put_record_pp(DB_ENV *dbenv, struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                        uint32_t rectype, uint32_t has_data, uint32_t size, DB_LOG_RECSPEC *spec,
                        ...)
{
    DB_THREAD_INFO *ip;
    va_list argp;
    int ret;

    struct __env *env = dbenv->env;

    if (!env_logging_on(env))
        return __env_not_config(env, "DB_ENV->log_put_record", DB_INIT_LOG);

    /* Validate arguments: check for allowed flags. */
    if ((ret = __db_fchk(env, "DB_ENV->log_put_record", flags,
                         DB_LOG_CHKPNT | DB_LOG_COMMIT | DB_FLUSH | DB_LOG_NOCOPY |
                             DB_LOG_WRNOSYNC)) != 0)
        return ret;

    /* DB_LOG_WRNOSYNC and DB_FLUSH are mutually exclusive. */
    if (flags_isset(flags, DB_LOG_WRNOSYNC) && flags_isset(flags, DB_FLUSH))
        return (__db_ferr(env, "DB_ENV->log_put_record", 1));

    /* Replication clients should never write log records. */
    if (IS_REP_CLIENT(env)) {
        __db_errx(env, DB_STR("2522", "DB_ENV->log_put is illegal on replication clients"));
        return EINVAL;
    }

    int enter_ret = env_enter(env, &ip);
    if (enter_ret != 0)
        return enter_ret;
    va_start(argp, spec);
    REPLICATION_WRAP(env,
                     (__log_put_record_int(env, dbp, txnp, ret_lsnp, flags, rectype, has_data, size,
                                           spec, argp)),
                     0, ret);
    va_end(argp);
    env_leave(env, ip);
    return ret;
}

int __log_put_record(struct __env *env, struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                     uint32_t rectype, uint32_t has_data, uint32_t size, DB_LOG_RECSPEC *spec, ...)
{
    va_list argp;

    va_start(argp, spec);
    int ret =
        __log_put_record_int(env, dbp, txnp, ret_lsnp, flags, rectype, has_data, size, spec, argp);
    va_end(argp);
    return ret;
}

static int __log_put_record_int(struct __env *env, struct db *dbp, DB_TXN *txnp, struct db_lsn *ret_lsnp, uint32_t flags,
                                uint32_t rectype, uint32_t has_data, uint32_t size,
                                DB_LOG_RECSPEC *spec, va_list argp)
{
    struct db_dbt *data, *dbt, *header, logrec;
    DB_LOG_RECSPEC *sp;
    struct db_lsn *lsnp, lsn, null_lsn, *pagelsn, *rlsnp;
    DB_TXNLOGREC *lr = NULL;
    LOG *lp;
    void *pghdrstart = NULL;
    uint32_t pghdrsize = 0, hdrsize = 0, op = 0, zero, uinttmp, txn_num;
    uint8_t *bp;
    int is_durable, have_op = 0, ret;
    void *hdrstart = NULL;


    /*
     * rlsnp will be stored into while holding the log system lock.
     * If this is a commit record then ret_lsnp will be the address of
     * the transaction detail visible_lsn field.  If not then this
     * may be the lsn of a page and we do not want to set it if
     * the log_put fails after writing the record (due to an I/O error).
     */
    if (flags_isset(flags, DB_LOG_COMMIT))
        rlsnp = ret_lsnp;
    else
        rlsnp = &lsn;
    unsigned int npad = 0;
    ret = 0;
    data = NULL;

    if (flags_isset(flags, DB_LOG_NOT_DURABLE) || (dbp != NULL && f_isset(dbp->flags, DB_AM_NOT_DURABLE))) {
        if (txnp == NULL)
            return 0;
        is_durable = 0;
    } else
        is_durable = 1;

    if (txnp == NULL) {
        txn_num = 0;
        lsnp = &null_lsn;
        null_lsn.file = null_lsn.offset = 0;
    } else {
        if (txn_kids_first(&txnp->kids) != NULL && (ret = __txn_activekids(env, rectype, txnp)) != 0)
            return ret;
        /*
         * We need to assign begin_lsn while holding region mutex.
         * That assignment is done inside the DbEnv->log_put call,
         * so pass in the appropriate memory location to be filled
         * in by the log_put code.
         */
        DB_SET_TXN_LSNP(txnp, &rlsnp, &lsnp);
        txn_num = txnp->txnid;
    }

    if (dbp != NULL) {
        DB_ASSERT(env, dbp->log_filename != NULL);
        if (dbp->log_filename->id == DB_LOGFILEID_INVALID && (ret = __dbreg_lazy_id(dbp)) != 0)
            return ret;
    }

    logrec.size = size;

    if (env_crypto_on(env)) {
        npad = env->env_crypto_handle->adj_size(logrec.size);
        logrec.size += npad;
    }

    if (is_durable || txnp == NULL) {
        ret = __os_malloc(env, logrec.size, &logrec.data);
        if (ret != 0)
            return ret;
    } else {
        ret = __os_malloc(env, logrec.size + sizeof(DB_TXNLOGREC), &lr);
        if (ret != 0)
            return ret;
#ifndef NDEBUG
        if ((ret = __os_malloc(env, logrec.size, &logrec.data)) != 0) {
            free(lr);
            return ret;
        }
#else
        logrec.data = lr->data;
#endif
    }
    if (npad > 0)
        memset((uint8_t *)logrec.data + logrec.size - npad, 0, npad);

    bp = logrec.data;

    LOGCOPY_32(env, bp, &rectype);
    bp += sizeof(rectype);

    LOGCOPY_32(env, bp, &txn_num);
    bp += sizeof(txn_num);

    LOGCOPY_FROMLSN(env, bp, lsnp);
    bp += sizeof(struct db_lsn);

    zero = 0;
    lp = env->env_lg_handle->reginfo.primary;
    for (sp = spec; sp->type != LOGREC_Done; sp++) {
        switch (sp->type) {
        case LOGREC_DB:
            /* This is not in the varargs. */
            uinttmp = (uint32_t)dbp->log_filename->id;
            LOGCOPY_32(env, bp, &uinttmp);
            bp += sizeof(uinttmp);
            break;

        case LOGREC_ARG:
        case LOGREC_TIME:
        case LOGREC_DBOP:
            uinttmp = va_arg(argp, uint32_t);
            LOGCOPY_32(env, bp, &uinttmp);
            bp += sizeof(uinttmp);
            break;
        case LOGREC_OP:
            op = va_arg(argp, uint32_t);
            have_op = 1;
            LOGCOPY_32(env, bp, &op);
            bp += sizeof(op);
            break;
        case LOGREC_DBT:
        case LOGREC_PGLIST:
        case LOGREC_LOCKS:
        case LOGREC_HDR:
        case LOGREC_DATA:
            dbt = va_arg(argp, struct db_dbt *);
            if (dbt == NULL) {
                LOGCOPY_32(env, bp, &zero);
                bp += sizeof(uint32_t);
            } else {
                LOGCOPY_32(env, bp, &dbt->size);
                bp += sizeof(dbt->size);
                /*
                 * A struct db_dbt may be non-NULL and still carry a NULL
                 * data pointer when its size is 0 -- a caller
                 * logging an empty record.  memcpy's arguments
                 * are declared non-null regardless of the
                 * length, so passing (NULL, 0) is undefined
                 * behaviour even though no bytes move, and UBSan
                 * reports it: "null pointer passed as argument
                 * 2, which is declared to never be null".
                 * Defect T5.
                 */
                if (dbt->size != 0)
                    memcpy(bp, dbt->data, dbt->size);
            }
            /* Process fields that need to be byte swapped. */
            if (dbp != NULL && f_isset(dbp->flags, DB_AM_SWAP)) {
                if (sp->type == LOGREC_HDR) {
                    hdrstart = bp;
                    hdrsize = dbt == NULL ? 0 : dbt->size;
                    if (has_data == 0 && hdrsize != 0) {
                        if (!have_op) {
                            ret = EINVAL;
                            goto err;
                        }
                        __db_recordswap(op, hdrsize, hdrstart, NULL, 0);
                        hdrstart = NULL;
                        hdrsize = 0;
                    }
                } else if (sp->type == LOGREC_DATA) {
                    if (hdrsize != 0) {
                        if (!have_op) {
                            ret = EINVAL;
                            goto err;
                        }
                        __db_recordswap(op, hdrsize, hdrstart, bp, 0);
                    }
                    hdrstart = NULL;
                    hdrsize = 0;
                    has_data = 0;
                }
            }
            if (dbt != NULL)
                bp += dbt->size;

            break;
        /*
         * Page header and data -- we assume that the header
         * is listed first and the data follows sometime later.
         * There should be only one header/data pair per record.
         */
        case LOGREC_PGDBT:
            header = va_arg(argp, struct db_dbt *);
            pghdrstart = NULL;
            pghdrsize = 0;
            if (header == NULL) {
                LOGCOPY_32(env, bp, &zero);
                bp += sizeof(uint32_t);
            } else {
                LOGCOPY_32(env, bp, &header->size);
                bp += sizeof(header->size);
                pghdrstart = bp;
                pghdrsize = header->size;
                if (pghdrsize != 0)
                    memcpy(bp, header->data, pghdrsize);
                if (has_data == 0 && pghdrsize != 0 && f_isset(dbp->flags, DB_AM_SWAP) &&
                    (ret = __db_pageswap(env, dbp, pghdrstart, pghdrsize, NULL, 0)) != 0)
                    goto err;
                bp += header->size;
            }
            break;

        case LOGREC_PGDDBT:
            data = va_arg(argp, struct db_dbt *);
            if (data == NULL) {
                zero = 0;
                LOGCOPY_32(env, bp, &zero);
                bp += sizeof(uint32_t);
            } else {
                if (pghdrsize == 0 && data->size != 0) {
                    ret = EINVAL;
                    goto err;
                }
                if (pghdrsize != 0 && f_isset(dbp->flags, DB_AM_SWAP) &&
                    (ret = __db_pageswap(env, dbp, pghdrstart, pghdrsize, data, 0)) != 0)
                    goto err;
                LOGCOPY_32(env, bp, &data->size);
                bp += sizeof(data->size);
                if (data->size != 0)
                    memcpy(bp, data->data, data->size);
                if (f_isset(dbp->flags, DB_AM_SWAP) && f_isset(data->flags, DB_DBT_APPMALLOC))
                    free(data->data);
                bp += data->size;
            }
            pghdrstart = NULL;
            pghdrsize = 0;
            break;
        case LOGREC_POINTER:
            pagelsn = va_arg(argp, struct db_lsn *);
            if (pagelsn != NULL) {
                if (txnp != NULL) {
                    if (log_compare(pagelsn, &lp->lsn) >= 0 &&
                        (ret = __log_check_page_lsn(env, dbp, pagelsn)) != 0)
                        goto err;
                }
                LOGCOPY_FROMLSN(env, bp, pagelsn);
            } else
                memset(bp, 0, sizeof(*pagelsn));
            bp += sizeof(*pagelsn);
            break;

        default:
            DB_ASSERT(env, sp->type != sp->type);
        }
    }

    DB_ASSERT(env, (uint32_t)(bp - (uint8_t *)logrec.data) <= logrec.size);

    if (is_durable || txnp == NULL) {
        if ((ret = __log_put(env, rlsnp, (struct db_dbt *)&logrec, flags | DB_LOG_NOCOPY)) == 0) {
            if (txnp != NULL)
                *lsnp = *rlsnp;
            *ret_lsnp = *rlsnp;
        }
    } else {
        ret = 0;
#ifndef NDEBUG
        /*
         * Set the debug bit if we are going to log non-durable
         * transactions so they will be ignored by recovery.
         */
        memcpy(lr->data, logrec.data, logrec.size);
        rectype |= DB_debug_FLAG;
        LOGCOPY_32(env, logrec.data, &rectype);

        if (!IS_REP_CLIENT(env) && !lp->db_log_inmemory)
            ret = __log_put(env, rlsnp, (struct db_dbt *)&logrec, flags | DB_LOG_NOCOPY);
#endif
        txn_logs_insert_head(txnp, lr);
        f_set(&((TXN_DETAIL *)txnp->td)->flags, TXN_DTL_INMEMORY);
        lsn_set_not_logged(ret_lsnp);
    }

#ifdef LOG_DIAGNOSTIC
    if (ret != 0)
        (void)__db_addrem_print(env, (struct db_dbt *)&logrec, ret_lsnp, DB_TXN_PRINT, NULL);
#endif

#ifndef NDEBUG
    free(logrec.data);
#else
    if (is_durable || txnp == NULL)
        free(logrec.data);
#endif
    return ret;

err:
#ifndef NDEBUG
    free(logrec.data);
    free(lr);
#else
    if (lr != NULL)
        free(lr);
    else
        free(logrec.data);
#endif
    return ret;
}
