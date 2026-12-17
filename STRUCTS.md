# Structure ownership and member names

[bjornaugestad/libdb · lts · 9283dc440a5b](https://github.com/bjornaugestad/libdb/tree/9283dc440a5b03092a49210a54c54885d31f6c00)
Revision `9283dc440a5b03092a49210a54c54885d31f6c00` · paths and one-based lines relative to the repository root.

## What to change first

A short name such as `flags` points to **61** different literal structure definitions in `src/`. Start where a field name obscures which object owns state. After the buffer flag work in the [ordered plan](DEPENDENCIES.md#ordered-modernization-plan), finish the internal `ENV` naming. Try a small private type, then review process handles separately from their shared regions. Keep a single spelling per field. A second name in a compatibility macro would make lexical searches incomplete.

- [Prefix candidates](#prefix-candidates) gives a proposed spelling and a collision count for each priority type.
- [Lists and queues](#lists-and-queues) separates the two representations and the region address conversions.
- [Definition ledger](#definition-ledger) lists all member names. [Queue declarations](#queue-declarations) covers generated types and the definitions that produce them.
- [DEPENDENCIES.md](DEPENDENCIES.md) maps private environment use and gives the order of changes. [MACROS.md](MACROS.md) counts callers.

## Population and method

Resolved the remote `refs/heads/lts` and checked the clean checkout against it. The hashes recorded in MANIFEST.md and TODO.md are earlier handover points. Read AGENTS.md, MANIFEST.md and TODO.md together. This is a source analysis, with no release-policy decision, build or test claim.

Count one definition per source location across all tracked **575 C files, 114 headers and one include fragment** (`src/lock/lock_alloc.incl`). Include file-local and nested structures, conditional alternatives, tests, examples, Tcl, RFC code and checked-in auto headers. Exclude forward declarations, uses of a tag, standalone unions, enums, documentation, strings, comments and system headers. A named union member of a struct counts once. Its nested structs have their own rows. A typedef alias adds no definition.

| Scope | Literal structs | No tag | Member names | Pointer queue uses | Offset queue uses |
|---|---|---|---|---|---|
| C translation units under `src/` | 33 | 8 | 125 | 1 | 5 |
| Internal headers | 181 | 32 | 1657 | 25 | 45 |
| Public header | 64 | 15 | 1060 | 0 | 0 |
| Record and message headers | 111 | 0 | 855 | 0 | 0 |
| examples | 26 | 16 | 119 | 2 | 0 |
| lang | 11 | 11 | 22 | 0 | 0 |
| rfc | 3 | 3 | 19 | 0 | 0 |
| test | 127 | 68 | 567 | 0 | 6 |
| util | 10 | 1 | 87 | 0 | 0 |
| **Total** | 566 | 154 | 4511 | 28 | 56 |

There are **566 literal bodies** (412 tagged, 154 untagged) and **84 more structure-producing macro uses**, or **650 definition sites**. Of these, `src/` accounts for 389 literal bodies and 76 queue declarations. The **24** macro bodies containing struct templates are indexed separately below. Counting their text again as concrete objects would duplicate their invocations. Header inclusion in multiple translation units does not multiply the totals.

For reproduction, start with `git ls-files '*.c' '*.h' '*.incl'`. Strip comments and literals while retaining newlines, set aside entire continued preprocessor directives, find `struct [tag] {` and match balanced braces, then scan for the queue generators separately. Cross-check declarations by file and position against libclang 18 in GNU C17 debug mode with the Makefile include paths and feature flags. All 269 library translation units parsed without error diagnostics. The independent lexical pass matched 545 literal definitions and all 84 queue invocations to AST definitions. The remaining 21 literal bodies were checked from source and marked **L**. Of the other 306 translation units, 99 emitted parser errors, including missing optional headers. Their inventory relies on source text wherever parsing was incomplete.

Members are direct names across alternatives, counted once per definition, including callback slots, arrays and multiple declarators. Conditional extras are appended where absent from the debug parse. The ledger describes names, never a physical layout. For example, `ipp_ctx` replaces the key instances in `src/dbinc/crypto.h:78`, and `align_off` only exists with DIAG_MVCC at `src/dbinc/mp.h:692`. The conditional `trace` in generated pointer queues is shown with the template. Old `.in` text is separate. A lexical check found 64 struct bodies in `src/dbinc/db.in`, 10 in `db_int.in`, 5 in `db_185.in` and 2 in `db_cxx.in`. These are outside the C inventory. The maintained headers are named in `Makefile:11-13`.

## Prefix candidates

The 389 literal definitions under `src/` contain 3,697 member names and 1,952 distinct spellings. **435 spellings occur in multiple definitions**. Repeated names include the record and message headers. The second column of counts below removes those headers to expose the collisions that remain in handwritten code.

| Member | All src definitions | Without dbinc_auto | Examples of different owners |
|---|---|---|---|
| `flags` | 61 | 54 | ENV, DB_ENV, DB, DBC, DB_FH, DB_MUTEX, BH, REP |
| `env` | 17 | 17 | DB, DBC, DB_ENV, DB_TXNMGR, REGINFO |
| `reginfo` | 5 | 5 | DB_LOG, DB_LOCKTAB, DB_MPOOL, DB_TXNMGR |
| `mutex` | 11 | 11 | DB_MPOOL, DB_TXNMGR, MPOOLFILE |
| `mtx_region` | 6 | 6 | LOG, REP, DB_TXNREGION |
| `gen` | 13 | 8 | BH, BH_SAMPLE, REP |
| `lsn` | 45 | 26 | PAGE, LOG, DB_LOGC |
| `links` | 16 | 16 | ENV, DB_TXN, TXN_DETAIL |
| `pgno` | 74 | 29 | BH, PAGE, DB_FH |
| `type` | 112 | 27 | PAGE, REGION, REGINFO |
| `txnp` | 83 | 1 | LOG_REC_HEADER and log argument structs |

**Keep good existing conventions.** `DB_BACKUP` uses `dbb_` for 7/7 fields at `src/dbinc/env.h:12`. `DB_THREAD_INFO` uses `dbth_` for 12/12 with diagnostics at `src/db_int.h:667`. `ENV` uses `env_` for 31/38. A prefix such as `st_` identifies a statistics family, while `mtx_` describes a lock and `get_` describes an operation. None identifies a unique owner.

**Finish ENV deliberately.** Proposed changes are `flags → env_flags`, `dbt_usercopy → env_dbt_usercopy`, `log_verify_wrap → env_log_verify_wrap`, `test_abort/check/copy → env_test_abort/check/copy` and `links → env_xa_links`. The last one is optional and separate. The comment at `src/dbinc/env.h:119` warns about the spelling. The queue macros take a field token, so all six uses in `src/xa/xa_map.c:36,40,41,86,96,102` must move with it. Do not touch the `TXN_DETAIL.links` use on line 68. Clear both direct flag bypasses at `src/db/db_iface.c:179` first. A common `private_flags` spelling would lose the owner again.

**Proposed namespaces, in review groups.** Each proposed prefix was checked against the direct field lists of all other literal structures. The proposed token is the prefix followed by the existing name, with an existing owner prefix kept only once. These are candidates for future changes. No field has been changed. A high collision count indicates search ambiguity. Preserve layout throughout. The count is how many names on this type also occur on a different `src/` literal type.

| Type | Definition | Prefix | Shared spellings / members | Example | Review group |
|---|---|---|---|---|---|
| `ENV` | `src/dbinc/env.h:48` | `env_` | 2/38 | `flags → env_flags` | handle |
| `DB_FH` | `src/dbinc/os.h:108` | `dbfh_` | 8/12 | `flags → dbfh_flags` | small first |
| `DB_MPREG` | `src/dbinc/mp.h:132` | `mpr_` | 2/4 | `q → mpr_q` | small first |
| `DB_ENTRY` | `src/dbinc/log.h:28` | `dbent_` | 1/2 | `dbp → dbent_dbp` | small first |
| `DB_MUTEXMGR` | `src/dbinc/mutex_int.h:88` | `mutmgr_` | 2/3 | `reginfo → mutmgr_reginfo` | small first |
| `DB_MPOOL` | `src/dbinc/mp.h:63` | `dbmp_` | 3/7 | `env → dbmp_env` | handle |
| `DB_LOG` | `src/dbinc/log.h:119` | `dblog_` | 3/10 | `flags → dblog_flags` | handle |
| `DB_LOCKTAB` | `src/dbinc/lock.h:368` | `lktab_` | 2/7 | `env → lktab_env` | handle |
| `DB_TXNMGR` | `src/dbinc/txn.h:168` | `txmgr_` | 3/5 | `env → txmgr_env` | handle |
| `DB_REP` | `src/dbinc/rep.h:774` | `dbrep_` | 28/78 | `flags → dbrep_flags` | handle |
| `REGINFO` | `src/dbinc/region.h:263` | `ri_` | 9/14 | `flags → ri_flags` | handle |
| `DB_MUTEX` | `src/dbinc/mutex_int.h:127` | `dbmut_` | 6/15 | `flags → dbmut_flags` | shared state |
| `DB_MUTEXREGION` | `src/dbinc/mutex_int.h:106` | `mutreg_` | 3/7 | `mtx_region → mutreg_mtx_region` | shared state |
| `BH` | `src/dbinc/mp.h:625` | `bh_` | 10/15 | `flags → bh_flags` | shared state |
| `BH_SAMPLE` | `src/dbinc/mp.h:795` | `bhs_` | 4/4 | `gen → bhs_gen` | local state |
| `DB_MPOOL_HASH` | `src/dbinc/mp.h:380` | `mphash_` | 1/9 | `flags → mphash_flags` | shared state |
| `MPOOL` | `src/dbinc/mp.h:168` | `mpool_` | 11/26 | `mtx_region → mpool_mtx_region` | shared state |
| `MPOOLFILE` | `src/dbinc/mp.h:481` | `mpfile_` | 15/42 | `flags → mpfile_flags` | shared state |
| `DB_LOCKREGION` | `src/dbinc/lock.h:193` | `lkreg_` | 8/25 | `mtx_region → lkreg_mtx_region` | shared state |
| `DB_LOCKOBJ` | `src/dbinc/lock.h:279` | `lkobj_` | 4/9 | `links → lkobj_links` | shared state |
| `DB_LOCKER` | `src/dbinc/lock.h:298` | `lkr_` | 8/21 | `flags → lkr_flags` | shared state |
| `DB_LOCKPART` | `src/dbinc/lock.h:347` | `lkpart_` | 0/6 | `mtx_part → lkpart_mtx_part` | shared state |
| `struct __db_lock` | `src/dbinc/lock.h:389` | `lkitem_` | 7/10 | `gen → lkitem_gen` | shared state |
| `TXN_DETAIL` | `src/dbinc/txn.h:77` | `txdetail_` | 19/28 | `flags → txdetail_flags` | shared state |
| `DB_TXNREGION` | `src/dbinc/txn.h:232` | `txreg_` | 6/19 | `flags → txreg_flags` | shared state |
| `LOG` | `src/dbinc/log.h:226` | `logreg_` | 7/50 | `mtx_region → logreg_mtx_region` | shared state |
| `REP` | `src/dbinc/rep.h:358` | `repreg_` | 40/96 | `flags → repreg_flags` | shared state |
| `REGION` | `src/dbinc/region.h:238` | `regdesc_` | 6/7 | `id → regdesc_id` | shared state |
| `REGENV` | `src/dbinc/region.h:160` | `regenv_` | 7/24 | `flags → regenv_flags` | shared state |
| `DB_CIPHER` | `src/dbinc/crypto.h:42` | `dbciph_` | 4/10 | `flags → dbciph_flags` | handle |
| `FNAME` | `src/dbinc/log.h:37` | `regfile_` | 6/13 | `flags → regfile_flags` | shared state |
| `REPMGR_CONNECTION` | `src/dbinc/repmgr.h:284` | `rmconn_` | 8/19 | `entries → rmconn_entries` | local state |
| `REPMGR_SITE` | `src/dbinc/repmgr.h:442` | `rmsite_` | 6/12 | `flags → rmsite_flags` | local state |
| `REPMGR_MESSAGE` | `src/dbinc/repmgr.h:255` | `rmmsg_` | 1/3 | `entries → rmmsg_entries` | local state |
| `DB_PARTITION` | `src/dbinc/partition.h:16` | `dbpart_` | 4/7 | `flags → dbpart_flags` | local state |
| `MEMP_PGW` | `src/dbinc/mp.h:910` | `pgwrite_` | 5/7 | `env → pgwrite_env` | local state |
| `MEMP_AIO_W` | `src/dbinc/mp.h:920` | `aiow_` | 4/6 | `ctx → aiow_ctx` | local state |

**Where to stop.** Retain public field spellings in `src/db.h` (including DB, DB_ENV, DBC, DB_TXN, DB_MPOOLFILE, DBT, DB_LSN and statistics). A rename alone breaks source clients and designated initializers even when offsets are identical. Preserve XA names, explicit queue mirror fields and page, upgrade, log and message layouts. In `src/dbinc_auto/`, repeated `type`, `txnp` and `prev_lsn` fields are part of the common log convention. Check reader/writer specifications and offsets before any dedicated record work. Keep short function-local records and test fixtures as they are unless a concrete collision justifies churn.

**Shared cursor prefix.** `__DBC_INTERNAL` at `src/db_int.h:759` contributes the same 12 leading members to DBC_INTERNAL, BTREE_CURSOR, HASH_CURSOR, HEAP_CURSOR, PART_CURSOR and QUEUE_CURSOR. These six definitions share a source contract. Different prefixes for those same fields would defeat it. Consider only method-specific trailing members in a later review. Keep `struct rec_state` (`src/dbinc/db_am.h:316`) readable through `rec.dbp`, `rec.dbc`, `rec.mpf` and `rec.args` and address the aliases first.

**Review the less visible uses.** Search field arguments, diagnostic printers, `offsetof`, `SSZ`, `SSZA`, initializers, callback assignments, Tcl, test mirrors and tooling. Examples include `offsetof(DB_MUTEX, flags)` at `src/mutex/mut_alloc.c:139,272`, `SSZA(BH, buf)` at `src/mp/mp_alloc.c:86` and `src/dbinc/mp.h:808`, conditional copy lengths at `src/mp/mp_mvcc.c:236-238,367-369` and `test/bench/bh_layout.c:26`. Preserve exact field order, widths, atomic qualification, alignment and tail arrays. The 138 distinct `__ADD` invocations in `src/env/env_sig.c:49-189` use sizes, including process handles. Count the actual size entries independently of the capacity expression. A matching signature alone cannot establish offset or semantic compatibility.

## Lists and queues

| Representation | Stored values and end condition | Verified operations |
|---|---|---|
| `queue.h` SLIST, STAILQ, LIST, TAILQ | Native pointers, NULL at the end. LIST and TAILQ back links address a pointer slot. A tail head stores the last next-slot address. | `src/dbinc/queue.h:251,317,412,477`. No SLIST declaration in this tree. |
| `shqueue.h` SH_LIST, SH_TAILQ | Signed relative `db_ssize_t` offsets. Zero can be valid. First/next use −1 as the end marker. The previous and last fields can refer to a next slot. Empty tail head is `{-1, 0}`. | `src/db.h:86`, `src/dbinc/shqueue.h:22-39,105-140,225-288`. The P forms skip end checks. |
| SH_CHAIN | Two relative links from an element, no separate head. Both −1 for a singleton. | `src/dbinc/shqueue.h:44-71`, `src/mp/mp_fget.c:118-119,822,1011`. |
| Region address conversion | `R_ADDR` and `R_OFFSET` use a region base for shared mappings, pointer conversion for private mode. `INVALID_ROFF` is 0. | `src/dbinc/region.h:150,298-304`. Do not substitute this for the relative link arithmetic. |

**Cases to follow by hand**

- The per-process `DB_MPOOL.dbmfq` holds `DB_MPOOLFILE.q` pointers (`src/dbinc/mp.h:76`, `src/db.h:610`, `src/mp/mp_region.c:44,526`). The shared `MPOOLFILE.q`, `BH.hq` and `BH.vc` use offsets (`src/dbinc/mp.h:511,683,691`). The same buffer has a bucket link and a separate version chain at `src/mp/mp_fget.c:309,319`.
- `DB_TXNMGR.txn_chain` holds `DB_TXN.links` pointers. In the **same** DB_TXN, `xa_links` contains signed offsets. Compare the paired removals at `src/xa/xa.c:199-200` and the head at `src/db_int.h:676`. `DB_TXNREGION.active_txn` instead contains shared TXN_DETAIL entries (`src/dbinc/txn.h:122,279`). Choose by the field and its operations, never the containing type alone.
- `DB_TXN.femfs` declares DB pointers at `src/db.h:872-875` despite the preceding MPOOLFILE comment. Follow `felink` in `src/txn/txn_util.c:495,523,558`. The 21 explicitly spelled queue-shaped structs in the literal ledger comprise 20 pointer forms and the one offset form `xa_links`. In particular `stqe_next` by itself cannot distinguish STAILQ and SH_TAILQ.
- `DB_LOCKER` has offset list and tail queue memberships at `src/dbinc/lock.h:316-325`. The lock object carries separate holder, waiter and reader queues at lines 285–287. Preserve membership tokens, lock order, cleanup and mapping independence. Do not introduce a common list wrapper.

## Definition ledger

Each table names the source file. The line is the `struct` keyword. **S** identifies a tag used by `__env_struct_sig`, **L** a lexical-only body, and **C** a body with a preprocessor condition inside it. An arrow identifies the declarator after a body. The naming column shows the most frequent first underscore-delimited stem when it occurs twice or more (first on ties). “Varied” includes unprefixed names. A dominant stem alone does not establish ownership. “Keep” is the default for this plan.

### Public header

#### `src/db.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 188 S | `DBT · struct __db_dbt` | 7 | varied | public | `data size ulen dlen doff app_data flags` |
| 222 SC | `DB_MUTEX_STAT · struct __db_mutex_stat` | 12 | `st_` all | public | `st_mutex_align st_mutex_tas_spins st_mutex_init st_mutex_cnt st_mutex_max st_mutex_free st_mutex_inuse st_mutex_inuse_max st_region_wait st_region_nowait st_regsize st_regmax` |
| 320 SC | `DB_LOCK_STAT · struct __db_lock_stat` | 49 | `st_` all | public | `st_id st_cur_maxid st_initlocks st_initlockers st_initobjects st_locks st_lockers st_objects st_maxlocks st_maxlockers st_maxobjects st_partitions st_tablesize st_nmodes st_nlockers st_nlocks st_maxnlocks st_maxhlocks st_locksteals st_maxlsteals st_maxnlockers st_nobjects st_maxnobjects st_maxhobjects st_objectsteals st_maxosteals st_nrequests st_nreleases st_nupgrade st_ndowngrade st_lock_wait st_lock_nowait st_ndeadlocks st_locktimeout st_nlocktimeouts st_txntimeout st_ntxntimeouts st_part_wait st_part_nowait st_part_max_wait st_part_max_nowait st_objs_wait st_objs_nowait st_lockers_wait st_lockers_nowait st_region_wait st_region_nowait st_hash_len st_regsize` |
| 374 S | `DB_LOCK_HSTAT · struct __db_lock_hstat` | 13 | `st_` all | public | `st_nrequests st_nreleases st_nupgrade st_ndowngrade st_nlocks st_maxnlocks st_nobjects st_maxnobjects st_lock_wait st_lock_nowait st_nlocktimeouts st_ntxntimeouts st_hash_len` |
| 390 S | `DB_LOCK_PSTAT · struct __db_lock_pstat` | 6 | `st_` all | public | `st_nlocks st_maxnlocks st_nobjects st_maxnobjects st_locksteals st_objectsteals` |
| 403 S | `DB_LOCK_ILOCK · struct __db_ilock` | 3 | varied | public | `pgno fileid type` |
| 418 S | `DB_LOCK · struct __db_lock_u` | 4 | varied | public | `off ndx gen mode` |
| 427 S | `DB_LOCKREQ · struct __db_lockreq` | 5 | varied | public | `op mode timeout obj lock` |
| 453 S | `DB_LSN · struct __db_lsn` | 2 | varied | public | `file offset` |
| 474 S | `DB_LOGC · struct __db_log_cursor` | 17 | `bp_` 4/17 | public | `env fhp lsn len prev dbt p_lsn p_version bp bp_size bp_rlen bp_lsn bp_maxrec close get version flags` |
| 506 SC | `DB_LOG_STAT · struct __db_log_stat` | 26 | `st_` all | public | `st_magic st_version st_mode st_lg_bsize st_lg_size st_wc_bytes st_wc_mbytes st_fileid_init st_nfileid st_maxnfileid st_record st_w_bytes st_w_mbytes st_wcount st_wcount_fill st_rcount st_scount st_region_wait st_region_nowait st_cur_file st_cur_offset st_disk_file st_disk_offset st_maxcommitperflush st_mincommitperflush st_regsize` |
| 567 S | `DB_LOG_RECSPEC · struct __log_rec_spec` | 4 | varied | public | `type offset name fmt` |
| 594 S | `DB_MPOOLFILE · struct __db_mpoolfile` | 40 | `get_` 9/40 | public | `fhp ref pinref q env mfp clear_len fileid ftype lsn_offset gbytes bytes pgcookie priority addr len config_flags close get get_clear_len get_fileid get_flags get_ftype get_last_pgno get_lsn_offset get_maxsize get_pgcookie get_priority open put set_clear_len set_fileid set_flags set_ftype set_lsn_offset set_maxsize set_pgcookie set_priority sync flags` |
| 610 | `anonymous → q` | 2 | `tqe_` all | queue mirror | `tqe_next tqe_prev` |
| 687 SC | `DB_MPOOL_STAT · struct __db_mpool_stat` | 44 | `st_` all | public | `st_gbytes st_bytes st_ncache st_max_ncache st_mmapsize st_maxopenfd st_maxwrite st_maxwrite_sleep st_pages st_map st_cache_hit st_cache_miss st_page_create st_page_in st_page_out st_ro_evict st_rw_evict st_page_trickle st_page_clean st_page_dirty st_hash_buckets st_hash_mutexes st_pagesize st_hash_searches st_hash_longest st_hash_examined st_hash_nowait st_hash_wait st_hash_max_nowait st_hash_max_wait st_region_nowait st_region_wait st_mvcc_frozen st_mvcc_thawed st_mvcc_freed st_alloc st_alloc_buckets st_alloc_max_buckets st_alloc_pages st_alloc_max_pages st_io_wait st_sync_interrupted st_regsize st_regmax` |
| 741 SC | `DB_MPOOL_FSTAT · struct __db_mpool_fstat` | 9 | `st_` 8/9 | public | `st_pagesize st_map st_cache_hit st_cache_miss st_page_create st_page_in st_page_out st_backup_spins file_name` |
| 780 S | `DB_TXN · struct __db_txn` | 35 | `set_` 5/35 | public | `mgrp parent thread_info txnid name locker td lock_timeout txn_list links xa_links kids events logs klinks my_cursors femfs token_buffer api_internal xml_internal cursors abort commit discard get_name get_priority id prepare set_commit_token set_name set_priority set_timeout set_txn_lsnp xa_thr_status flags` |
| 798 | `anonymous → links` | 2 | `tqe_` all | queue mirror | `tqe_next tqe_prev` |
| 810 | `anonymous → xa_links` | 2 | `stqe_` all | queue mirror | `stqe_next stqe_prev` |
| 820 S | `struct __kids → kids` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |
| 830 | `anonymous → events` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |
| 840 | `anonymous → logs` | 2 | `stqh_` all | queue mirror | `stqh_first stqh_last` |
| 850 | `anonymous → klinks` | 2 | `tqe_` all | queue mirror | `tqe_next tqe_prev` |
| 860 S | `struct __my_cursors → my_cursors` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |
| 872 S | `struct __femfs → femfs` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |
| 938 S | `DB_PREPLIST · struct __db_preplist` | 2 | varied | public | `txn gid` |
| 944 S | `DB_TXN_ACTIVE · struct __db_txn_active` | 12 | varied | public | `txnid parentid pid tid lsn read_lsn mvcc_ref priority status xa_status gid name` |
| 975 SC | `DB_TXN_STAT · struct __db_txn_stat` | 17 | `st_` all | public | `st_nrestores st_last_ckp st_time_ckp st_last_txnid st_inittxns st_maxtxns st_naborts st_nbegins st_ncommits st_nactive st_nsnapshot st_maxnactive st_maxnsnapshot st_region_wait st_region_nowait st_regsize st_txnarray` |
| 999 S | `DB_TXN_TOKEN · struct __db_txn_token` | 1 | single | public | `buf` |
| 1062 S | `DB_REPMGR_SITE · struct __db_repmgr_site` | 5 | varied | public | `eid host port status flags` |
| 1076 SC | `DB_REP_STAT · struct __db_rep_stat` | 62 | `st_` all | public | `st_startup_complete st_log_queued st_status st_next_lsn st_waiting_lsn st_max_perm_lsn st_next_pg st_waiting_pg st_dupmasters st_env_id st_env_priority st_bulk_fills st_bulk_overflows st_bulk_records st_bulk_transfers st_client_rerequests st_client_svc_req st_client_svc_miss st_gen st_egen st_lease_chk st_lease_chk_misses st_lease_chk_refresh st_lease_sends st_log_duplicated st_log_queued_max st_log_queued_total st_log_records st_log_requested st_master st_master_changes st_msgs_badgen st_msgs_processed st_msgs_recover st_msgs_send_failures st_msgs_sent st_newsites st_nsites st_nthrottles st_outdated st_pg_duplicated st_pg_records st_pg_requested st_txns_applied st_startsync_delayed st_elections st_elections_won st_election_cur_winner st_election_gen st_election_datagen st_election_lsn st_election_nsites st_election_nvotes st_election_priority st_election_status st_election_tiebreaker st_election_votes st_election_sec st_election_usec st_max_lease_sec st_max_lease_usec st_filefail_cleanups` |
| 1169 S | `DB_REPMGR_STAT · struct __db_repmgr_stat` | 7 | `st_` all | public | `st_perm_failed st_msgs_queued st_msgs_dropped st_connection_drop st_connect_fail st_elect_threads st_max_elect_threads` |
| 1181 S | `DB_REPMGR_CONN_ERR · struct __db_repmgr_conn_err` | 2 | varied | public | `eid error` |
| 1192 S | `DB_SEQ_RECORD · struct __db_seq_record` | 5 | `seq_` 4/5 | public | `seq_version flags seq_value seq_max seq_min` |
| 1203 S | `DB_SEQUENCE · struct __db_sequence` | 25 | `seq_` 8/25 | public | `seq_dbp mtx_seq seq_rp seq_record seq_cache_size seq_last_value seq_prev_value seq_key seq_data api_internal close get get_cachesize get_db get_flags get_key get_range initial_value open remove set_cachesize set_flags set_range stat stat_print` |
| 1236 S | `DB_SEQUENCE_STAT · struct __db_seq_stat` | 9 | `st_` all | public | `st_wait st_nowait st_current st_value st_last_value st_min st_max st_cache_size st_flags` |
| 1393 S | `DB / DBM · struct __db` | 162 | `get_` 43/162 | public | `pgsize priority db_append_recno db_feedback dup_compare app_private dbenv env type mpf mutex fname dname dirname open_flags fileid adj_fileid log_filename meta_p locker cur_locker cur_txn associate_locker handle_lock timestamp fid_gen my_rskey my_rkey my_rdata saved_open_fhp dblistlinks cq_parts join_queue s_secondaries s_links s_refcnt s_callback s_primary s_assoc_flags f_primaries felink s_foreign api_internal bt_internal h_internal heap_internal p_internal q_internal associate associate_foreign close compact cursor del err errx exists fd get get_append_recno get_assoc_flags get_bt_compare get_bt_compress get_bt_minkey get_bt_prefix get_byteswapped get_cachesize get_create_dir get_dbname get_dup_compare get_encrypt_flags get_env get_errcall get_errfile get_errpfx get_feedback get_flags get_h_compare get_h_ffactor get_h_hash get_h_nelem get_heapsize get_heap_regionsize get_lk_exclusive get_lorder get_mpf get_msgcall get_msgfile get_multiple get_open_flags get_pagesize get_partition_callback get_partition_dirs get_partition_keys get_priority get_q_extentsize get_re_delim get_re_len get_re_pad get_re_source get_transactional get_type join key_range open pget put remove rename set_append_recno set_bt_compare set_bt_compress set_bt_minkey set_bt_prefix set_cachesize set_create_dir set_dup_compare set_encrypt set_errcall set_errfile set_errpfx set_feedback set_flags set_h_compare set_h_ffactor set_h_hash set_h_nelem set_heapsize set_heap_regionsize set_lk_exclusive set_lorder set_msgcall set_msgfile set_pagesize set_paniccall set_partition set_partition_dirs set_priority set_q_extentsize set_re_delim set_re_len set_re_pad set_re_source sort_multiple stat stat_print sync truncate upgrade verify dump db_am_remove db_am_rename stored_get stored_close alt_close am_ok preserve_fid orig_flags flags orig_flags2 flags2` |
| 1470 | `anonymous → dblistlinks` | 2 | `tqe_` all | queue mirror | `tqe_next tqe_prev` |
| 1494 | `struct __cq_part → cq_parts` | 3 | varied | public | `mutex free_queue active_queue` |
| 1496 S | `struct __cq_fq → free_queue` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |
| 1500 S | `struct __cq_aq → active_queue` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |
| 1505 S | `struct __cq_jq → join_queue` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |
| 1519 | `anonymous → s_secondaries` | 1 | single | queue mirror | `lh_first` |
| 1535 | `anonymous → s_links` | 2 | `le_` all | queue mirror | `le_next le_prev` |
| 1562 | `anonymous → f_primaries` | 1 | single | queue mirror | `lh_first` |
| 1575 | `anonymous → felink` | 2 | `tqe_` all | queue mirror | `tqe_next tqe_prev` |
| 1966 S | `DB_HEAP_RID · struct __db_heap_rid` | 2 | varied | public | `pgno indx` |
| 1975 S | `DBC · struct __dbc` | 47 | `c_` 7/47 | public | `dbp dbenv env thread_info txn priority part links txn_cursors rskey rkey rdata my_rskey my_rkey my_rdata lref locker lock_dbt lock mylock dbtype internal close cmp count del dup get get_priority pget put set_priority c_close c_count c_del c_dup c_get c_pget c_put am_bulk am_close am_del am_destroy am_get am_put am_writelock flags` |
| 1998 | `anonymous → links` | 2 | `tqe_` all | queue mirror | `tqe_next tqe_prev` |
| 2010 | `anonymous → txn_cursors` | 2 | `tqe_` all | queue mirror | `tqe_next tqe_prev` |
| 2109 S | `DB_KEY_RANGE · struct __key_range` | 3 | varied | public | `less equal greater` |
| 2116 S | `DB_BTREE_STAT · struct __db_bt_stat` | 21 | `bt_` all | public | `bt_magic bt_version bt_metaflags bt_nkeys bt_ndata bt_pagecnt bt_pagesize bt_minkey bt_re_len bt_re_pad bt_levels bt_int_pg bt_leaf_pg bt_dup_pg bt_over_pg bt_empty_pg bt_free bt_int_pgfree bt_leaf_pgfree bt_dup_pgfree bt_over_pgfree` |
| 2140 S | `DB_COMPACT · struct __db_compact` | 10 | `compact_` all | public | `compact_fillpercent compact_timeout compact_pages compact_empty_buckets compact_pages_free compact_pages_examine compact_levels compact_deadlock compact_pages_truncated compact_truncate` |
| 2157 S | `DB_HASH_STAT · struct __db_h_stat` | 17 | `hash_` all | public | `hash_magic hash_version hash_metaflags hash_nkeys hash_ndata hash_pagecnt hash_pagesize hash_ffactor hash_buckets hash_free hash_bfree hash_bigpages hash_big_bfree hash_overflows hash_ovfl_free hash_dup hash_dup_free` |
| 2178 S | `DB_HEAP_STAT · struct __db_heap_stat` | 8 | `heap_` all | public | `heap_magic heap_version heap_metaflags heap_nrecs heap_pagecnt heap_pagesize heap_nregions heap_regionsize` |
| 2190 S | `DB_QUEUE_STAT · struct __db_qam_stat` | 13 | `qs_` all | public | `qs_magic qs_version qs_metaflags qs_nkeys qs_ndata qs_pagesize qs_extentsize qs_pages qs_re_len qs_re_pad qs_pgfree qs_first_recno qs_cur_recno` |
| 2247 S | `DB_ENV · struct __db_env` | 277 | `get_` 51/277 | public | `env mtx_db_env db_errcall db_errfile db_errpfx db_msgcall db_msgfile app_dispatch db_event_func db_feedback db_paniccall is_alive thread_id thread_id_string db_log_dir db_md_dir db_tmp_dir db_create_dir db_data_dir data_cnt data_next intermediate_dir_mode shm_key passwd passwd_len app_private api1_internal api2_internal verbose mutex_align mutex_cnt mutex_inc mutex_max mutex_tas_spins lk_conflicts lk_modes lk_detect lk_max lk_max_lockers lk_max_objects lk_init lk_init_lockers lk_init_objects lk_partitions lk_timeout locker_t_size object_t_size lg_bsize lg_fileid_init lg_filemode lg_regionmax lg_size lg_flags mp_gbytes mp_bytes mp_max_gbytes mp_max_bytes mp_mmapsize mp_maxopenfd mp_maxwrite mp_ncache mp_pagesize mp_tablesize mp_mtxcount mp_maxwrite_sleep tx_init tx_max tx_timestamp tx_timeout thr_init thr_max memory_max registry registry_off envreg_timeout flags add_data_dir backup cdsgroup_begin close dbbackup dbremove dbrename err errx failchk fileid_reset get_app_dispatch get_cache_max get_cachesize get_create_dir get_data_dirs get_data_len get_backup_callbacks get_backup_config get_encrypt_flags get_errcall get_errfile get_errpfx get_flags get_feedback get_home get_intermediate_dir_mode get_isalive get_lg_bsize get_lg_dir get_lg_filemode get_lg_max get_lg_regionmax get_lk_conflicts get_lk_detect get_lk_max_lockers get_lk_max_locks get_lk_max_objects get_lk_partitions get_lk_priority get_lk_tablesize get_memory_init get_memory_max get_metadata_dir get_mp_max_openfd get_mp_max_write get_mp_mmapsize get_mp_mtxcount get_mp_pagesize get_mp_tablesize get_msgcall get_msgfile get_open_flags get_shm_key get_thread_count get_thread_id_fn get_thread_id_string_fn get_timeout get_tmp_dir get_tx_max get_tx_timestamp get_verbose is_bigendian lock_detect lock_get lock_id lock_id_free lock_put lock_stat lock_stat_print lock_vec log_archive log_cursor log_file log_flush log_get_config log_printf log_put log_put_record log_read_record log_set_config log_stat log_stat_print log_verify lsn_reset memp_fcreate memp_register memp_stat memp_stat_print memp_sync memp_trickle mutex_alloc mutex_free mutex_get_align mutex_get_increment mutex_get_init mutex_get_max mutex_get_tas_spins mutex_lock mutex_set_align mutex_set_increment mutex_set_init mutex_set_max mutex_set_tas_spins mutex_stat mutex_stat_print mutex_unlock open remove rep_elect rep_flush rep_get_clockskew rep_get_config rep_get_limit rep_get_nsites rep_get_priority rep_get_request rep_get_timeout rep_process_message rep_set_clockskew rep_set_config rep_set_limit rep_set_nsites rep_set_priority rep_set_request rep_set_timeout rep_set_transport rep_start rep_stat rep_stat_print rep_sync repmgr_channel repmgr_get_ack_policy repmgr_local_site repmgr_msg_dispatch repmgr_set_ack_policy repmgr_site repmgr_site_by_eid repmgr_site_list repmgr_start repmgr_stat repmgr_stat_print set_app_dispatch set_cache_max set_cachesize set_create_dir set_data_dir set_data_len set_backup_callbacks set_backup_config set_encrypt set_errcall set_errfile set_errpfx set_event_notify set_feedback set_flags set_intermediate_dir_mode set_isalive set_lg_bsize set_lg_dir set_lg_filemode set_lg_max set_lg_regionmax set_lk_conflicts set_lk_detect set_lk_max_lockers set_lk_max_locks set_lk_max_objects set_lk_partitions set_lk_priority set_lk_tablesize set_memory_init set_memory_max set_metadata_dir set_mp_max_openfd set_mp_max_write set_mp_mmapsize set_mp_mtxcount set_mp_pagesize set_mp_tablesize set_msgcall set_msgfile set_paniccall set_shm_key set_thread_count set_thread_id set_tead_id_string set_timeout set_tmp_dir set_tx_max set_tx_timestamp set_verbose txn_applied stat_print txn_begin txn_checkpoint txn_recover txn_stat txn_stat_print prdbt` |
| 2617 S | `DB_DISTAB · struct __db_distab` | 4 | `int_` 2/4 | public | `int_dispatch int_size ext_dispatch ext_size` |
| 2627 S | `DB_LOG_VERIFY_CONFIG · struct __db_logvrfy_config` | 10 | `start_` 2/10 | public | `continue_after_fail verbose cachesize temp_envhome dbfile dbname start_lsn end_lsn start_time end_time` |
| 2636 S | `DB_CHANNEL · struct __db_channel` | 7 | `send_` 2/7 | public | `channel eid timeout close send_msg send_request set_timeout` |
| 2649 S | `DB_SITE · struct __db_site` | 11 | `get_` 3/11 | public | `env eid host port flags get_address get_config get_eid set_config remove close` |
| 2682 L | `datum` | 2 | varied | public | `dptr dsize` |
| 2687 L | `datum` | 2 | varied | public | `dptr dsize` |
| 2740 L | `ENTRY · struct entry` | 2 | varied | public | `key data` |

### Internal headers

#### `src/crypto/rijndael/rijndael-api-fst.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 76 | `keyInstance` | 6 | varied | keep | `direction keyLen keyMaterial Nr rk ek` |
| 86 | `cipherInstance` | 2 | varied | keep | `mode IV` |

#### `src/db_int.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 181 S | `FN · struct __fn` | 2 | varied | keep | `mask name` |
| 356 S | `DB_MSGBUF · struct __db_msgbuf` | 3 | varied | keep | `buf cur len` |
| 661 S | `PIN_LIST · struct __pin_list` | 2 | varied | keep | `b_ref region` |
| 667 SC | `DB_THREAD_INFO · struct __db_thread_info` | 12 | `dbth_` all | keep | `dbth_pid dbth_tid dbth_state dbth_links dbth_xatxn dbth_xa_status dbth_pincount dbth_pinmax dbth_pinlist dbth_pinarray dbth_locker dbth_check_off` |
| 708 S | `THREAD_INFO · struct __env_thread_info` | 5 | `thr_` all | keep | `thr_count thr_init thr_max thr_nbucket thr_hashoff` |
| 722 S | `FLAG_MAP · struct __flag_map` | 2 | varied | keep | `inflag outflag` |
| 777 S | `DBC_INTERNAL · struct __dbc_internal` | 12 | `stream_` 3/12 | cursor base | `opd pdbc page part root pgno indx stream_start_pgno stream_off stream_curr_pgno lock lock_mode` |
| 849 S | `DB_PGINFO · struct __dbpginfo` | 3 | varied | keep | `db_pagesize flags type` |

#### `src/dbinc/btree.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 61 | `BAM_RSNAP · struct __bam_rsnap` | 3 | varied | keep | `next lsn size` |
| 164 S | `EPG · struct __epg` | 5 | varied | keep | `page indx entries lock lock_mode` |
| 296 SC | `BTREE_CURSOR · struct __cursor` | 35 | `stream_` 3/35 | cursor base | `opd pdbc page part root pgno indx stream_start_pgno stream_off stream_curr_pgno lock lock_mode sp csp esp stack ovflsize recno order compressed key1 key2 data1 data2 del_key del_data prevKey prevData currentKey currentData compcursor compend prevcursor prev2cursor flags` |
| 477 SC | `BTREE · struct __btree` | 23 | `bt_` 13/23 | keep | `bt_meta bt_root revision bt_minkey bt_compare bt_prefix bt_compress bt_decompress compress_dup_compare re_pad re_delim re_len re_source bt_lpgno bt_llsn bt_rootpage bt_rsnap bt_rsnap_lsn bt_rsnap_free re_modified re_fp re_eof re_last` |

#### `src/dbinc/crypto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 42 S | `DB_CIPHER · struct __db_cipher` | 10 | varied | `dbciph_` | `adj_size close decrypt encrypt init mac_key data alg spare flags` |
| 68 | `CIPHER · struct __3 | varied | keep | `passwd passwd_len flags` |
| 77 C | `AES_CIPHER · struct __aes_cipher` | 4 | varied | keep | `decrypt_ki encrypt_ki flags ipp_ctx` |

#### `src/dbinc/db_am.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 62 S | `DB_FOREIGN_INFO · struct __db_foreign_info` | 4 | varied | keep | `dbp flags callback f_links` |
| 74 | `anonymous → f_links` | 2 | `le_` all | queue mirror | `le_next le_prev` |
| 316 | `struct rec_state` | 4 | varied | keep | `dbp dbc mpf args` |

#### `src/dbinc/db_dispatch.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 52 S | `DB_TXNHEAD · struct __db_txnhead` | 11 | `gen_` 2/11 | keep | `td thread_info maxid maxlsn ckplsn trunc_lsn generation gen_alloc gen_array nslots head` |
| 62 | `anonymous → gen_array` | 3 | `txn_` 2/3 | keep | `generation txn_min txn_max` |
| 72 S | `DB_TXNLIST · struct __db_txnlist` | 3 | varied | keep | `type links u` |
| 76 | `anonymous → t` | 3 | varied | keep | `txnid generation status` |
| 81 | `anonymous → l` | 3 | `stack_` 2/3 | keep | `stack_size stack_indx lsn_stack` |

#### `src/dbinc/db_join.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 21 S | `JOIN_CURSOR · struct __join_cursor` | 9 | `j_` 8/9 | keep | `j_exhausted j_curslist j_fdupcurs j_workcurs j_primary j_key j_rdata j_ncurs flags` |

#### `src/dbinc/db_page.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 73 | `DBMETA / DBMETA33 · struct _dbmeta33` | 16 | varied | format | `lsn pgno magic version pagesize encrypt_alg type metaflags unused1 free last_pgno nparts key_count record_count flags uid` |
| 99 | `BTMETA / BTMETA33 · struct _btmeta33` | 11 | `re_` 2/11 | format | `dbmeta unused1 minkey re_len re_pad root unused2 crypto_magic trash iv chksum` |
| 130 | `HMETA / HMETA33 · struct _hashmeta33` | 13 | varied | format | `dbmeta max_bucket high_mask low_mask ffactor nelem h_charkey spares unused crypto_magic trash iv chksum` |
| 163 | `HEAPMETA · struct _heapmeta` | 11 | varied | format | `dbmeta curregion nregions gbytes bytes region_size unused2 crypto_magic trash iv chksum` |
| 189 | `QMETA / QMETA33 · struct _qmeta33` | 12 | `re_` 2/12 | format | `dbmeta first_recno cur_recno re_len re_pad rec_page page_ext unused crypto_magic trash iv chksum` |
| 244 S | `PG_CHKSUM · struct __pg_chksum` | 2 | varied | format | `unused chksum` |
| 249 S | `PG_CRYPTO · struct __pg_crypto` | 3 | varied | format | `unused chksum iv` |
| 258 | `PAGE · struct _db_page` | 8 | varied | format | `lsn pgno prev_pgno next_pgno entries hf_offset level type` |
| 351 | `HEAPPG · struct _heappg` | 12 | `high_` 2/12 | format | `lsn pgno high_pgno high_indx free_indx entries hf_offset unused2 type unused3 chksum iv` |
| 370 S | `HEAPHDR · struct __heaphdr` | 3 | varied | format | `flags unused size` |
| 379 S | `HEAPSPLITHDR · struct __heaphdrsplt` | 5 | varied | format | `std_hdr tsize nextpg nextindx unused` |
| 466 | `QPAGE · struct _qpage` | 8 | varied | format | `lsn pgno unused0 unused1 type unused2 chksum iv` |
| 597 | `HKEYDATA · struct _hkeydata` | 2 | varied | format | `type data` |
| 643 | `HOFFPAGE · struct _hoffpage` | 4 | varied | format | `type unused pgno tlen` |
| 663 | `HOFFDUP · struct _hoffdup` | 3 | varied | format | `type unused pgno` |
| 703 | `BKEYDATA · struct _bkeydata` | 3 | varied | format | `len type data` |
| 726 | `BOVERFLOW · struct _boverflow` | 5 | varied | format | `unu2 pgno tlen` |
| 764 | `BINTERNAL · struct _binternal` | 6 | varied | format | `len type unused pgno nrecs data` |
| 790 | `RINTERNAL · struct _rinternal` | 2 | varied | format | `pgno nrecs` |
| 805 S | `db_pglist_t · struct __pglist` | 3 | varied | format | `pgno next_pgno lsn` |

#### `src/dbinc/db_upgrade.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 22 | `DBMETA31 · struct _dbmeta31` | 14 | varied | format | `lsn pgno magic version pagesize unused1 type unused2 free unused3 key_count record_count flags uid` |
| 40 | `BTMETA31 · struct _btmeta31` | 6 | `re_` 2/6 | format | `dbmeta maxkey minkey re_len re_pad root` |
| 57 | `HMETA31 · struct _hashmeta31` | 8 | varied | format | `dbmeta max_bucket high_mask low_mask ffactor nelem h_charkey spares` |
| 79 | `QMETA31 · struct _qmeta31` | 7 | `re_` 2/7 | format | `dbmeta start first_recno cur_recno re_len re_pad rec_page` |
| 94 | `QMETA32 · struct _qmeta32` | 7 | `re_` 2/7 | format | `dbmeta first_recno cur_recno re_len re_pad rec_page page_ext` |
| 111 | `DBMETA30 · struct _dbmeta30` | 11 | varied | format | `lsn pgno magic version pagesize unused1 type unused2 free flags uid` |
| 129 | `BTMETA30 · struct _btmeta30` | 6 | `re_` 2/6 | format | `dbmeta maxkey minkey re_len re_pad root` |
| 146 | `HMETA30 · struct _hashmeta30` | 8 | varied | format | `dbmeta max_bucket high_mask low_mask ffactor nelem h_charkey spares` |
| 171 | `QMETA30 · struct _qmeta30` | 7 | `re_` 2/7 | format | `dbmeta start first_recno cur_recno re_len re_pad rec_page` |
| 195 | `BTMETA2X · struct _btmeta2X` | 12 | `re_` 2/12 | format | `lsn pgno magic version pagesize maxkey minkey free flags re_len re_pad uid` |
| 219 | `HASHHDR · struct hashhdr` | 16 | varied | format | `lsn pgno magic version pagesize ovfl_point last_freed max_bucket high_mask low_mask ffactor nelem h_charkey flags spares uid` |

#### `src/dbinc/db_verify.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 51 S | `VRFY_DBINFO · struct __vrfy_dbinfo` | 24 | `last_` 2/24 | keep | `thread_info type subdbs txn pgdbp cdbp activepips pgset salvage_pages last_pgno meta_last_pgno pgs_remaining prev_pgno next_pgno leaf_type re_pad re_len rec_page page_ext first_recno last_recno nextents extents flags` |
| 140 S | `VRFY_PAGEINFO · struct __vrfy_pageinfo` | 22 | `bt_` 2/22 | keep | `type bt_level unused1 unused2 pgno prev_pgno next_pgno root free entries unused rec_cnt re_pad re_len bt_minkey h_ffactor h_nelem refcount olen flags links pi_refcount` |
| 192 S | `VRFY_CHILDINFO · struct __vrfy_childinfo` | 6 | varied | keep | `pgno type nrecs tlen refcnt links` |

#### `src/dbinc/env.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 12 S | `DB_BACKUP · struct __db_backup_handle` | 7 | `dbb_` all | keep | `dbb_open dbb_write dbb_close dbb_size dbb_read_count dbb_read_sleep dbb_flags` |
| 48 S | `ENV · struct __env` | 38 | `env_` 31/38 | `env_` | `env_dbenv env_mtx_env env_db_home env_open_flags env_db_mode env_pid_cache env_lockfhp env_lref env_recover_dtab env_dir_mode env_data_len env_thr_nbucket env_thr_hashtab env_mtx_dblist env_db_ref env_dblist env_fdlist env_mtx_mt env_mti env_mt env_crypto_handle env_lk_handle env_lg_handle env_mp_handle env_mutex_handle env_rep_handle env_tx_handle env_backup_handle env_xa_rmid env_xa_ref links dbt_usercopy log_verify_wrap env_reginfo test_abort test_check test_copy flags` |

#### `src/dbinc/globals.h`

| Line | Type or declarator | Count | Na--|---|---|---|
| 21 S | `DB_GLOBALS · struct __db_globals` | 32 | `gl_` 31/32 | keep | `envq gl_db_line gl_error_buf gl_uid_init gl_rand_next gl_fid_serial gl_db_errno gl_num_active_pids gl_size_active_pids gl_active_pids gl_saved_errstr gl_j_assert gl_j_close gl_j_dirfree gl_j_dirlist gl_j_exists gl_j_fsync gl_j_ftruncate gl_j_ioinfo gl_j_file_map gl_j_file_unmap gl_j_open gl_j_pread gl_j_pwrite gl_j_read gl_j_region_map gl_j_region_unmap gl_j_rename gl_j_seek gl_j_unlink gl_j_write gl_j_yield` |
| 24 S | `struct __envq → envq` | 2 | `tqh_` all | queue mirror | `tqh_first tqh_last` |

#### `src/dbinc/hash.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 52 | `HASH · struct hash_t` | 6 | `h_` 4/6 | keep | `meta_pgno revision h_ffactor h_nelem h_hash h_compare` |
| 63 | `HASH_CURSOR · struct cursor_t` | 25 | `stream_` 3/25 | cursor base | `opd pdbc page part root pgno indx stream_start_pgno stream_off stream_curr_pgno lock lock_mode hlock hdr split_buf bucket lbucket dup_off dup_len dup_tlen seek_size seek_found_page seek_found_indx order flags` |

#### `src/dbinc/heap.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 23 S | `HEAP · struct __heap` | 6 | varied | keep | `gbytes bytes region_size curregion maxpgno curpgindx` |
| 34 S | `HEAP_CURSOR · struct __heap_cursor` | 13 | `stream_` 3/13 | cursor base | `opd pdbc page part root pgno indx stream_start_pgno stream_off stream_curr_pgno lock lock_mode flags` |

#### `src/dbinc/hmac.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 22 | `SHA1_CTX` | 3 | varied | keep | `state count buffer` |

#### `src/dbinc/lock.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 136 | `struct __db_lockerstripe_fields` | 4 | varied | keep | `free_lockers lockers nlockers maxnlockers` |
| 142 S | `DB_LOCKERSTRIPE · struct __db_lockerstripe` | 5 | varied | keep | `free_lockers lockers nlockers maxnlockers pad` |
| 183 | `DB_LOCKERSTRIPE_SIZE_CHECK` | 1 | single | keep | `db_lockerstripe_is_one_cache_line` |
| 193 S | `DB_LOCKREGION · struct __db_lockregion` | 25 | `locker_` 5/25 | `lkreg_` | `mtx_region need_dd detect next_timeout mtx_dd mtx_locker_stripe dd_objs locker_mem_off locker_stripe lk_timeout tx_timeout locker_t_size object_t_size part_t_size conf_off obj_off part_off stat_off locker_off lock_id cur_maxid locker_shard nsireaders nmodes stat` |
| 269 S | `SH_DBT · struct __sh_dbt` | 2 | varied | keep | `size off` |
| 279 S | `DB_LOCKOBJ · struct __db_lockobj` | 9 | varied | `lkobj_` | `indx generation lockobj links dd_links waiters holders sireaders objdata` |
| 298 S | `DB_LOCKER · struct __db_locker` | 21 | `child_` 2/21 | `lkr_` | `id pid tid mtx_locker td_off dd_id nlocks nwrites priority nrequest master_locker parent_locker child_locker child_link links ulinks heldby lk_expire tx_expire lk_timeout flags` |
| 347 SC | `DB_LOCKPART · struct __db_lockpart` | 6 | `free_` 2/6 | `lkpart_` | `mtx_part free_locks free_objs lock_mem_off lockobj_mem_off part_stat` |
| 368 SC | `DB_LOCKTAB · struct __db_locktab` | 7 | `obj_` 2/7 | `lktab_` | `env reginfo conflicts part_array obj_stat obj_tab locker_tab` |
| 389 S | `struct __db_lock` | 10 | varied | `lkitem_` | `mtx_lock holder gen links locker_links refcount mode obj indx status` |

#### `src/dbinc/lock_order.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 172 | `DB_LO_HELD · struct __db_lo_held` | 6 | varied | keep | `env mutex alloc_id rank file line` |

#### `src/dbinc/log.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 28 S | `DB_ENTRY · struct __db_entry` | 2 | varied | `dbent_` | `dbp deleted` |
| 37 S | `FNAME · struct __fname` | 13 | varied | `regfile_` | `q pid id old_id s_type fname_off dname_off meta_pgno ufid create_txnid mutex txn_ref flags` |
| 119 S | `DB_LOG · struct __db_log` | 10 | varied | `dblog_` | `mtx_dbreg dbentry dbentrfp env reginfo flags` |
| 161 S | `HDR · struct __hdr` | 6 | varied | keep | `prev len chksum iv orig_size size` |
| 208 S | `LOGP · struct __log_persist` | 4 | varied | keep | `magic version log_size notused` |
| 226 SC | `LOG · struct __log` | 50 | `free_` 5/50 | `logreg_` | `mtx_region mtx_filelist persist fq fid_max free_fid_stack free_fids free_fids_alloced lsn f_lsn b_off w_off len active_lsn a_off mtx_flush in_flush s_lsn stat timestamp waiting_lsn verify_lsn prev_ckp max_wait_lsn max_perm_lsn max_lease_ts wait_ts rcvd_ts last_ts ready_lsn bulk_buf bulk_off bulk_len bulk_flags cached_ckp_lsn regionmax buffer_off buffer_size log_size log_nsize filemode db_log_autoremove db_log_inmemory ncommit t_lsn commits free_commits logfiles free_logfiles hoff_round` |
| 389 S | `struct __db_commit` | 4 | varied | keep | `mtx_txnwait lsn links flags` |
| 429 S | `struct __db_filestart` | 3 | varied | keep | `file b_off links` |
| 473 S | `LOG_REC_HEADER · struct __log_rec_hdr` | 3 | varied | keep | `type txnp prev_lsn` |

#### `src/dbinc/log_handoff_trace.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 78 L | `struct __db_hoff_stats` | 12 | `wait_` 2/12 | keep | `rounds wait_us block_us reacq_us nwait wait_over hold_us fsync_us woke baton nround round_over` |

#### `src/dbinc/log_verify.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 18 S | `DB_LOG_VRFY_INFO · struct __db_log_verify_info` | 30 | `ntxn_` 4/30 | keep | `dbenv txninfo ckps fileregs fnameuid dbregids pgtxn txnpg lsntime timelsn txnrngs txnaborts last_lsn ntxn_active ntxn_abort ntxn_commit ntxn_prep nckp target_dbid non_txnup_cnt unknown_logrec_cnt external_logrec_cnt lrtypes aborted_txnid aborted_txnlsn valid_lsn logtype_names lv_config ip flags` |
| 64 S | `VRFY_TXN_INFO · struct __txn_verify_info` | 16 | `nchild_` 3/16 | keep | `txnid ptxnid first_lsn last_lsn prep_lsn cur_lsn num_recycle filenum status nchild_active nchild_abort nchild_commit flags recycle_lsns fileups dbregid` |
| 101 S | `VRFY_FILEREG_INFO · struct __lv_filereg_info` | 4 | varied | keep | `regcnt dbregids fileid fname` |
| 114 S | `VRFY_FILELIFE · struct __lv_filelife` | 6 | varied | keep | `dbregid dbtype lifetime meta_pgno fileid lsn` |
| 124 S | `VRFY_CKP_INFO · struct __lv_ckp_info` | 3 | varied | keep | `timestamp lsn ckplsn` |
| 134 S | `VRFY_TIMESTAMP_INFO · struct __lv_timestamp_info` | 3 | varied | keep | `lsn timestamp logtype` |
| 149 S | `struct __lv_txnrange` | 5 | varied | keep | `txnid ptxnid begin end when_commit` |
| 173 S | `struct __add_recycle_params` | 6 | varied | keep | `min max ti2u ti2ui ti2ul recycle_lsn` |
| 181 S | `struct __ckp_verify_params` | 3 | varied | keep | `lsn ckp_lsn env` |

#### `src/dbinc/mp.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 63 S | `DB_MPOOL · struct __db_mpool` | 7 | varied | `dbmp_` | `mutex pg_inout dbregq dbmfq env reginfo aio_ctx` |
| 132 S | `DB_MPREG · struct __db_mpreg` | 4 | varied | `mpr_` | `q ftype pgin pgout` |
| 168 S | `MPOOL · struct __mpool` | 26 | `mp_` 4/26 | `mpool_` | `mtx_region mtx_resize lsn max_nreg gbytes bytes pagesize mp_mmapsize mp_maxopenfd mp_maxwrite mp_maxwrite_sleep nreg nbuckets regids ftab htab htab_buckets last_checked htab_mutexes pages wired_pages stat put_counter config_flags free_frozen alloc_frozen` |
| 380 SC | `DB_MPOOL_HASH · struct __db_mpool_hash` | 9 | `hash_` 6/9 | `mphash_` | `mtx_hash hash_bucket hash_page_dirty hash_io_wait hash_fr hash_frozen_freed old_reader flags` |
| 405 SC | `DB_MPOOL_FSTAT_INT · struct __db_mpool_fstat_int` | 8 | `st_` all | keep | `st_pagesize st_map st_cache_hit st_cache_miss st_page_create st_page_in st_page_out st_backup_spins` |
| 481 SC | `MPOOLFILE · struct __mpoolfile` | 42 | `free_` 4/42 | `mpfile_` | `mutex backup_in_progress pid tid writers mtx_write low_pgno high_pgno revision mpf_cnt neutral_cnt block_cnt last_pgno last_flushed_pgno orig_last_pgno maxpgno excl_lockout path_off q free_ref free_cnt free_size free_list deadfile bucket ftype priority file_written no_backing_file unlink_on_close multiversion stat lsn_off clear_len fileid_off pagesize pgcookie_len pgcookie_off flags fe_watermark fe_txnid fe_nlws` |
| 625 SC | `BH · struct __bh` | 15 | varied | `bh_` | `mtx_buf ref flags wired gen priority hq pgno mf_offset bucket region td_off vc buf align_off` |
| 710 S | `BH_FROZEN_PAGE · struct __bh_frozen_p` | 2 | varied | keep | `header spgno` |
| 721 S | `BH_FROZEN_ALLOC · struct __bh_frozen_a` | 1 | single | keep | `links` |
| 795 | `BH_SAMPLE · struct __bh_sample` | 4 | varied | `bhs_` | `bhp pgno mf_offset gen` |
| 910 | `MEMP_PGW · struct __memp_pgw` | 7 | varied | `pgwrite_` | `env dbmfp hp bhp mfp buf writers_inced` |
| 920 | `MEMP_AIO_W · struct __memp_aio_w` | 6 | varied | `aiow_` | `ctx bhp dbmfp opened io_ret done` |

#### `src/dbinc/mutex_int.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 88 S | `DB_MUTEXMGR · struct __db_mutexmgr` | 3 | varied | `mutmgr_` | `dbenv reginfo mutex_array` |
| 106 S | `DB_MUTEXREGION · struct __db_mutexregion` | 7 | `mutex_` 4/7 | `mutreg_` | `mutex_off_alloc mutex_off mutex_size thread_off mtx_region mutex_next stat` |
| 127 SC | `DB_MUTEX · struct __db_mutex_t` | 15 | `mutex_` 5/15 | `dbmut_` | `u tas sharecount wait pid tid mutex_next_link alloc_id mutex_set_wait mutex_set_nowait mutex_set_rd_wait mutex_set_rd_nowait hybrid_wait hybrid_wakeup flags` |
| 129 | `anonymous → m` | 2 | varied | keep | `mutex cond` |

#### `src/dbinc/os.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 108 SC | `DB_FH · struct __fh_t` | 12 | varied | `dbfh_` | `q mtx_fh ref fd name pgno pgsize offset seek_count read_count write_count flags` |

#### `src/dbinc/os_aio.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 46 | `DB_AIO_OP · struct __db_aio_op` | 7 | varied | keep | `op fhp pgno pagesize buf cookie done` |
| 60 | `DB_AIO_BACKEND · struct __db_aio_backend` | 5 | varied | keep | `name submit reap cancel destroy` |
| 144 | `DB_AIO_CONTEXT · struct __db_aio_context` | 5 | varied | keep | `backend priv depth inflight mtx_aio` |

#### `src/dbinc/partition.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 16 S | `DB_PARTITION · struct __db_partition` | 7 | varied | `dbpart_` | `nparts keys data dirs handles callback flags` |
| 31 S | `PART_CURSOR · struct __part_internal` | 14 | `stream_` 3/14 | cursor base | `opd pdbc page part root pgno indx stream_start_pgno stream_off stream_curr_pgno lock lock_mode part_id sub_cursor` |

#### `src/dbinc/qam.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 19 | `QAMDATA · struct _qamdata` | 2 | varied | keep | `flags data` |
| 31 S | `QUEUE_CURSOR · struct __qcursor` | 14 | `stream_` 3/14 | cursor base | `opd pdbc page part root pgno indx stream_start_pgno stream_off stream_curr_pgno lock lock_mode re struct __mpfarray` | 4 | varied | keep | `n_extent low_extent hi_extent mpfarray` |
| 47 S | `struct __qmpf → mpfarray` | 2 | varied | keep | `pinref mpf` |
| 56 S | `QUEUE · struct __queue` | 16 | `q_` 4/16 | keep | `q_meta q_root re_pad re_len rec_page page_ext array1 array2 pgcookie pginfo path name dir mode q_maxpage q_maxpage_valid` |
| 96 S | `QUEUE_FILELIST · struct __qam_filelist` | 2 | varied | keep | `mpf id` |

#### `src/dbinc/queue.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 212 L | `struct qm_trace` | 4 | varied | keep | `lastfile lastline prevfile prevline` |

#### `src/dbinc/region.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 153 S | `REGENV_REF · struct __db_reg_env_ref` | 3 | varied | keep | `size max segid` |
| 160 S | `REGENV · struct __db_reg_env` | 24 | `region_` 2/24 | `regenv_` | `magic panic majver minver patchver envid signature timestamp init_flags mtx_regenv refcnt region_cnt region_off lt_primary lg_primary tx_primary cipher_off thread_off rep_off flags op_timestamp rep_timestamp reg_panic unused` |
| 238 S | `REGION · struct __db_region` | 7 | varied | `regdesc_` | `size max segid id type primary alloc` |
| 259 S | `REGION_MEM · struct __db_region_mem_t` | 1 | single | keep | `next` |
| 263 S | `REGINFO · struct __db_reginfo_t` | 14 | varied | `ri_` | `env type id rp name fhp addr head primary max_alloc allocated mem mtx_alloc flags` |

#### `src/dbinc/rep.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 252 | `VOTE1_CONTENT` | 7 | varied | keep | `lsn nsites nvotes priority tiebreaker ctlflags data_gen` |
| 263 C | `struct rep_statistics` | 38 | `st_` all | keep | `st_startup_complete st_log_queued st_dupmasters st_bulk_fills st_bulk_overflows st_bulk_records st_bulk_transfers st_client_rerequests st_client_svc_req st_client_svc_miss st_lease_chk st_lease_chk_misses st_lease_chk_refresh st_lease_sends st_log_duplicated st_log_queued_max st_log_queued_total st_log_records st_log_requested st_master_changes st_msgs_badgen st_msgs_processed st_msgs_recover st_msgs_send_failures st_msgs_sent st_newsites st_nthrottles st_outdated st_pg_duplicated st_pg_records st_pg_requested st_txns_applied st_startsync_delayed st_elections st_elections_won st_election_sec st_election_usec st_filefail_cleanups` |
| 358 SC | `REP · struct __rep` | 96 | `mtx_` 7/96 | `repreg_` | `mtx_region mtx_clientdb mtx_ckp mtx_diag mtx_repstart diag_index diag_off lease_off tally_off v2tally_off eid master_id version egen spent_egen gen mgen asites nsites nvotes priority config_nsites elect_timeout full_elect_timeout chkpt_delay gbytes bytes request_gap max_gap apply_th arch_th elect_th msg_th handle_cnt op_cnt ckp_lsn max_prep_lsn mtx_event newmaster_event_gen notified_egen nfiles curfile originfo_off infolen originfolen infoversion first_lsn first_vers last_lsn last_pg_ts ready_pg waiting_pg max_wait_pg npages curinfo_off sites winner w_priority w_gen w_datagen w_lsn w_tiebreaker votes vote1 etime full_elect lease_timeout lease_duration clock_skew clock_base grant_expire gen_base_lsn master_envid waiters free_waiters mtx_repmgr siteinfo_off site_cnt site_max self_eid siteinfo_seq min_log_file listener perm_policy ack_timeout election_retry_wait connection_retry_wait heartbeat_frequency heartbeat_monitor_timeout stat mstat config elect_flags lockout_flags sync_state flags` |
| 569 | `struct rep_waitgoal` | 2 | varied | keep | `why u` |
| 577 S | `struct __rep_waite | keep | `mtx_repwait goal links flags` |
| 774 SC | `DB_REP · struct __db_rep` | 78 | `gmdb_` 3/78 | `dbrep_` | `eid gbytes bytes request_gap max_gap clock_skew clock_base config config_nsites elect_timeout full_elect_timeout chkpt_delay my_priority lease_timeout send rep_db lsn_db region bulk diagfile diag_off file_mpf file_dbp queue_dbc flags nthreads athreads non_rep_th aelect_threads init_policy perm_policy perm_lsn ack_timeout election_retry_wait connection_retry_wait heartbeat_frequency heartbeat_monitor_timeout selector messengers elect_threads preferred_elect_thr repstart_time mutex check_election gmdb_idle msg_avail ack_waiters read_pipe write_pipe sites site_cnt site_max self_eid siteinfo_seq connections retries input_queue listen_fd last_bcast repmgr_status new_connection takeover_pending gmdb_busy client_intent gmdb_dirty have_gmdb seen_repmsg active_gmdb_update limbo_resolution_needed membership_version member_version_gen limbo_failure limbo_victim durable_lsn gmdb restored_list restored_list_length msg_dispatch` |
| 870 | `anonymous → input_queue` | 2 | varied | keep | `size header` |
| 1052 | `REP_46_CONTROL` | 7 | varied | keep | `rep_version log_version lsn rectype gen msg_time flags` |
| 1066 | `REP_OLD_CONTROL` | 6 | varied | keep | `rep_version log_version lsn rectype gen flags` |
| 1080 S | `REP_LEASE_ENTRY · struct __rep_lease_entry` | 4 | varied | keep | `eid start_time end_time lease_lsn` |
| 1090 | `REP_OLD_VOTE_INFO` | 5 | varied | keep | `egen nsites nvotes priority tiebreaker` |
| 1099 | `REP_VTALLY` | 2 | varied | keep | `egen eid` |
| 1114 | `REP_THROTTLE` | 5 | varied | keep | `lsn data_dbt gbytes bytes type` |
| 1129 | `REP_BULK` | 7 | varied | keep | `addr offp len type lsn eid flagsp` |
| 1146 | `LSN_COLLECTION` | 3 | varied | keep | `nlsns nalloc array` |
| 1157 | `linfo_t` | 3 | varied | keep | `n reqs objs` |

#### `src/dbinc/repmgr.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 152 | `REPMGR_RUNNABLE · struct __repmgr_runnable` | 6 | varied | keep | `env thread_id run finished quit_requested args` |
| 195 | `REPMGR_RETRY · struct __repmgr_retry` | 3 | varied | keep | `entries eid time` |
| 209 | `REPMGR_IOVECS` | 4 | varied | keep | `offset count total_bytes vectors` |
| 236 | `REPMGR_FLAT` | 3 | varied | keep | `length ref_count data` |
| 242 | `QUEUED_OUTPUT · struct __queued_output` | 3 | varied | keep | `entries msg offset` |
| 255 | `REPMGR_MESSAGE · struct __repmgr_message` | 3 | varied | `rmmsg_` | `entries msg_hdr v` |
| 259 | `anonymous → repmsg` | 3 | varied | keep | `originating_eid control rec` |
| 263 | `anonymous → gmdb_msg` | 2 | varied | keep | `conn request` |
| 267 | `anonymous → appmsg` | 3 | varied | keep | `conn buf segments` |
| 284 | `REPMGR_CONNECTION · struct __repmgr_connection` | 19 | `msg_` 2/19 | `rmconn_` | `entries fd ref_count type version state reading_phase iovecs msg_type msg_hdr_buf input outbound_queue out_queue_length drained response_waiters responses aresp cur_resp eid` |
| 345 | `anonymous → repmgr_msg` | 2 | varied | keep | `cntrl rec` |
| 406 | `SITEADDR` | 2 | varied | keep | `host port` |
| 414 | `SITEINFO` | 3 | varied | keep | `addr config status` |
| 423 | `repmgr_netaddr_t` | 2 | varied | keep | `host port` |
| 442 | `REPMGR_SITE · struct __repmgr_site` | 12 | varied | `rmsite_` | `net_addr membership config max_ack ack_policy alignment last_rcvd_timestamp ref sub_conns connector state flags` |
| 464 | `anonymous → ref` | 2 | varied | keep | `conn retry` |
| 465 |conn` | 2 | varied | keep | `in out` |
| 510 | `REPMGR_RESPONSE · struct __repmgr_response` | 3 | varied | keep | `dbt ret flags` |
| 528 | `CHANNEL · struct __channel` | 7 | varied | keep | `db_channel env c msg responded meta response` |
| 537 | `anonymous → conns` | 3 | varied | keep | `mutex array cnt` |
| 660 | `DB_REPMGR_V1_HANDSHAKE` | 3 | varied | keep | `version port priority` |

#### `src/dbinc/tcl_db.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 48 | `DBTCL_EVENT_INFO · struct dbtcl_event_info` | 10 | `conn_` 2/10 | keep | `events panic_error newmaster_eid added_eid removed_eid attached_process connected_eid conn_broken_info conn_failed_try_info sync_point` |
| 89 | `DBTCL_INFO · struct dbtcl_info` | 24 | `i_` 18/24 | keep | `entries i_interp i_name i_type un und und2 i_lockobj i_err i_errpfx i_msg i_compare i_dupcompare i_foreign_call i_hashproc i_isalive i_part_callback i_rep_send i_second_call i_rep_eid i_parent i_otherid hrdbp hsdbp` |
| 174 | `DBTCL_GLOBAL · struct dbtcl_global` | 1 | single | keep | `g_infohead` |

#### `src/dbinc/txn.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 52 SC | `DB_TXN_STAT_INT · struct __db_txn_stat_int` | 16 | `st_` all | keep | `st_nrestores st_last_ckp st_time_ckp st_last_txnid st_inittxns st_maxtxns st_naborts st_nbegins st_ncommits st_nactive st_nsnapshot st_maxnactive st_maxnsnapshot st_region_wait st_region_nowait st_regsize` |
| 77 S | `TXN_DETAIL · struct __txn_detail` | 28 | `nlog_` 2/28 | `txdetail_` | `txnid pid tid last_lsn begin_lsn parent name nlog_dbs nlog_slots log_dbs read_lsn visible_lsn mvcc_mtx mvcc_ref si_ref priority kids klinks status flags links xa_ref xa_br_status gid bqual gtrid format slots` |
| 168 S | `DB_TXNMGR · struct __db_txnmgr` | 5 | varied | `txmgr_` | `mutex txn_chain n_discards env reginfo` |
| 232 S | `DB_TXNREGION · struct __db_txnregion` | 19 | `free_` 4/19 | `txreg_` | `mtx_region inittxns curtxns maxtxns last_txnid cur_maxid mtx_ckp last_ckp time_ckp stat n_bulk_txn n_hotbackup flags free_mvcc_mtx free_mvcc_n free_mvcc_max active_txn mvcc_txn free_txn` |
| 309 S | `DB_COMMIT_INFO · struct __db_commit_info` | 4 | varied | keep | `version gen envid lsn` |
| 320 S | `DB_TXNLOGREC · struct __txn_logrec` | 2 | varied | keep | `links data` |

#### `src/dbinc/xa.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 27 | `XID · struct xid_t` | 4 | varied | XA | `formatID gtrid_length bqual_length data` |
| 52 | `struct xa_switch_t` | 13 | `xa_` 10/13 | XA | `name flags version xa_open_entry xa_close_entry xa_start_entry xa_end_entry xa_rollback_entry xa_prepare_entry xa_commit_entry xa_recover_entry xa_forget_entry xa_complete_entry` |

### C translation units

#### `src/btree/bt_compress.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 107 | `BTREE_COMPRESS_STREAM · struct __bam_compress_stream` | 5 | varied | keep | `next kptr dptr key data` |

#### `src/btree/bt_curadj.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 138 | `struct __bam_ca_di_args` | 2 | varied | keep | `adjust my_txn` |
| 250 | `struct __bam_ca_dup_args` | 4 | varied | keep | `tpgno first ti my_txn` |
| 433 | `struct __bam_ca_split_args` | 4 | varied | keep | `lpgno rpgno cleft my_txn` |

#### `src/db/db_sort_multiple.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 92 | `struackbuf` | 4 | varied | keep | `kstart kend dstart dend` |

#### `src/db/partition.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 30 | `struct key_sort` | 3 | varied | keep | `dbp key compare` |

#### `src/env/env_alloc.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 36 C | `ALLOC_LAYOUT · struct __alloc_layout` | 8 | varied | keep | `addrq sizeq pow2_size success failure freed longest unused` |
| 73 | `ALLOC_ELEMENT · struct __alloc_element` | 4 | varied | keep | `addrq sizeq len ulen` |

#### `src/env/env_config.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 46 | `CFG_DESC · struct __db_config_desc` | 3 | varied | keep | `name type func` |

#### `src/env/env_failchk.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 332 | `struct __db_threadid` | 2 | varied | keep | `pid tid` |

#### `src/hash/hash.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 1814 | `struct __hamc_update_setorder_args` | 5 | `was_` 2/5 | keep | `was_mod was_add len order my_txn` |
| 1989 | `struct __ham_get_clist_args` | 3 | varied | keep | `nalloc nused listp` |

#### `src/hash/hash_dup.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 767 | `struct __hamc_chgpg_args` | 3 | `new_` 2/3 | keep | `new_pgno new_index my_txn` |

#### `src/hash/hash_page.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 2698 | `struct __hamc_delpg_setorder_args` | 4 | varied | keep | `new_pgno order op my_txn` |

#### `src/lock/lock_deadlock.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 36 | `locker_info` | 11 | `last_` 4/11 | keep | `valid self_wait in_abort count id last_lock last_obj last_ndx last_locker_id pgno priority` |

#### `src/mp/mp_sync.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 22 | `BH_TRACK` | 3 | `track_` all | keep | `track_hp track_off track_pgno` |

#### `src/mutex/mut_stat.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 544 L | `anonymous → __rp_tab` | 4 | varied | keep | `file line acq wait` |

#### `src/mutex/test_mutex.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 54 | `TM` | 3 | varied | keep | `mutex id wakeme` |

#### `src/os/os_aio_pool.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 44 | `AIO_WORK · struct __aio_work` | 5 | varied | keep | `env op result owner next` |
| 53 | `AIO_POOL_STATE · struct __aio_pool_state` | 5 | `cmp_` 2/5 | keep | `done_cv cmp_head cmp_tail ctx reg_next` |

#### `src/os/os_aio_posix.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 46 | `AIO_POSIX_OP · struct __aio_posix_op` | 6 | varied | keep | `cb cookie done len op active` |
| 55 | `AIO_POSIX_STATE · struct __aio_posix_state` | 2 | varied | keep | `ops depth` |

#### `src/os/os_aio_uring.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 34 L | `AIO_URING_STATE · struct __aio_uring_state` | 1 | single | keep | `ring` |
| 39 L | `AIO_URING_OP · struct __aio_uring_op` | 4 | varied | keep | `cookie done len op` |

#### `src/rep/rep_backup.c`

| Line | Type or declarator | Count | Naming | Plan --|
| 29 | `FILE_LIST_CTX` | 5 | varied | keep | `buf size fillptr count version` |

#### `src/repmgr/repmgr_method.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 17 | `struct response_wait` | 2 | varied | keep | `conn index` |

#### `src/repmgr/repmgr_net.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 46 | `struct sending_msg` | 2 | varied | keep | `iovecs fmsg` |
| 59 | `struct repmgr_permanence` | 5 | varied | keep | `lsn threshold quorum policy is_durable` |

#### `src/repmgr/repmgr_posix.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 21 | `struct io_info` | 3 | varied | keep | `reads writes maxfd` |

#### `src/txn/txn_util.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 19 | `TXN_EVENT · struct __txn_event` | 3 | varied | keep | `op links u` |
| 23 | `anonymous → c` | 1 | single | keep | `dbp` |
| 27 | `anonymous → r` | 3 | varied | keep | `name fileid inmem` |
| 33 | `anonymous → t` | 3 | varied | keep | `lock locker dbp` |

### Record and message headers

#### `src/dbinc_auto/btree_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 7 | `__bam_split_args · struct ___bam_split_args` | 18 | varied | record | `type txnp prev_lsn fileid opflags left llsn right rlsn indx npgno nlsn ppgno plsn pindx pg pentry rentry` |
| 53 | `__bam_split_48_args · struct ___bam_split_48_args` | 18 | varied | record | `type txnp prev_lsn fileid left llsn right rlsn indx npgno nlsn ppgno plsn pindx pg pentry rentry opflags` |
| 83 | `__bam_split_42_args · struct ___bam_split_42_args` | 14 | varied | record | `type txnp prev_lsn fileid left llsn right rlsn indx npgno nlsn root_pgno pg opflags` |
| 109 | `__bam_rsplit_args · struct ___bam_rsplit_args` | 10 | varied | record | `type txnp prev_lsn fileid pgno pgdbt root_pgno nrec rootent rootlsn` |
| 143 | `__bam_adj_args · struct ___bam_adj_args` | 9 | varied | record | `type txnp prev_lsn fileid pgno lsn indx indx_copy is_insert` |
| 174 | `__bam_cadjust_args · struct ___bam_cadjust_args` | 9 | varied | record | `type txnp prev_lsn fileid pgno lsn indx adjust opflags` |
| 206 | `__bam_cdel_args · struct ___bam_cdel_args` | 7 | varied | record | `type txnp prev_lsn fileid pgno lsn indx` |
| 234 | `__bam_repl_args · struct ___bam_repl_args` | 12 | varied | record | `type txnp prev_lsn fileid pgno lsn indx isdeleted orig repl prefix suffix` |
| 269 | `__bam_irep_args · struct ___bam_irep_args` | 11 | varied | record | `type txnp prev_lsn fileid pgno lsn indx ptype hdr data old` |
| 303 | `__bam_root_args · struct ___bam_root_args` | 7 | `meta_` 2/7 | record | `type txnp prev_lsn fileid meta_pgno root_pgno meta_lsn` |
| 331 | `__bam_curadj_args · struct ___bam_curadj_args` | 11 | `from_` 2/11 | record | `type txnp prev_lsn fileid mode from_pgno to_pgno left_pgno first_indx from_indx to_indx` |
| 367 | `__bam_rcuradj_args · struct ___bam_rcuradj_args` | 8 | varied | record | `type txnp prev_lsn fileid mode root recno order` |
| 398 | `__bam_relink_43_args · struct ___bam_relink_43_args` | 10 | `lsn_` 2/10 | record | `type txnp prev_lsn fileid pgno lsn prev lsn_prev next lsn_next` |
| 420 | `__bam_merge_44_args · struct ___bam_merge_44_args` | 11 | varied | record | `type txnp prev_lsn fileid pgno lsn npgno nlsn hdr data ind` |

#### `src/dbinc_auto/crdel_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 7 | `__crdel_metasub_args · struct ___crdel_metasub_args` | 7 | varied | record | `type txnp prev_lsn fileid pgno page lsn` |
| 36 | `__crdel_inmem_create_args · struct ___crdel_inmem_create_args` | 7 | varied | record | `type txnp prev_lsn fileid name fid pgsize` |
| 65 | `__crdel_inmem_rename_args · struct ___crdel_inmem_rename_args` | 6 | varied | record | `type txnp prev_lsn oldname newname fid` |
| 91 | `__crdel_inmem_remove_args · struct ___crdel_inmem_remove_args` | 5 | variname fid` |

#### `src/dbinc_auto/db_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 7 | `__db_addrem_args · struct ___db_addrem_args` | 11 | varied | record | `type txnp prev_lsn opcode fileid pgno indx nbytes hdr dbt pagelsn` |
| 42 | `__db_addrem_42_args · struct ___db_addrem_42_args` | 11 | varied | record | `type txnp prev_lsn opcode fileid pgno indx nbytes hdr dbt pagelsn` |
| 65 | `__db_big_args · struct ___db_big_args` | 12 | `prev_` 2/12 | record | `type txnp prev_lsn opcode fileid pgno prev_pgno next_pgno dbt pagelsn prevlsn nextlsn` |
| 101 | `__db_big_42_args · struct ___db_big_42_args` | 12 | `prev_` 2/12 | record | `type txnp prev_lsn opcode fileid pgno prev_pgno next_pgno dbt pagelsn prevlsn nextlsn` |
| 125 | `__db_ovref_args · struct ___db_ovref_args` | 7 | varied | record | `type txnp prev_lsn fileid pgno adjust lsn` |
| 153 | `__db_relink_42_args · struct ___db_relink_42_args` | 11 | `lsn_` 2/11 | record | `type txnp prev_lsn opcode fileid pgno lsn prev lsn_prev next lsn_next` |
| 176 | `__db_debug_args · struct ___db_debug_args` | 8 | varied | record | `type txnp prev_lsn op fileid key data arg_flags` |
| 206 | `__db_noop_args · struct ___db_noop_args` | 6 | varied | record | `type txnp prev_lsn fileid pgno prevlsn` |
| 232 | `__db_pg_alloc_42_args · struct ___db_pg_alloc_42_args` | 10 | `meta_` 2/10 | record | `type txnp prev_lsn fileid meta_lsn meta_pgno page_lsn pgno ptype next` |
| 254 | `__db_pg_alloc_args · struct ___db_pg_alloc_args` | 11 | `meta_` 2/11 | record | `type txnp prev_lsn fileid meta_lsn meta_pgno page_lsn pgno ptype next last_pgno` |
| 290 | `__db_pg_free_42_args · struct ___db_pg_free_42_args` | 9 | `meta_` 2/9 | record | `type txnp prev_lsn fileid pgno meta_lsn meta_pgno header next` |
| 311 | `__db_pg_free_args · struct ___db_pg_free_args` | 10 | `meta_` 2/10 | record | `type txnp prev_lsn fileid pgno meta_lsn meta_pgno header next last_pgno` |
| 345 | `__db_cksum_args · struct ___db_cksum_args` | 3 | varied | record | `type txnp prev_lsn` |
| 366 | `__db_pg_freedata_42_args · struct ___db_pg_freedata_42_args` | 10 | `meta_` 2/10 | record | `type txnp prev_lsn fileid pgno meta_lsn meta_pgno header next data` |
| 388 | `__db_pg_freedata_args · struct ___db_pg_freedata_args` | 11 | `meta_` 2/11 | record | `type txnp prev_lsn fileid pgno meta_lsn meta_pgno header next last_pgno data` |
| 424 | `__db_pg_init_args · struct ___db_pg_init_args` | 7 | varied | record | `type txnp prev_lsn fileid pgno header data` |
| 453 | `__db_pg_sort_44_args · struct ___db_pg_sort_44_args` | 10 | `last_` 3/10 | record | `type txnp prev_lsn fileid meta meta_lsn last_free last_lsn last_pgno list` |
| 475 | `__db_pg_trunc_args · struct ___db_pg_trunc_args` | 11 | `last_` 3/11 | record | `type txnp prev_lsn fileid meta meta_lsn last_free last_lsn next_free last_pgno list` |
| 511 | `__db_realloc_args · struct ___db_realloc_args` | 9 | `prev_` 2/9 | record | `type txnp prev_lsn fileid prev_pgno page_lsn next_free ptype list` |
| 543 | `__db_relink_args · struct ___db_relink_args` | 10 | `prev_` 2/10 | record | `type txnp prev_lsn fileid pgno new_pgno prev_pgno lsn_prev next_pgno lsn_next` |
| 577 | `__db_merge_args · struct ___db_merge_args` | 11 | varied | record | `type txnp prev_lsn fileid pgno lsn npgno nlsn hdr data pg_copy` |
| 611 | `__db_pgno_args · struct ___db_pgno_args` | 9 | varied | record | `type txnp prev_lsn fileid pgno lsn indx opgno npgno` |

#### `src/dbinc_auto/dbreg_auto.h`

| Line | Type or declarator | Coun--|---|---|---|---|---|
| 7 | `__dbreg_register_args · struct ___dbreg_register_args` | 10 | varied | record | `type txnp prev_lsn opcode name uid fileid ftype meta_pgno id` |

#### `src/dbinc_auto/fileops_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 7 | `__fop_create_42_args · struct ___fop_create_42_args` | 6 | varied | record | `type txnp prev_lsn name appname mode` |
| 24 | `__fop_create_args · struct ___fop_create_args` | 7 | varied | record | `type txnp prev_lsn name dirname appname mode` |
| 53 | `__fop_remove_args · struct ___fop_remove_args` | 6 | varied | record | `type txnp prev_lsn name fid appname` |
| 79 | `__fop_write_42_args · struct ___fop_write_42_args` | 10 | varied | record | `type txnp prev_lsn name appname pgsize pageno offset page flag` |
| 100 | `__fop_write_args · struct ___fop_write_args` | 11 | varied | record | `type txnp prev_lsn name dirname appname pgsize pageno offset page flag` |
| 136 | `__fop_rename_42_args · struct ___fop_rename_42_args` | 7 | varied | record | `type txnp prev_lsn oldname newname fileid appname` |
| 162 | `__fop_rename_args · struct ___fop_rename_args` | 8 | varied | record | `type txnp prev_lsn oldname newname dirname fileid appname` |
| 210 | `__fop_file_remove_args · struct ___fop_file_remove_args` | 8 | varied | record | `type txnp prev_lsn real_fid tmp_fid name appname child` |

#### `src/dbinc_auto/hash_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 8 | `__ham_insdel_args · struct ___ham_insdel_args` | 12 | varied | record | `type txnp prev_lsn opcode fileid pgno ndx pagelsn keytype key datatype data` |
| 45 | `__ham_insdel_42_args · struct ___ham_insdel_42_args` | 10 | varied | record | `type txnp prev_lsn opcode fileid pgno ndx pagelsn key data` |
| 67 | `__ham_newpage_args · struct ___ham_newpage_args` | 11 | `prev_` 2/11 | record | `type txnp prev_lsn opcode fileid prev_pgno prevlsn new_pgno pagelsn next_pgno nextlsn` |
| 103 | `__ham_splitdata_args · struct ___ham_splitdata_args` | 8 | varied | record | `type txnp prev_lsn fileid opcode pgno pageimage pagelsn` |
| 134 | `__ham_replace_args · struct ___ham_replace_args` | 12 | varied | record | `type txnp prev_lsn fileid pgno ndx pagelsn off oldtype olditem newtype newitem` |
| 171 | `__ham_replace_42_args · struct ___ham_replace_42_args` | 11 | varied | record | `type txnp prev_lsn fileid pgno ndx pagelsn off olditem newitem makedup` |
| 194 | `__ham_copypage_args · struct ___ham_copypage_args` | 11 | varied | record | `type txnp prev_lsn fileid pgno pagelsn next_pgno nextlsn nnext_pgno nnextlsn page` |
| 230 | `__ham_metagroup_42_args · struct ___ham_metagroup_42_args` | 12 | varied | record | `type txnp prev_lsn fileid bucket mmpgno mmetalsn mpgno metalsn pgno pagelsn newalloc` |
| 254 | `__ham_metagroup_args · struct ___ham_metagroup_args` | 13 | varied | record | `type txnp prev_lsn fileid bucket mmpgno mmetalsn mpgno metalsn pgno pagelsn newalloc last_pgno` |
| 293 | `__ham_groupalloc_42_args · struct ___ham_groupalloc_42_args` | 8 | varied | record | `type txnp prev_lsn fileid meta_lsn start_pgno num free` |
| 313 | `__ham_groupalloc_args · struct ___ham_groupalloc_args` | 9 | varied | record | `type txnp prev_lsn fileid meta_lsn start_pgno num unused last_pgno` |
| 345 | `__ham_changeslot_args · struct ___ham_changeslot_args` | 8 | varied | record | `type txnp prev_lsn fileid meta_lsn slot old new` |
| 376 | `__ham_contract_args · struct ___ham_contract_args` | 8 | varin fileid meta meta_lsn bucket pgno` |
| 407 | `__ham_curadj_args · struct ___ham_curadj_args` | 11 | varied | record | `type txnp prev_lsn fileid pgno indx len dup_off add is_dup order` |
| 442 | `__ham_chgpg_args · struct ___ham_chgpg_args` | 9 | `old_` 2/9 | record | `type txnp prev_lsn fileid mode old_pgno new_pgno old_indx new_indx` |

#### `src/dbinc_auto/heap_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 8 | `__heap_addrem_args · struct ___heap_addrem_args` | 11 | varied | record | `type txnp prev_lsn opcode fileid pgno indx nbytes hdr dbt pagelsn` |
| 43 | `__heap_pg_alloc_args · struct ___heap_pg_alloc_args` | 9 | `meta_` 2/9 | record | `type txnp prev_lsn fileid meta_lsn meta_pgno pgno ptype last_pgno` |
| 75 | `__heap_trunc_meta_args · struct ___heap_trunc_meta_args` | 11 | varied | record | `type txnp prev_lsn fileid pgno last_pgno key_count record_count curregion nregions pagelsn` |
| 112 | `__heap_trunc_page_args · struct ___heap_trunc_page_args` | 8 | varied | record | `type txnp prev_lsn fileid pgno old_data is_region pagelsn` |

#### `src/dbinc_auto/qam_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 8 | `__qam_incfirst_args · struct ___qam_incfirst_args` | 6 | varied | record | `type txnp prev_lsn fileid recno meta_pgno` |
| 35 | `__qam_mvptr_args · struct ___qam_mvptr_args` | 11 | `old_` 2/11 | record | `type txnp prev_lsn opcode fileid old_first new_first old_cur new_cur metalsn meta_pgno` |
| 71 | `__qam_del_args · struct ___qam_del_args` | 8 | varied | record | `type txnp prev_lsn fileid lsn pgno indx recno` |
| 100 | `__qam_add_args · struct ___qam_add_args` | 11 | varied | record | `type txnp prev_lsn fileid lsn pgno indx recno data vflag olddata` |
| 134 | `__qam_delext_args · struct ___qam_delext_args` | 9 | varied | record | `type txnp prev_lsn fileid lsn pgno indx recno data` |

#### `src/dbinc_auto/rep_automsg.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 12 | `__rep_bulk_args · struct ___rep_bulk_args` | 3 | varied | record | `len lsn bulkdata` |
| 19 | `__rep_control_args · struct ___rep_control_args` | 8 | `msg_` 2/8 | record | `rep_version log_version lsn rectype gen msg_sec msg_nsec flags` |
| 31 | `__rep_egen_args · struct ___rep_egen_args` | 1 | single | record | `egen` |
| 36 | `__rep_fileinfo_args · struct ___rep_fileinfo_args` | 10 | varied | record | `pgsize pgno max_pgno filenum finfo_flags type db_flags uid info dir` |
| 50 | `__rep_fileinfo_v6_args · struct ___rep_fileinfo_v6_args` | 9 | varied | record | `pgsize pgno max_pgno filenum finfo_flags type db_flags uid info` |
| 63 | `__rep_grant_info_args · struct ___rep_grant_info_args` | 2 | `msg_` all | record | `msg_sec msg_nsec` |
| 69 | `__rep_logreq_args · struct ___rep_logreq_args` | 1 | single | record | `endlsn` |
| 74 | `__rep_newfile_args · struct ___rep_newfile_args` | 1 | single | record | `version` |
| 79 | `__rep_update_args · struct ___rep_update_args` | 3 | `first_` 2/3 | record | `first_lsn first_vers num_files` |
| 86 | `__rep_vote_info_args · struct ___rep_vote_info_args` | 7 | varied | record | `egen nsites nvotes priority spare_pri tiebreaker data_gen` |
| 97 | `__rep_vote_info_v5_args · struct ___rep_vote_info_v5_args` | 5 | varied | record | `egen nsites nvotes priority tiebreaker` |
| 106 | `__rep_lsn_hist_key_args · struct ___rep_lsn_hist_key_args` | 2 | varied | record | `version gen` |
| 112 | `__rep_lsn_hist_data_args · strt ___rep_lsn_hist_data_args` | 4 | `hist_` 2/4 | record | `envid lsn hist_sec hist_nsec` |

#### `src/dbinc_auto/repmgr_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 8 | `__repmgr_member_args · struct ___repmgr_member_args` | 8 | `prev_` 2/8 | record | `type txnp prev_lsn version prev_status status host port` |

#### `src/dbinc_auto/repmgr_automsg.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 12 | `__repmgr_handshake_args · struct ___repmgr_handshake_args` | 4 | varied | record | `port alignment ack_policy flags` |
| 20 | `__repmgr_v3handshake_args · struct ___repmgr_v3handshake_args` | 3 | varied | record | `port priority flags` |
| 27 | `__repmgr_v2handshake_args · struct ___repmgr_v2handshake_args` | 2 | varied | record | `port priority` |
| 33 | `__repmgr_parm_refresh_args · struct ___repmgr_parm_refresh_args` | 2 | varied | record | `ack_policy flags` |
| 39 | `__repmgr_permlsn_args · struct ___repmgr_permlsn_args` | 2 | varied | record | `generation lsn` |
| 45 | `__repmgr_version_proposal_args · struct ___repmgr_version_proposal_args` | 2 | varied | record | `min max` |
| 51 | `__repmgr_version_confirmation_args · struct ___repmgr_version_confirmation_args` | 1 | single | record | `version` |
| 56 | `__repmgr_msg_hdr_args · struct ___repmgr_msg_hdr_args` | 3 | varied | record | `type word1 word2` |
| 63 | `__repmgr_msg_metadata_args · struct ___repmgr_msg_metadata_args` | 3 | varied | record | `tag limit flags` |
| 70 | `__repmgr_membership_key_args · struct ___repmgr_membership_key_args` | 2 | varied | record | `host port` |
| 76 | `__repmgr_membership_data_args · struct ___repmgr_membership_data_args` | 1 | single | record | `flags` |
| 81 | `__repmgr_member_metadata_args · struct ___repmgr_member_metadata_args` | 2 | varied | record | `format version` |
| 87 | `__repmgr_gm_fwd_args · struct ___repmgr_gm_fwd_args` | 3 | varied | record | `host port gen` |
| 94 | `__repmgr_membr_vers_args · struct ___repmgr_membr_vers_args` | 2 | varied | record | `version gen` |
| 100 | `__repmgr_site_info_args · struct ___repmgr_site_info_args` | 3 | varied | record | `host port flags` |
| 107 | `__repmgr_connect_reject_args · struct ___repmgr_connect_reject_args` | 2 | varied | record | `version gen` |

#### `src/dbinc_auto/txn_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 7 | `__txn_regop_42_args · struct ___txn_regop_42_args` | 6 | varied | record | `type txnp prev_lsn opcode timestamp locks` |
| 24 | `__txn_regop_args · struct ___txn_regop_args` | 7 | varied | record | `type txnp prev_lsn opcode timestamp envid locks` |
| 53 | `__txn_ckp_42_args · struct ___txn_ckp_42_args` | 7 | varied | record | `type txnp prev_lsn ckp_lsn last_ckp timestamp rep_gen` |
| 71 | `__txn_ckp_args · struct ___txn_ckp_args` | 8 | varied | record | `type txnp prev_lsn ckp_lsn last_ckp timestamp envid spare` |
| 101 | `__txn_child_args · struct ___txn_child_args` | 5 | varied | record | `type txnp prev_lsn child c_lsn` |
| 126 | `__txn_xa_regop_42_args · struct ___txn_xa_regop_42_args` | 10 | varied | record | `type txnp prev_lsn opcode xid formatID gtrid bqual begin_lsn locks` |
| 147 | `__txn_prepare_args · struct ___txn_prepare_args` | 7 | varied | record | `type txnp prev_lsn opcode gid begin_lsn locks` |
| 176 | `__txn_recycle_args · struct ___txn_recycle_args` | 5 | varied | record | `type txnp prev_lsn min max` |

### util

#### `util/db_dump185.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 30 | `HASHHDR185 · struct hashhdr185` | 15 | varied | keep | `magic version lorder bsize bshift dsize ssize sshift ovfl_point last_freed max_bucket high_mask low_mask ffactor nkeys` |
| 49 | `HTAB185 · struct htab185` | 1 | single | keep | `hdr` |
| 54 | `HASHHDR186 · struct hashhdr186` | 16 | varied | keep | `magic version lorder bsize bshift ovfl_point last_freed max_bucket high_mask low_mask ffactor nkeys hdrpages h_c| `HTAB186 · struct htab186` | 2 | varied | keep | `unused hdr` |
| 79 | `EPGNO · struct _epgno` | 2 | varied | keep | `pgno index` |
| 84 | `EPG · struct _epg` | 2 | varied | keep | `page index` |
| 89 | `CURSOR · struct _cursor` | 4 | varied | keep | `pg key rcursor flags` |
| 102 | `BTREE · struct _btree` | 29 | `bt_` 28/29 | keep | `bt_mp bt_dbp bt_cur bt_pinned bt_cursor bt_stack bt_sp bt_rkey bt_rdata bt_fd bt_free bt_psize bt_ovflsize bt_lorder bt_order bt_last bt_cmp bt_pfx bt_irec bt_rfp bt_rfd bt_cmap bt_smap bt_emap bt_msize bt_nrecs bt_reclen bt_bval flags` |

#### `util/db_load.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 20 | `LDG` | 11 | varied | keep | `progname hdrbuf lineno origline endodata endofile version home passwd private cache` |

#### `util/db_tuner.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 93 | `TUNER_FF_STAT · struct __tuner_ff_stat` | 5 | `pgsize_` 3/5 | keep | `pgsize_leaf_dist pgsize_ovfl_dist pgsize_dup_dist pg_leaf_offset pg_dup_offset` |

### lang

#### `lang/tcl/tcl_db.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 3649 L | `anonymous → db_flags` | 2 | varied | keep | `flag arg` |
| 3704 L | `anonymous → open_flags` | 2 | varied | keep | `flag arg` |

#### `lang/tcl/tcl_env.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 1903 L | `anonymous → event_names` | 2 | varied | keep | `flag name` |
| 2791 L | `anonymous → open_flags` | 2 | varied | keep | `flag arg` |
| 2859 L | `anonymous → open_flags` | 2 | varied | keep | `flag arg` |
| 2925 L | `anonymous → encrypt_flags` | 2 | varied | keep | `flag arg` |
| 2973 L | `anonymous → lk_detect_returns` | 2 | varied | keep | `flag name` |
| 3018 L | `anonymous → timeout_flags` | 2 | varied | keep | `flag arg` |
| 3068 L | `anonymous → verbose_flags` | 2 | varied | keep | `flag arg` |

#### `lang/tcl/tcl_rep.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 16 L | `NAMEMAP` | 2 | varied | keep | `name value` |

#### `lang/tcl/tcl_seq.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 513 L | `anonymous → seq_flags` | 2 | varied | keep | `flag arg` |

### examples

#### `examples/c/csv/code.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 11 | `FIELD` | 4 | varied | keep | `name upper type indx` |

#### `examples/c/csv/csv.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 59 | `DbField` | 6 | varied | keep | `name fieldno type indx secondary offset` |

#### `examples/c/csv/query.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 18 | `CMDTAB · struct _cmdtab` | 3 | varied | keep | `cmd f help` |

#### `examples/c/ex_apprec/ex_apprec_auto.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 6 | `ex_apprec_mkdir_args · struct _ex_apprec_mkdir_args` | 4 | varied | keep | `type txnp prev_lsn dirname` |

#### `examples/c/ex_bulk.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 48 | `struct data` | 2 | varied | keep | `id str` |

#### `examples/c/ex_rep/base/rep_base.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 17 | `APP_DATA` | 3 | varied | keep | `shared_data e1 | `all_args` | 6 | varied | keep | `dbenv progname home machtab sites nsites` |
| 41 | `connect_args` | 5 | varied | keep | `dbenv home progname machtab port` |

#### `examples/c/ex_rep/base/rep_msg.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 22 | `elect_args` | 2 | varied | keep | `dbenv machtab` |
| 27 | `hm_loop_args` | 6 | varied | keep | `dbenv progname home fd eid tab` |

#### `examples/c/ex_rep/base/rep_net.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 65 | `machtab_t · struct __machtab` | 7 | varied | keep | `machlist nextid mtmutex timeout_time current max nsites` |
| 76 | `member_t · struct __member` | 5 | varied | keep | `hostaddr port eid fd links` |

#### `examples/c/ex_rep/common/rep_common.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 13 | `repsite_t` | 4 | varied | keep | `host port peer creator` |
| 21 | `SETUP_DATA` | 7 | varied | keep | `progname home nsites remotesites role self site_list` |
| 32 | `SHARED_DATA` | 3 | varied | keep | `is_master app_finished in_client_sync` |
| 39 | `supthr_args` | 2 | varied | keep | `dbenv shared` |

#### `examples/c/ex_rep/mgr/rep_mgr.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 18 | `APP_DATA` | 1 | single | keep | `shared_data` |

#### `examples/c/ex_rep_chan/rep_chan.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 12 | `repsite_t` | 4 | varied | keep | `host port peer creator` |
| 20 | `SETUP_DATA` | 7 | varied | keep | `progname home nsites remotesites role self site_list` |
| 80 | `GLOBAL` | 7 | varied | keep | `dbenv mutex is_master app_finished in_client_sync channel dbp` |

#### `examples/c/ex_rep_gsg/rep_mgr_gsg.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 31 | `APP_DATA` | 1 | single | keep | `is_master` |

#### `examples/c/ex_thread.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 45 | `struct _statistics → perf` | 7 | varied | keep | `aborted aborts adds deletes txns found notfound` |

#### `examples/c/ex_tpcb.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 88 | `defrec · struct _defrec` | 3 | varied | keep | `id balance pad` |
| 94 | `histrec · struct _histrec` | 5 | varied | keep | `aid bid tid amount pad` |

#### `examples/c/getting_started/gettingstarted_common.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 24 | `STOCK_DBS · struct stock_dbs` | 7 | `inventory_` 2/7 | keep | `inventory_dbp vendor_dbp itemname_sdbp db_home_dir itemname_db_name inventory_db_name vendor_db_name` |
| 35 | `VENDOR · struct vendor` | 8 | `sales_` 2/8 | keep | `name street city state zipcode phone_number sales_rep sales_rep_phone` |

### test

#### `test/bench/batch_bench.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 44 | `targ_t` | 7 | varied | keep | `keys nf hist seed tid ret pad` |

#### `test/bench/bdb_bench.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 55 | `bb_config` | 14 | `use_` 5/14 | keep | `home cachebytes threads scale seconds init seed use_txn use_lock use_log use_mvcc use_cdb dd_periodic durability` |
| 316 | `bb_rng` | 1 | single | keep | `s` |
| 354 | `struct bb_dd_arg` | 3 | varied | keep | `env interval_ms stop` |

#### `test/bench/commit_bench.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 136 | `struct tstate` | 10 | `lat_` 3/10 | keep | `th id commits inserts deadlocks lat lat_begin lat_put lat_commit nlat` |

#### `test/bench/f5_mpmix.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 55 | `struct shared` | 3 | varied | keep | `progress aborts refresh` |

#### `test/bench/lock_bench.c`

| Line | Type or declarator Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 47 | `worker` | 3 | varied | keep | `tid locker ops` |

#### `test/bench/lsc_abort.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 42 | `struct st` | 6 | varied | keep | `th id commits aborts deadlocks errs` |

#### `test/bench/p5_cslen.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 57 | `latch_t` | 3 | varied | keep | `tas pid tid` |
| 97 | `targ_t` | 5 | varied | keep | `n hold_ns copy_ns hist tid` |

#### `test/bench/pin_bench.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 63 | `targ_t` | 7 | varied | keep | `keys nf hist seed tid ret pad` |

#### `test/bench/rdl_bench.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 62 | `targ_t` | 7 | varied | keep | `ops errs seed tid db rtxn pad` |

#### `test/bench/scale_bench.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 60 | `targ_t` | 3 | varied | keep | `ops seed tid` |

#### `test/bench/scale_iso.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 49 | `targ_t` | 6 | varied | keep | `ops seed tid db rtxn pad` |

#### `test/bench/ssi_abort_bench.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 190 | `targ_t` | 9 | varied | keep | `tid idx nthreads spread seed committed aborted deadlock other` |

#### `test/bench/tproc_b.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 44 | `bal_rec` | 2 | varied | keep | `balance pad` |
| 48 | `hist_rec` | 4 | varied | keep | `a t b delta` |
| 53 | `worker` | 4 | varied | keep | `tid rng ok retry` |

#### `test/bench/tproc_c.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 49 | `key3` | 3 | varied | keep | `a b c` |
| 64 | `worker` | 5 | varied | keep | `tid rng ok retry stock_low_seen` |
| 83 | `wh_rec` | 2 | varied | keep | `ytd pad` |
| 87 | `dist_rec` | 3 | varied | keep | `ytd next_o_id pad` |
| 92 | `cust_rec` | 4 | varied | keep | `balance ytd last_o pad` |
| 97 | `stock_rec` | 2 | varied | keep | `quantity pad` |
| 101 | `ord_rec` | 4 | varied | keep | `c_id carrier ol_cnt pad` |
| 105 | `item_rec` | 2 | varied | keep | `price pad` |

#### `test/bench/tproc_h.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 52 | `worker` | 6 | varied | keep | `tid is_writer rng ops rows retry` |
| 61 | `line_rec` | 7 | varied | keep | `orderkey partkey suppkey quantity price shipdate pad` |
| 66 | `part_rec` | 3 | varied | keep | `retailprice size pad` |
| 70 | `supp_rec` | 3 | varied | keep | `acctbal nation pad` |

#### `test/bench/xe_engine.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 101 | `struct xe_config` | 16 | varied | keep | `engine amcfg home cachebytes threads scale seconds warmup init direct_io aio use_mvcc seed durability pagesize_kb verbose` |
| 133 C | `xe_env · struct xe_env` | 4 | varied | keep | `cfg dbenv wtconn wtconfig` |
| 142 C | `xe_table · struct xe_table` | 5 | varied | keep | `env am name db uri` |
| 159 C | `xe_txn · struct xe_txn` | 5 | varied | keep | `env dbtxn rdonly session active` |
| 169 C | `xe_cursor · struct xe_cursor` | 4 | varied | keep | `tbl txn dbc wtc` |
| 184 C | `xe_thread` | 3 | varied | keep | `env tid session` |
| 211 `xe_key` | 1 | single | keep | `b` |
| 292 | `xe_hist` | 4 | varied | keep | `count n sum_us max_us` |
| 1359 | `struct xe_stats` | 7 | `cache_` 2/7 | keep | `cache_hit cache_miss pages_in pages_out bytes_read bytes_written have` |

#### `test/bench/xe_tproc_c.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 186 | `wh_rec` | 2 | varied | keep | `ytd pad` |
| 190 | `dist_rec` | 3 | varied | keep | `ytd next_o_id pad` |
| 195 | `cust_rec` | 4 | varied | keep | `balance ytd last_o pad` |
| 200 | `stock_rec` | 2 | varied | keep | `quantity pad` |
| 204 | `ord_rec` | 4 | varied | keep | `c_id carrier ol_cnt pad` |
| 208 | `item_rec` | 2 | varied | keep | `price pad` |
| 227 | `worker` | 11 | `deliv_` 3/11 | keep | `tid th rng ok retry err hist sink deliv_probe_exhausted deliv_found deliv_wm` |

#### `test/bench/xe_tproc_h.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 138 | `line_rec` | 7 | varied | keep | `orderkey partkey suppkey quantity price shipdate pad` |
| 143 | `part_rec` | 3 | varied | keep | `retailprice size pad` |
| 147 | `supp_rec` | 3 | varied | keep | `acctbal nation pad` |
| 163 | `worker` | 11 | varied | keep | `tid is_writer th rng ops retry err na hist rows sink` |

#### `test/c/aio_concurrent_sync.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 126 | `anonymous → stats` | 9 | varied | keep | `ckp ckp_err trickle trickle_err sync sync_err dbsync dbsync_err commits` |
| 169 | `anonymous → ped` | 2 | varied | keep | `k tok` |

#### `test/c/cov_codecs.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 352 | `anonymous → cases` | 2 | varied | keep | `s expect_ok` |

#### `test/c/cutest/CuTest.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 28 | `CuString` | 3 | varied | keep | `length size buffer` |
| 55 | `CuTest · struct CuTest` | 10 | varied | keep | `name function TestSetup TestTeardown failed ran message suite jumpBuf context` |
| 129 | `TestSuite` | 2 | varied | keep | `name fn` |
| 134 | `CuSuite · struct CuSuite` | 7 | varied | keep | `name count list failCount SuiteSetup SuiteTeardown context` |

#### `test/c/flag_misc.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 641 | `struct detect_arg` | 2 | varied | keep | `dbenv stop` |

#### `test/c/health_stats.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 109 | `struct sample` | 12 | `mutex_` 2/12 | keep | `nlockers maxlockers nobjects maxobjects nlocks maxlocks objects mutex_inuse mutex_max nactive maxtxns nsnapshot` |

#### `test/c/p3_durable.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 287 | `struct warg` | 4 | varied | keep | `dbenv dbp base ret` |

#### `test/c/suites/TestChannel.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 38 | `struct channel_test_globals` | 5 | varied | keep | `test mtx cond ports ports_cnt` |
| 46 | `struct report` | 6 | varied | keep | `dbt_count dbt msg_count msg done ret` |
| 56 | `struct reports` | 3 | varied | keep | `m count rpt` |
| 62 | `struct env_info` | 4 | varied | keep | `rpt rpts g startupdone` |
| 69 | `struct msginfo` | 2 | varied | keep | `dbenv count` |

#### `test/c/suites/TestDbHotBackup.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|-----|
| 29 | `struct handlers` | 2 | varied | keep | `dbenvp dbp` |

#### `test/c/suites/TestEncryption.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 36 | `CRYPT_CONFIG · struct crypt_config` | 4 | `is_` 3/4 | keep | `in_env is_env_encrypt is_db_encrypt is_db_flags_encrypt` |

#### `test/c/suites/TestQueue.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 109 | `struct sh_le` | 2 | varied | keep | `content sh_les` |
| 379 | `struct sh_te` | 2 | varied | keep | `content sh_tes` |
| 670 | `anonymous → qfns` | 12 | `f_` 11/12 | keep | `name f_init f_remove_head f_remove_tail f_remove_item f_insert_head f_insert_tail f_insert_before f_insert_after f_discard f_as_string f_verify` |
| 714 | `anonymous → ops` | 5 | varied | keep | `init final elem insert op` |

#### `test/cbmc/harness_dd_find.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 54 | `locker_info` | 2 | varied | keep | `valid in_abort` |

#### `test/cbmc/harness_getlong.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 89 | `DB_ENV · struct __db_env` | 2 | varied | keep | `err errx` |

#### `test/cbmc/harness_okitem.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 106 | `DB_LSN` | 2 | varied | keep | `file offset` |
| 109 | `PAGE · struct _db_page` | 8 | varied | keep | `lsn pgno prev_pgno next_pgno entries hf_offset level type` |
| 123 | `PG_CHKSUM · struct __pg_chksum` | 2 | varied | keep | `unused chksum` |
| 127 | `PG_CRYPTO · struct __pg_crypto` | 3 | varied | keep | `unused chksum iv` |
| 140 | `BKEYDATA · struct _bkeydata` | 3 | varied | keep | `len type data` |
| 145 | `BOVERFLOW · struct _boverflow` | 5 | varied | keep | `unused1 type unused2 pgno tlen` |
| 155 | `HOFFPAGE · struct _hoffpage` | 4 | varied | keep | `type unused pgno tlen` |
| 168 | `HKEYDATA · struct _hkeydata` | 2 | varied | keep | `type data` |
| 173 | `HEAPHDR · struct __heaphdr` | 3 | varied | keep | `flags unused size` |
| 178 | `HEAPPG · struct __heappg` | 9 | `high_` 2/9 | keep | `lsn pgno high_pgno high_indx free_indx entries hf_offset level type` |
| 191 | `DB · struct __db` | 2 | varied | keep | `pgsize flags` |

#### `test/db/handle_sizes.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 39 | `struct rec` | 3 | varied | keep | `name actual expect` |

#### `test/db/rep_cmpvote_order.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 46 | `DB_LSN · struct __db_lsn` | 2 | varied | keep | `file offset` |
| 52 | `REP · struct __rep` | 7 | `w_` 5/7 | keep | `sites winner w_priority w_gen w_datagen w_lsn w_tiebreaker` |
| 259 | `struct vote` | 7 | varied | keep | `eid lsn priority gen data_gen tiebreaker flags` |

#### `test/db/txn_remevent_leak.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 60 | `struct hdr` | 3 | varied | keep | `magic pad size` |

#### `test/fuzz/fuzz_api.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 64 | `struct rd` | 3 | varied | keep | `p n i` |

#### `test/isolation/test_iso_anomaly.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 93 | `iso_state` | 1 | single | keep | `v` |
| 97 | `iso_txn` | 7 | `obs_` 2/7 | keep | `name model obs_lo obs_hi committed end_rc log` |
| 109 | `iso_sct iso_scenario` | 10 | varied | keep | `name shape ndbkeys nslots ntxn expect_fail si_anomaly issue attempts run` |

#### `test/isolation/test_ssi_cycle.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 166 | `cyc_op` | 2 | varied | keep | `key stamp` |
| 171 | `cyc_txn` | 6 | varied | keep | `commit_seq begin_seq nread nwrite reads writes` |
| 184 | `cyc_log` | 6 | varied | keep | `commit_seq begin_seq ntxn cap lock txns` |
| 293 | `struct worker_arg` | 3 | varied | keep | `seed id stop` |
| 459 | `struct tagmap` | 3 | varied | keep | `tags idx cap` |
| 500 | `struct edge` | 4 | varied | keep | `s d kind key` |
| 601 | `wver` | 2 | varied | keep | `seq txn` |

#### `test/lockmatrix/test_lock_matrix.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 74 | `anonymous → modes` | 4 | varied | keep | `mode name requestable is_write` |

#### `test/micro/source/b_latch.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 12 | `threadinfo_t` | 5 | varied | keep | `id dbenv iterations mutex contentions` |

#### `test/micro/source/b_workload.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 66 | `bench_qentry · struct bench_qentry` | 2 | varied | keep | `data next` |
| 70 | `bench_q · struct bench_q` | 2 | varied | keep | `head tail` |
| 134 | `CONFIG` | 20 | varied | keep | `ksize dsize orderedkeys num_dups pagesz cachesz pcount gcount cursor_del verbose workload seed presize type ts message put_time get_time del_time tot_time` |

#### `test/micro/source/test_micro.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 22 | `anonymous → cmdlist` | 2 | varied | keep | `name f` |

#### `test/os/os_aio_direct.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 63 | `OP_STATE` | 3 | varied | keep | `done ret page` |

#### `test/pbt/pbt_common.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 63 L | `pbt_entry_t · struct pbt_entry` | 3 | varied | keep | `name fn max_examples` |
| 129 | `pbt_entry_t · struct pbt_entry` | 3 | varied | keep | `name fn max_examples` |

#### `test/pbt/pbt_hash_model.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 40 L | `struct model_ent` | 3 | varied | keep | `present val vlen` |

#### `test/pbt/pbt_lsn.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 71 | `pbt_env` | 1 | single | keep | `flags` |

#### `test/repiso/check_locklist.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 56 | `pageref` | 2 | varied | keep | `fid pgno` |
| 61 | `txninfo` | 6 | varied | keep | `txnid modified nmodified locked nlocked committed` |

#### `test/sim/sim_core.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 512 | `struct sim_wb_ent` | 5 | varied | keep | `key written_end durable_end name used` |
| 779 | `struct sim_stale_ent` | 4 | varied | keep | `fkey off len buf` |

#### `test/sim/test_sim_group_commit.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 98 | `struct ackset` | 3 | varied | keep | `n crash_after key` |
| 144 | `struct targ` | 2 | varied | keep | `th id` |

#### `test/sim/test_sim_swarm.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|
| 86 | `struct scenario` | 12 | varied | keep | `torn corrupt stale enospc latency shorteio torn_pct corrupt_pct stale_pct enospc_pct shorteio_pct lat_hi` |

#### `test/soak/test_soak_resources.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 72 | `anonymous → counters` | 2 | varied | keep | `name tolerance` |
| 88 | `soak_sample` | 2 | varied | keep | `txns v` |
| 101 | `soak_workload · struct soak_workload` | 7 | varied | keep | `name shape one expect_leak issue mask min_txns` |

#### `test/validate/api_flags.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 16 | `API` | 2 | varied | keep | `name used_mask` |
| 23 | `FLAG` | 6 | `api_` 2/6 | keep | `name api_cnt api api_end value pinned` |

#### `test/xa/src1/hdbrec.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 15 | `HDbRec · struct __HDbRec` | 3 | varied | keep | `SeqNo Ts Msg` |

#### `test/xa/src1/htimestampxa.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 13 | `HTimestampData · struct __HTimestampData` | 2 | varied | XA | `Sec Usec` |

#### `test/xa/src5/client.c`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 49 | `struct thread_args` | 2 | varied | keep | `thread_name type_test` |

### rfc

#### `rfc/0001/adaptive.h`

| Line | Type or declarator | Count | Naming | Plan | Members |
|---|---|---|---|---|---|
| 43 | `adc_roll` | 4 | varied | keep | `window bucket_span epoch count` |
| 65 | `adc_structure` | 9 | `spawn_` 2/9 | keep | `writes reads mode last_switch cooldown spawn_hybrid spawn_multi collapse_hybrid collapse_single` |
| 90 | `adc_segment` | 6 | varied | keep | `reads writes policy last_switch cooldown ratio_pct` |

## Queue declarations

Of the 84 macro expansions below, 82 occur in declarations and two supply anonymous structure types to `sizeof` at `test/bench/bh_layout.c:34-35`. A name after the call can be a typedef, an embedded field, a local or a pointer declarator. The generators without parentheses are object-like and fall outside the function-like inventory in MACROS.md.

| Site | Generator and arguments | Declarator | Representation | Generated members |
|---|---|---|---|---|
| `examples/c/ex_rep/base/rep_net.c:66` | `LIST_HEAD(__machlist, __member)` | `machlist` | pointer | `lh_first` |
| `examples/c/ex_rep/base/rep_net.c:81` | `LIST_ENTRY(__member)` | `links` | pointer | `le_next le_prev` |
| `src/common/db_shash.c:88` | `SH_TAILQ_HEAD(hash_head)` | `* headp` | offset | `stqh_first stqh_last` |
| `src/db_int.h:76` | `SH_TAILQ_HEAD(__hash_head)` | `DB_HASHTAB` | offset | `stqh_first stqh_last` |
| `src/db_int.h:671` | `SH_TAILQ_ENTRY` | `dbth_links` | offset | `stqe_next stqe_prev` |
| `src/db_int.h:676` | `SH_TAILQ_HEAD(__dbth_xatxn)` | `dbth_xatxn` | offset | `stqh_first stqh_last` |
| `src/dbinc/db_dispatch.h:68` | `LIST_HEAD(__db_headlink, __db_txnlist)` | `head[1]` | pointer | `lh_first` |
| `src/dbinc/db_dispatch.h:74` | `LIST_ENTRY(__db_txnlist)` | `links` | pointer | `le_next le_prev` |
| `src/dbinc/db_verify.h:57` | `LIST_HEAD(__subdbs, __vrfy_childinfo)` | `subdbs` | pointer | `lh_first` |
| `src/dbinc/db_verify.h:69` | `LIST_HEAD(__activepips, __vrfy_pageinfo)` | `activepips` | pointer | `lh_first` |
| `src/dbinc/db_verify.h:188` | `LIST_ENTRY(__vrfy_pageinfo)` | `links` | pointer | `le_next le_prev` |
| `src/dbinc/db_verify.h:206` | `LIST_ENTRY(__vrfy_childinfo)` | `links` | pointer | `l|
| `src/dbinc/env.h:92` | `TAILQ_HEAD(__dblist, __db)` | `env_dblist` | pointer | `tqh_first tqh_last` |
| `src/dbinc/env.h:98` | `TAILQ_HEAD(__fdlist, __fh_t)` | `env_fdlist` | pointer | `tqh_first tqh_last` |
| `src/dbinc/env.h:120` | `TAILQ_ENTRY(__env)` | `links` | pointer | `tqe_next tqe_prev` |
| `src/dbinc/lock.h:137` | `SH_TAILQ_HEAD(__flocker_f)` | `free_lockers` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:138` | `SH_TAILQ_HEAD(__lkrs_f)` | `lockers` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:143` | `SH_TAILQ_HEAD(__flocker)` | `free_lockers` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:144` | `SH_TAILQ_HEAD(__lkrs)` | `lockers` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:215` | `SH_TAILQ_HEAD(__dobj)` | `dd_objs` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:283` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/lock.h:284` | `SH_TAILQ_ENTRY` | `dd_links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/lock.h:285` | `SH_TAILQ_HEAD(__waitl)` | `waiters` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:286` | `SH_TAILQ_HEAD(__holdl)` | `holders` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:287` | `SH_TAILQ_HEAD(__sil)` | `sireaders` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:316` | `SH_LIST_HEAD(_child)` | `child_locker` | offset | `slh_first` |
| `src/dbinc/lock.h:320` | `SH_LIST_ENTRY` | `child_link` | offset | `sle_next sle_prev` |
| `src/dbinc/lock.h:323` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/lock.h:324` | `SH_TAILQ_ENTRY` | `ulinks` | offset | `stqe_next stqe_prev` |
| `src/dbinc/lock.h:325` | `SH_LIST_HEAD(_held)` | `heldby` | offset | `slh_first` |
| `src/dbinc/lock.h:350` | `SH_TAILQ_HEAD(__flock)` | `free_locks` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:352` | `SH_TAILQ_HEAD(__fobj)` | `free_objs` | offset | `stqh_first stqh_last` |
| `src/dbinc/lock.h:398` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/lock.h:399` | `SH_LIST_ENTRY` | `locker_links` | offset | `sle_next sle_prev` |
| `src/dbinc/log.h:38` | `SH_TAILQ_ENTRY` | `q` | offset | `stqe_next stqe_prev` |
| `src/dbinc/log.h:233` | `SH_TAILQ_HEAD(__fq1)` | `fq` | offset | `stqh_first stqh_last` |
| `src/dbinc/log.h:360` | `SH_TAILQ_HEAD(__commit)` | `commits` | offset | `stqh_first stqh_last` |
| `src/dbinc/log.h:361` | `SH_TAILQ_HEAD(__free)` | `free_commits` | offset | `stqh_first stqh_last` |
| `src/dbinc/log.h:381` | `SH_TAILQ_HEAD(__logfile)` | `logfiles` | offset | `stqh_first stqh_last` |
| `src/dbinc/log.h:382` | `SH_TAILQ_HEAD(__free_logfile)` | `free_logfiles` | offset | `stqh_first stqh_last` |
| `src/dbinc/log.h:392` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/log.h:433` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/mp.h:73` | `LIST_HEAD(__db_mpregh, __db_mpreg)` | `dbregq` | pointer | `lh_first` |
| `src/dbinc/mp.h:76` | `TAILQ_HEAD(__db_mpoolfileh, __db_mpoolfile)` | `dbmfq` | pointer | `tqh_first tqh_last` |
| `src/dbinc/mp.h:133` | `LIST_ENTRY(__db_mpreg)` | `q` | pointer | `le_next le_prev` |
| `src/dbinc/mp.h:280` | `SH_TAILQ_HEAD(__free_frozen)` | `free_frozen` | offset | `stqh_first stqh_last` |
| `src/dbinc/mp.h:283` | `SH_TAILQ_HEAD(__alloc_frozen)` | `alloc_frozen` | offset | `stqh_first stqh_last` |
| `src/dbinc/mp.h:511` | `SH_TAILQ_ENTRY` | `q` | offset | `stqe_next stqe_prev` |
| `src/dbinc/mp.h:683` | `SH_TAILQ_ENTRY` | `hq` | offset | `stqe_next stqe_prev` |IN_ENTRY` | `vc` | offset | `sce_next sce_prev` |
| `src/dbinc/mp.h:722` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/os.h:113` | `TAILQ_ENTRY(__fh_t)` | `q` | pointer | `tqe_next tqe_prev` |
| `src/dbinc/rep.h:473` | `SH_TAILQ_HEAD(__wait)` | `waiters` | offset | `stqh_first stqh_last` |
| `src/dbinc/rep.h:474` | `SH_TAILQ_HEAD(__wfree)` | `free_waiters` | offset | `stqh_first stqh_last` |
| `src/dbinc/rep.h:580` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/rep.h:872` | `STAILQ_HEAD(__repmgr_q_header, __repmgr_message)` | `header` | pointer | `stqh_first stqh_last` |
| `src/dbinc/repmgr.h:147` | `TAILQ_HEAD(__repmgr_conn_list, __repmgr_connection)` | `CONNECTION_LIST` | pointer | `tqh_first tqh_last` |
| `src/dbinc/repmgr.h:148` | `STAILQ_HEAD(__repmgr_out_q_head, __queued_output)` | `OUT_Q_HEADER` | pointer | `stqh_first stqh_last` |
| `src/dbinc/repmgr.h:149` | `TAILQ_HEAD(__repmgr_retry_q, __repmgr_retry)` | `RETRY_Q_HEADER` | pointer | `tqh_first tqh_last` |
| `src/dbinc/repmgr.h:196` | `TAILQ_ENTRY(__repmgr_retry)` | `entries` | pointer | `tqe_next tqe_prev` |
| `src/dbinc/repmgr.h:243` | `STAILQ_ENTRY(__queued_output)` | `entries` | pointer | `stqe_next` |
| `src/dbinc/repmgr.h:256` | `STAILQ_ENTRY(__repmgr_message)` | `entries` | pointer | `stqe_next` |
| `src/dbinc/repmgr.h:285` | `TAILQ_ENTRY(__repmgr_connection)` | `entries` | pointer | `tqe_next tqe_prev` |
| `src/dbinc/tcl_db.h:90` | `LIST_ENTRY(dbtcl_info)` | `entries` | pointer | `le_next le_prev` |
| `src/dbinc/tcl_db.h:175` | `LIST_HEAD(infohead, dbtcl_info)` | `g_infohead` | pointer | `lh_first` |
| `src/dbinc/txn.h:106` | `SH_TAILQ_HEAD(__tdkids)` | `kids` | offset | `stqh_first stqh_last` |
| `src/dbinc/txn.h:107` | `SH_TAILQ_ENTRY` | `klinks` | offset | `stqe_next stqe_prev` |
| `src/dbinc/txn.h:122` | `SH_TAILQ_ENTRY` | `links` | offset | `stqe_next stqe_prev` |
| `src/dbinc/txn.h:177` | `TAILQ_HEAD(_chain, __db_txn)` | `txn_chain` | pointer | `tqh_first tqh_last` |
| `src/dbinc/txn.h:279` | `SH_TAILQ_HEAD(__active)` | `active_txn` | offset | `stqh_first stqh_last` |
| `src/dbinc/txn.h:280` | `SH_TAILQ_HEAD(__mvcc)` | `mvcc_txn` | offset | `stqh_first stqh_last` |
| `src/dbinc/txn.h:282` | `SH_TAILQ_HEAD(__tdfree)` | `free_txn` | offset | `stqh_first stqh_last` |
| `src/dbinc/txn.h:321` | `STAILQ_ENTRY(__txn_logrec)` | `links` | pointer | `stqe_next` |
| `src/env/env_alloc.c:34` | `SH_TAILQ_HEAD(__sizeq)` | `SIZEQ_HEAD` | offset | `stqh_first stqh_last` |
| `src/env/env_alloc.c:37` | `SH_TAILQ_HEAD(__addrq)` | `addrq` | offset | `stqh_first stqh_last` |
| `src/env/env_alloc.c:74` | `SH_TAILQ_ENTRY` | `addrq` | offset | `stqe_next stqe_prev` |
| `src/env/env_alloc.c:75` | `SH_TAILQ_ENTRY` | `sizeq` | offset | `stqe_next stqe_prev` |
| `src/txn/txn_util.c:21` | `TAILQ_ENTRY(__txn_event)` | `links` | pointer | `tqe_next tqe_prev` |
| `test/bench/bh_layout.c:34` | `SH_TAILQ_ENTRY` | `sizeof` type operand | offset | `stqe_next stqe_prev` |
| `test/bench/bh_layout.c:35` | `SH_CHAIN_ENTRY` | `sizeof` type operand | offset | `sce_next sce_prev` |
| `test/c/suites/TestQueue.c:108` | `SH_LIST_HEAD(sh_lq)` | — | offset | `slh_first` |
| `test/c/suites/TestQueue.c:111` | `SH_LIST_ENTRY` | `sh_les` | offset | `sle_next sle_prev` |
| `test/c/suites/TestQueue.c:378` | `SH_TAILQ_HEAD(sh_tq)` | — | offset | `stqh_first stqh_last` |
| `test/c/suites/TestQueue.c:381` | `SH_TAILQ_ENTRY` | `sh_tes` | offset | `stqe_next stqe_prev` |

### Generator bodies

The 13 library templates and 11 Coccinelle stubs below are separate from the concrete sites. The latter include CIRCLEQ. The stubs describe parser input only. `TRACEBUF` is conditional in `src/dbinc/queue.h:210-244`.

| Struct body | Defining macro | Fields in body |
|---|---|---|
| `src/dbinc/queue.h:252` | `SLIST_HEAD` | `slh_first` |
| `src/dbinc/queue.h:259` | `SLIST_ENTRY` | `sle_next` |
| `src/dbinc/queue.h:318` | `STAILQ_HEAD` | `stqh_first stqh_last` |
| `src/dbinc/queue.h:326` | `STAILQ_ENTRY` | `stqe_next` |
| `src/dbinc/queue.h:413` | `LIST_c/queue.h:420` | `LIST_ENTRY` | `le_next le_prev` |
| `src/dbinc/queue.h:478` | `TAILQ_HEAD` | `tqh_first tqh_last TRACEBUF` |
| `src/dbinc/queue.h:487` | `TAILQ_ENTRY` | `tqe_next tqe_prev TRACEBUF` |
| `src/dbinc/shqueue.h:45` | `SH_CHAIN_ENTRY` | `sce_next sce_prev` |
| `src/dbinc/shqueue.h:106` | `SH_LIST_HEAD` | `slh_first` |
| `src/dbinc/shqueue.h:113` | `SH_LIST_ENTRY` | `sle_next sle_prev` |
| `src/dbinc/shqueue.h:226` | `SH_TAILQ_HEAD` | `stqh_first stqh_last` |
| `src/dbinc/shqueue.h:234` | `SH_TAILQ_ENTRY` | `stqe_next stqe_prev` |
| `tools/cocci/bdb_defs.h:49` | `SH_TAILQ_HEAD` | `stqh_first stqh_last` |
| `tools/cocci/bdb_defs.h:55` | `SH_TAILQ_ENTRY` | `stqe_next stqe_prev` |
| `tools/cocci/bdb_defs.h:61` | `SH_LIST_HEAD` | `slh_first` |
| `tools/cocci/bdb_defs.h:66` | `SH_LIST_ENTRY` | `sle_next sle_prev` |
| `tools/cocci/bdb_defs.h:72` | `SH_CHAIN_ENTRY` | `sce_next sce_prev` |
| `tools/cocci/bdb_defs.h:86` | `LIST_HEAD` | `lh_first` |
| `tools/cocci/bdb_defs.h:91` | `LIST_ENTRY` | `le_next le_prev` |
| `tools/cocci/bdb_defs.h:97` | `TAILQ_HEAD` | `tqh_first tqh_last TRACEBUF` |
| `tools/cocci/bdb_defs.h:104` | `TAILQ_ENTRY` | `tqe_next tqe_prev TRACEBUF` |
| `tools/cocci/bdb_defs.h:111` | `CIRCLEQ_HEAD` | `cqh_first cqh_last` |
| `tools/cocci/bdb_defs.h:117` | `CIRCLEQ_ENTRY` | `cqe_next cqe_prev` |

