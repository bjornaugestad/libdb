
# Dependencies on ENV, subsystem state and local aliases

[bjornaugestad/libdb · lts · 9283dc440a5b](https://github.com/bjornaugestad/libdb/tree/9283dc440a5b03092a49210a54c54885d31f6c00)
Revision `9283dc440a5b03092a49210a54c54885d31f6c00` · paths and one-based lines relative to the repository root.

## Main findings

**1,078 of 1,328 direct private ENV member accesses in library C files occur outside `src/env/`** (81.2%). They span 124 files and 33 fields. The replication and replication-manager directories together account for 404. Most of the work is deciding where a handle ends and the shared state it points to begins. Replacing every access with a getter would leave those dependencies in place.

Two concrete starting points are the two `ENV.flags` reads in `__db_associate_arg` at `src/db/db_iface.c:179` and the two adjacent handle-to-region assignments in `__log_set_lg_filemode` at `src/log/log_method.c:107-108`. The first can use an existing flag helper. The second can lose an intermediate pointer if its capture point is preserved. The generation sampled in `src/mp/mp_fget.c:1298` must survive a later reread.

- [Ownership paths](#ownership-paths) and [direct access by subsystem](#direct-access-by-subsystem) explain the main dependencies.
- [Member map](#member-map) covers all 38 fields. [Old member spellings](#old-member-spellings) covers optional code, tests and Tcl.
- [Local aliases and snapshots](#local-aliases-and-snapshots) gives the classification and worked examples.
- [Ordered modernization plan](#ordered-modernization-plan) gives independent steps and verification criteria.
- [Direct source index](#direct-source-index), [macro expansion index](#macro-expansion-index) and [local assignment index](#local-assignment-index) provide file and line references for follow-up work.
- See [STRUCTS.md](STRUCTS.md) for member lists and naming, and [MACROS.md](MACROS.md) for definition and call counts.

## Ownership paths

`db_env_create` allocates and links both handles at `src/env/env_method.c:54-87`. The public `DB_ENV` holds user configuration across opens. The library owns the private `ENV` for per-open state (`src/dbinc/env.h:39-49`). Follow the actual declared type even when the local variable is named `dbenv` or `env`.

```text
DB_ENV.env ──► ENV.env_dbenv ──► DB_ENV
DB.env, DBC.env, DB_MPOOLFILE.env ──► ENV
ENV.env_reginfo ──► REGINFO.primary ──► REGENV
ENV.env_lg_handle ──► DB_LOG.reginfo.primary ──► LOG
ENV.env_lk_handle ──► DB_LOCKTAB.reginfo.primary ──► DB_LOCKREGION
ENV.env_tx_handle ──► DB_TXNMGR.reginfo.primary ──► DB_TXNREGION
ENV.env_mutex_handle ──► DB_MUTEXMGR.reginfo.primary ──► DB_MUTEXREGION
ENV.env_mp_handle ──► DB_MPOOL.reginfo[i].primary ──► MPOOL
ENV.env_rep_handle ──► DB_REP.region ──► REP
DB.mpf ──► DB_MPOOLFILE.mfp ──► MPOOLFILE
```

`DB_ENV.env`, `DB.env` and `DBC.env` are incoming references. Following them to a private field adds an ENV access. See `src/db.h:2248,1411,1978`. `REGINFO` is a process mapping descriptor (`src/dbinc/region.h:263`). Follow its `primary` as the appropriate type only after the owner has set it. `DB_MPOOL.reginfo` is an array, while DB_LOG and DB_TXNMGR embed a REGINFO. `DB_REP.region` is already a REP pointer. A non-null DB_REP does not guarantee attachment.

| Boundary | Evidence and implication |
|---|---|
| Handle publication and teardown | `src/txn/txn_region.c:30-58` resolves the shared primary, installs the process mutex, publishes `env_tx_handle` and clears it on failure. Compare the assignments in `src/lock/lock_region.c:88,134,435`, `src/log/log.c:72,168,268,933`, `src/mp/mp_region.c:153,181,574`, `src/mutex/mut_region.c:93,99,176,264` and `src/rep/rep_method.c:71,89`. Preserve null transitions and failure cleanup. |
| Configuration, callbacks and allocation | `src/env/env_method.c:624,661` and `src/crypto/crypto.c:137` set or clear the cipher link. `src/env/env_backup.c:20-29` allocates through the handle address. `src/env/env_open.c:650-654` frees and clears home and backup storage. Keep public settings distinct from private state. |
| DB and file lists | `src/db/db_method.c:150-157` links a DB and increments the reference count. `src/db/db.c:703-705,947` decrements it and unlinks a handle. `src/os/os_handle.c:35,147` uses the file list. Preserve mutex boundaries and separate queue tokens. |
| Cross-subsystem write through a handle | `src/env/env_recover.c:89-91` changes DB_LOG and DB_TXNREGION state. `src/txn/txn.c:1912-1913,2138-2140` changes DB_REP or DB_LOG flags. These expressions read the ENV pointer slot while updating a different object. |
| Shared pool and transactions | `src/mp/mp_mvcc.c:41` derives an offset through the transaction mapping. `src/dbinc/mp.h:343-378` selects a mapping and may acquire a bucket latch. Preserve the mapping base, unlock path and lifetime. |
| Replication state | `src/rep/rep_stat.c:218-231,233-270` moves through DB_REP and DB_LOG into REP and LOG. The per-process DB_REP flags at `src/dbinc/rep.h:829` differ from shared REP flags at line 557. Preserve clientdb-before-region lock ordering described at lines 738–773. |
| Recovery and user copy | The dispatch table is populated at `src/env/env_recover.c:815` onward and released at `src/env/env_open.c:848-856`. The five `dbt_usercopy` references include callback invocation in `src/common/dbt.c:26`, `src/db/db_overflow.c:190`, `src/db/db_ret.c:230`, `src/heap/heap.c:2513` and reporting at `src/env/env_stat.c:407`. |

### Header dependencies

All 269 library .c files directly include `db_int.h`. Of them, 225 contain a spelling matching `ENV *` outside directives (2,129 matches, including parameters, local declarations and casts). Only `src/db_int.h:726` includes `dbinc/env.h` directly. The public declarations, pointer and offset queues and hash-head typedef are introduced at `src/db_int.h:38-41,76`. The shared header later brings in globals, clock, debug, region, mutex, replication and OS declarations at lines 948–959. In the .c manifest there are 100 direct includes of `dbinc/mp.h`, 96 of `dbinc/txn.h`, 80 of `dbinc/lock.h`, 73 of `dbinc/db_am.h`, 37 of `dbinc/log.h` and zero of `dbinc/rep.h` or `dbinc/region.h`.

This order affects typed replacements. A macro at `src/db_int.h:550` can use `DB_REP.region` at expansion time, before which the translation unit has seen the type. A function body in the same location needs complete definitions at its declaration. `ENV` is defined later, and `DB_REP` only at `src/dbinc/rep.h:774`. Move such a predicate only to a point where its inputs are already complete. Avoid a new include cycle. A callback signature can legitimately retain ENV even when one implementation does little with it.

## Direct access by subsystem

The library is the 268 files in `mk/sources.mk` and the selected `src/mutex/mut_tas.c` (`Makefile:117-126`, `src/db_config.h:32`). “Outside” means a consumer directory other than `src/env/`. A subsystem reading its own handle through ENV still crosses that structure boundary. The table counts each written `->member` or `.member` occurrence once, including direct expressions in macro arguments and conditional source. It excludes definitions in replacement lists, selector tokens and old spellings. A chain such as `env->env_lg_handle->reginfo.primary` contributes one ENV access.

**Update** counts an assignment, compound assignment or increment/decrement on the ENV slot itself. **Address** marks an explicit address of that slot. Other occurrences include reads, tests, field traversal, unevaluated operands and arguments that may be suppressed by a macro. Address-taking can mutate the slot. These syntactic categories alone cannot establish read and write effects. **Hidden** counts distinct debug expansion locations for private member references generated by macros. **Aliases** is the subset of pointer bindings ending at an ENV member described below. Both overlap the source and are separate measures.

| src directory | Library files | Direct files | Direct sites | Fields | Update | Address | Hidden | Aliases ||---|---|---|---|---|---|---|---|---|
| `env` | 14 | 11 | 250 | 33 | 27 | 57 | 80 | 42 |
| `rep` | 11 | 10 | 236 | 10 | 2 | 2 | 557 | 169 |
| `repmgr` | 13 | 10 | 168 | 4 | 0 | 0 | 118 | 146 |
| `mp` | 16 | 16 | 124 | 10 | 3 | 0 | 144 | 68 |
| `lock` | 10 | 9 | 99 | 6 | 3 | 0 | 99 | 38 |
| `txn` | 11 | 9 | 95 | 8 | 3 | 1 | 137 | 35 |
| `log` | 13 | 10 | 86 | 7 | 4 | 0 | 138 | 42 |
| `db` | 38 | 16 | 74 | 17 | 2 | 5 | 210 | 9 |
| `os` | 38 | 17 | 43 | 6 | 0 | 2 | 11 | 7 |
| `mutex` | 8 | 7 | 37 | 2 | 4 | 0 | 57 | 23 |
| `crypto` | 5 | 3 | 36 | 6 | 4 | 2 | 7 | 9 |
| `dbreg` | 6 | 4 | 30 | 4 | 0 | 0 | 14 | 27 |
| `xa` | 2 | 2 | 24 | 4 | 4 | 0 | 12 | 6 |
| `common` | 16 | 3 | 15 | 5 | 0 | 0 | 10 | 4 |
| `qam` | 11 | 3 | 4 | 2 | 0 | 0 | 9 | 0 |
| `hash` | 16 | 1 | 3 | 2 | 0 | 0 | 39 | 0 |
| `heap` | 11 | 2 | 2 | 2 | 0 | 0 | 23 | 0 |
| `btree` | 21 | 1 | 1 | 1 | 0 | 0 | 62 | 0 |
| `fileops` | 5 | 1 | 1 | 1 | 0 | 0 | 26 | 0 |
| `hmac` | 2 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `sequence` | 2 | 0 | 0 | 0 | 0 | 0 | 14 | 0 |
| All | 269 | 135 | 1328 | 37 | 56 | 69 | 1767 | 625 |

The largest non-env files are `src/rep/rep_method.c` (53), `src/rep/rep_util.c` (50), `src/rep/rep_backup.c` (41), `src/repmgr/repmgr_util.c` (37), `src/repmgr/repmgr_method.c` (36), `src/mp/mp_method.c` (34) and `src/txn/txn.c` (33). In contrast, the sequence directory has hidden accesses without direct member spellings. Prioritize a single operating path or field in one file over a directory-wide rewrite.

## Member map

Definitions are in `src/dbinc/env.h`. **C** is the direct library count. **Out** is its subset outside src/env. The **C consumers** column shows directory counts. **Header/Tcl** are additional direct accesses. **Bodies** counts occurrences inside macro replacement text regardless of build mode. **Expanded** counts distinct debug library invocation locations per field where the member name originates in macro expansion. One invocation may produce several fields or use one field multiple times.

| Field | Line | C | Out | C consumers | Header/Tcl | Bodies | Expanded |
|---|---|---|---|---|---|---|---|
| `env_dbenv` | 49 | 225 | 203 | os 27, mp 26, rep 25, env 22, db 21, lock 20, mutex 17, txn 16, xa 15, log 10, repmgr 8, common 7, crypto 4, qam 3, hash 2, dbreg 1, fileops 1 | 0/0 | 15 | 525 |
| `env_mtx_env` | 55 | 9 | 4 | env 5, os 4 | 0/0 | 0 | 0 |
| `env_db_home` | 65 | 19 | 12 | db 7, env 7, rep 4, log 1 | 0/0 | 0 | 0 |
| `env_open_flags` | 66 | 7 | 0 | env 7 | 0/0 | 0 | 0 |
| `env_db_mode` | 67 | 17 | 14 | os 8, env 3, mp 3, rep 2, log 1 | 0/0 | 0 | 0 |
| `env_pid_cache` | 69 | 3 | 1 | env 2, os 1 | 0/0 | 0 | 0 |
| `env_lockfhp` | 71 | 19 | 0 | env 19 | 0/0 | 0 | 0 |
| `env_lref` | 73 | 7 | 3 | env 4, db 3 | 0/0 | 0 | 0 |
| `env_recover_dtab` | 75 | 50 | 3 | env 47, rep 2, txn 1 | 0/0 | 0 | 0 |
| `env_dir_mode` | 77 | 5 | 3 | common 2, env 2, os 1 | 0/0 | 0 | 0 |
| `env_data_len` | 80 | 5 | 2 | env 3, db 2 | 0/0 | 0 | 0 |
| `env_thr_nbucket` | 83 | 11 | 1 | env 10, mp 1 | 0/0 | 0 | 0 |
| `env_thr_hashtab` | 84 | 12 | 2 | env 10, lock 1, mp 1 | 0/0 | 2 | 191 |
| `env_mtx_dblist` | 90 | 14 | 11 | db 11, env 3 | 0/0 | 0 | 0 |
| `env_db_ref` | 91 | 5 | 2 | env 3, db 2 | 0/0 | 0 | 0 |
| `env_dblist` | 92 | 8 | 4 | db 4, env 4 | 0/0 | 0 | 0 |
| `env_fdlist` | 98 | 7 | 2 | env 5, os 2 | 0/0 | 0 | 0 |
| `env_mtx_mt` | 100 | 6 | 3 | crypto 3, env 3 | 0/0 | 0 | 0 |
| `env_mti` | 101 | 6 | 6 | crypto 6 | 0/0 | 0 | 0 |
| `env_mt` | 102 | 18 | 16 | crypto 16, env 2 | 0/0 | 0 | 0 |
| `env_crypto_handle` | 104 | 27 | 22 | log 8, db 5, env 5, crypto 4, btree 1, hash 1, heap 1, qam 1, txn 1 | 0/0 | 1 | 44 |
| `env_lk_handle` | 105 | 93 | 84 | lock 71, env 9, txn 9, db 3, mp 1 | 0/0 | 4 | 170 |
| `env_lg_handle` | 106 | 164 | 153 | log 61, rep 47, dbreg 27, env 11, txn 11, db 4, mp 2, lock 1 | 0/0 | 4 | 170 |
| `env_mp_handle` | 107 | 81 | 79 | mp 79, env 2 | 0/0 | 5 | 66 |
| `env_mutex_handle` | 108 | 21 | 20 | mutex 20, env 1 | 0/0 | 5 | 64 |
| `env_rep_handle` | 109 | 282 | 281 | repmgr 149, rep 119, txn 8, log 2, common 1, db 1, dbreg 1, env 1 | 0/0 | 26 | 640 |
| `env_tx_handle` | 110 | 61 | 52 | txn 40, env 9, lock 3, rep 3, mp 2, xa 2, db 1, dbreg 1 | 0/0 | 5 | 146 |
| `env_backup_handle` | 112 | 13 | 4 | env 9, mp 3, db 1 | 0/0 | 0 | 0 |
| `env_xa_rmid` | 117 | 3 | 3 | xa 3 | 0/0 | 0 | 0 |
| `env_xa_ref` | 118 | 4 | 4 | xa 4 | 0/0 | 0 | 0 |
| `links` | 120 | 0 | 0 | — | 0/0 | 0 | 0 |
| `dbt_usercopy` | 125 | 5 | 4 | db 2, common 1, env 1, heap 1 | 0/0 | 0 | 0 |
| `log_verify_wrap` | 128 | 1 | 0 | env 1 | 0/0 | 0 | 0 |
| `env_reginfo` | 132 | 109 | 72 | env 37, rep 32, repmgr 9, txn 9, mp 6, common 4, crypto 3, db 3, lock 3, log 3 | 0/0 | 2 | 215 |
| `test_abort` | 146 | 4 | 3 | repmgr 2, env 1, rep 1 | 0/6 | 5 | 0 |
| `test_check` | 147 | 4 | 3 | db 2, env 1, rep 1 | 0/1 | 0 | 0 |
| `test_copy` | 148 | 1 | 0 | env 1 | 0/1 | 2 | 0 |
| `flags` | 162 | 2 | 2 | db 2 | 4/0 | 0 | 0 |
| Total | 38 | 1328 | 1078 |  | 4/8 | 76 | 2231 |

**Reconciliation.** The 1,328 C sites, four inline-header uses and eight Tcl uses give **1,340** ordinary direct occurrences. There are **76** additional field tokens in **58** macro bodies (70 in headers and six in .c). No other current direct ENV fields were found in the tracked C corpus. Of the 1,328 C sites, 1,321 resolved to the actual `struct __env` in the GNU17 debug AST. Seven lexical-only locations involve configuration, a disabled macro argument or a diagnostic branch. They are `src/db/db_iface.c:434`, `src/db/db_truncate.c:60`, `src/lock/lock_stat.c:257`, `src/rep/rep_backup.c:551`, `src/rep/rep_record.c:1720` and `src/repmgr/repmgr_msg.c:322,327`. The Tcl references are source-checked separately.

**Sixteen field arguments** are outside those counts. `ENV_REQUIRES_CONFIG_XX` at `src/db_int.h:582-584` substitutes a bare member in `(env)->handle->region`. Its ten `env_rep_handle` arguments occur in `src/rep/rep_elect.c:52`, `src/rep/rep_method.c:337,2048,2100`, `src/rep/rep_record.c:148`, `src/rep/rep_stat.c:88,307`, `src/repmgr/repmgr_method.c:77` and `src/repmgr/repmgr_stat.c:29,79`. The six `ENV.links` arguments in `src/xa/xa_map.c:36,40,41,86,96,102` are pointer queue selectors. `links` has no literal direct access. The shared `links` on line 68 is a different type.

### Flag ownership

The following are distinct source positions in the 269 library .c files where debug-mode libclang resolved a literal field token to its declaring type. Macro-generated field names, header helper bodies, disabled arguments, field offsets and unevaluated preprocessor arms are outside this measure. These are lower bounds for a rename. `DB.flags2` has no such .c references and is accessed in the typed helpers at `src/db_int.h:215,220,225`.

| Owner | Resolved .c tokens | Files | Example or boundary |
|---|---|---|---|
| `ENV` | 2 | 1 | Two separate ENV_DBLOCAL tests in __db_associate_arg · `src/db/db_iface.c:179` |
| `DB_BACKUP` | 0 | 0 | dbb_flags helpers in src/dbinc/env.h:23-35 |
| `DB_FH` | 3 | 3 | Two assertions and a diagnostic print · `src/env/env_stat.c:563` |
| `DB_MUTEX` | 0 | 0 | Atomic helpers in src/dbinc/mutex_int.h:177-199 |
| `BH` | 132 | 10 | Additional disabled argument at src/mp/mp_fget.c:1099 · `src/mp/mp_alloc.c:371` |
| `DB` | 490 | 57 | First flags word · `src/btree/bt_compact.c:586` |
| `DBC` | 222 | 25 | Public cursor flags · `src/btree/bt_compact.c:772` |
| `DB_ENV` | 83 | 33 | Public environment flags · `src/db/db.c:632` |
| `DB_TXN` | 97 | 17 | Transaction handle flags · `src/btree/bt_open.c:325` |
| `DB_REP` | 10 | 5 | Process replication flags · `src/rep/rep_record.c:1955` |
| `REP` | 113 | 12 | Shared replication flags · `src/common/db_err.c:742` |

- `src/dbinc/env.h:165-182` supplies four accessors. Direct library C call spellings are `env_get_flags` 3, `env_isset_flags` 102, `env_set_flags` 12 and `env_clear_flags` 4. The remaining two `f_isset` calls at `src/db/db_iface.c:179` traverse different DBs. Preserve the distinct handles and short-circuit order.
- `DB_FH.flags` is eight bits. `src/os/os_stat.c:51` and `src/os/os_map.c:360` bypass `fh_isset_flags` in assertions. `src/env/env_stat.c:563` prints the whole word. A mask test does not express this last operation. Check `src/dbinc/os.h:147-158` before adding a whole-word reader. `DB_MUTEX.flags` has separate layout uses in `src/mutex/mut_alloc.c:139,272`.
- **BH audit.** The 132 resolved .c occurrences break down as follows. One more spelling at `src/mp/mp_fget.c:1099` is in an argument of the optional protection macro. The header adds the two exclusive helpers and `IS_DIRTY` at `src/dbinc/mp.h:776,785,809`. The underlying field is `u_int16_t` at line 639.
  - `src/mp/mp_fget.c` · 61 at 364, 382×2, 394, 431, 490, 491, 503, 512, 513, 514, 529, 531, 533, 541, 563, 567, 578, 580, 597, 602, 619, 676, 771, 775, 790, 823, 839, 881, 894×2, 897×2, 913, 941×2, 960×2, 961×2, 962, 963, 978×2, 985, 1004, 1006, 1008, 1009, 1043, 1059, 1061, 1065, 1069, 1075, 1080, 1110, 1186, 1197, 1300, 1303
  - `src/mp/mp_bh.c` · 16 at 217, 218×2, 219, 222, 278, 303, 310, 361, 362, 420, 423, 424, 430, 432, 756
  - `src/mp/mp_mvcc.c` · 12 at 176×2, 178, 245, 353, 356×2, 360, 374, 408, 519, 521
  - `src/mp/mp_resize.c` · 9 at 152, 184, 206, 243, 256×2, 290, 293, 294
  - `src/mp/mp_alloc.c` · 8 at 371, 526, 561, 589, 599, 602, 822, 862
  - `src/mp/mp_fset.c` · 8 at 46, 47, 108, 112, 117, 127, 143, 145
  - `src/mp/mp_fput.c` · 7 at 114, 186×2, 202, 208, 265, 277
  - `src/mp/mp_sync.c` · 5 at 393, 543, 554, 597, 630
  - `src/mp/mp_region.c` · 3 at 502, 505, 507
  - `src/mp/mp_stat.c` · 3 at 638, 639, 645

- **Separate synchronization review.** `REP.flags` is still plain uint32_t. The writer sets REP_F_START_CALLED under the region mutex at `src/rep/rep_method.c:890-892`. `__rep_stat` reads roles at `src/rep/rep_stat.c:257-270` after copying election state. A getter alone does not address the race described in TODO.md. Keep live fields separate from the counter snapshot at lines 109–131. Audit the different copy/clear of `mstat` in `src/repmgr/repmgr_stat.c:48-61` separately. No concurrency result is claimed here.

## Old member spellings

An additional targeted search found **35** old-name selections in **18 files**. These are migration hazards, excluded from current-field counts. Search for a complete `env` receiver token, optionally parenthesized or at the end of a chain, and the pre-prefix name. Review the declared type. For example, the benchmark `struct xe_env` at `test/bench/xe_engine.h:133` really has `dbenv`. An unanchored suffix replacement would damage it. The rows below are a bounded audit of this spelling pattern. They do not assert that every optional build was attempted.

| File and lines | Old → declared name | Sites | Check |
|---|---|---|---|
| `lang/tcl/tcl_env.c:1829×2` | `db_home → env_db_home` | 2 | Tcl binding |
| `lang/tcl/tcl_env.c:438` | `lk_handle → env_lk_handle` | 1 | Tcl binding |
| `lang/tcl/tcl_rep.c:564` | `reginfo → env_reginfo` | 1 | Tcl binding |
| `src/common/crypto_stub.c:28` | `reginfo → env_reginfo` | 1 | Unselected stub |
| `src/db/db.c:1386` | `mp_handle → env_mp_handle` | 1 | CONFIG_TEST, line 1371 |
| `src/dbinc/mutex.h:111, 122×2, 133` | `dbenv → env_dbenv` | 4 | Non-hybrid branch at line 92 |
| `src/dbinc/mutex_int.h:231` | `dbenv → env_dbenv` | 1 | MUTEX_IS_BUSY replacement list |
| `src/mp/mp_fset.c:124` | `mp_handle → env_mp_handle` | 1 | DIAG_MVCC at line 123 |
| `src/mutex/mut_fcntl.c:44, 184` | `dbenv → env_dbenv` | 2 | Unselected backend |
| `src/mutex/mut_fcntl.c:108, 121` | `lockfhp → env_lockfhp` | 2 | Unselected backend |
| `src/mutex/mut_pthread.c:252, 351` | `dbenv → env_dbenv` | 2 | Non-hybrid paths at lines 235 and 339 |
| `src/mutex/mut_stat.c:577×2, 578` | `reginfo → env_reginfo` | 3 | DB_REGENV_PROF at line 533 |
| `src/rep/rep_util.c:396` | `dbenv → env_dbenv` | 1 | REP_DIAGNOSTIC at line 395 |
| `src/repmgr/repmgr_net.c:1716, 1788` | `dbenv → env_dbenv` | 2 | CONFIG_TEST at line 1682 |
| `test/bench/opt_deadpin.c:149` | `mp_handle → env_mp_handle` | 1 | Standalone test or probe |
| `test/bench/opt_deadpin.c:220` | `reginfo → env_reginfo` | 1 | Standalone test or probe |
| `test/bench/opt_deadpin.c:84` | `thr_hashtab → env_thr_hashtab` | 1 | Standalone test or probe |
| `test/bench/opt_deadpin.c:86` | `thr_nbucket → env_thr_nbucket` | 1 | Standalone test or probe |
| `test/c/lock_order_check.c:194, 195` | `mp_handle → env_mp_handle` | 2 | Standalone test or probe |
| `test/c/s5_proof.c:111` | `dbenv → env_dbenv` | 1 | Standalone test or probe |
| `test/c/s5_proof.c:112` | `lk_handle → env_lk_handle` | 1 | Standalone test or probe |
| `test/db/s3_mpool_counters.c:46` | `mp_handle → env_mp_handle` | 1 | Standalone test or probe |
| `test/db/s4_mvcc_mtx_reuse.c:73` | `tx_handle → env_tx_handle` | 1 | Standalone test or probe |
| `test/db/s7_stat_truth.c:104` | `lk_handle → env_lk_handle` | 1 | Standalone test or probe |

The 5 unselected .c and 11 standalone test references were also reported as missing members by the parser. A token in a disabled branch or an unexpanded macro can survive both ordinary build modes. Check Tcl and the optional modes explicitly. The one-field `pbt_env` at `test/pbt/pbt_lsn.c:59-74` is a stand-in. `LOG_SWAPPED` now calls `env_isset_flags` at `src/dbinc/db_swap.h:247`. The local `f_isset` stub and comments do not establish compatibility with that helper.

## Local aliases and snapshots

A binding such as `dblp = env->env_lg_handle` copies a pointer. It does not transfer ownership or copy the DB_LOG. Removing it can still change which pointer gets read if the handle changes, or when an argument is evaluated. Retain useful typed pointers at a cast, a lifetime boundary or a long sequence of operations. A caller that already has the final typed input often needs no new function.

### Classification and limits

The local assignment index covers **3,510 simple member assignments or initializers to 3,310 local declarations in 184 library C files**. Resolve the local declaration and its uses by AST location in debug mode. Accept a plain identifier on the left and a member chain rooted at an identifier on the right, optionally with a simple cast, parentheses or address-of, terminating at a semicolon. Exclude stores through a dereferenced local, calls, indexing, arithmetic, complex control expressions, output parameters, macro-only source and unselected files. Count assignment sites, including repeated assignments to one declaration. The screen is deliberately narrower than a general data-flow analysis.

| Index code | Sites | Distinct locals | Interpretation |
|---|---|---|---|
| P | 2613 | 2613 | One visible pointer or address binding. No other detected write to the variable or explicit address escape. Candidate alias, including pointers to subobjects. |
| V | 193 | 193 | Single value copy, including scalar and aggregate snapshots. Retain the read point until reviewed. |
| W | 704 | 504 | Multiple writes, increment/decrement or address taken. Includes working variables, output slots and deliberate refreshes. Inspect control flow. |

This is a review classification. A single syntactic assignment may execute on each loop iteration. A pointer can intentionally capture a value for later use. Macro expansion, callbacks and writes through other pointers can change the object. Neither P nor V is an automatic edit list.

**625** P bindings end at an ENV field. Of these, 233 have only one other visible reference position. In the full set of 625, 61 also have an AST reference with no matching local identifier at the spelling location, a warning about implicit macro uses. The stricter shortlist contains 154 bindings with one explicit trailing arrow use on the next physical line and no such unmatched reference. Treat even that subset as candidates for inspection.

| ENV field | P bindings | Local spellings | Next-line shortlist | First binding |
|---|---|---|---|---|
| `env_rep_handle` | 238 | `db_rep` 238 | 61 | `src/common/db_err.c:699` |
| `env_lg_handle` | 98 | `dblp` 98 | 45 | `src/dbreg/dbreg.c:99` |
| `env_dbenv` | 90 | `dbenv` 90 | 1 | `src/common/db_err.c:110` |
| `env_reginfo` | 59 | `infop` 55, `reginfo` 3, `envinfo` 1 | 13 | `src/crypto/crypto.c:32` |
| `env_mpandle` | 51 | `dbmp` 51 | 16 | `src/env/env_stat.c:477` |
| `env_lk_handle` | 33 | `lt` 33 | 5 | `src/lock/lock.c:185` |
| `env_tx_handle` | 21 | `mgr` 21 | 9 | `src/rep/rep_backup.c:2644` |
| `env_crypto_handle` | 16 | `db_cipher` 16 | 0 | `src/crypto/crypto.c:34` |
| `env_mutex_handle` | 9 | `mtxmgr` 9 | 4 | `src/mutex/mut_alloc.c:64` |
| `env_backup_handle` | 8 | `backup` 8 | 0 | `src/db/db_backup.c:189` |
| `env_thr_hashtab` | 2 | `htab` 2 | 0 | `src/env/env_failchk.c:325` |

### Examples to inspect before editing

| Kind | References | Decision |
|---|---|---|
| Intermediate handle | `__log_set_lg_filemode`, `src/log/log_method.c:95-115` | `dblp` only leads to `lp`. Consider `lp = env->env_lg_handle->reginfo.primary` at the same point after LOGGING_ON. Keep the locked write and the unopened dbenv fallback. |
| Intermediate handle | `__lock_get_env_timeout`, `src/lock/lock_method.c:397-431` | `lt` only supplies `region` at 411–412. Preserve configuration checks, entry, region lock and the distinct dbenv values used before open. |
| Three ownership paths | `__txn_checkpoint`, `src/txn/txn_chkpt.c:114-153` | `dblp → lp`, `mgr → region` and `infop → renv` describe three different mappings. Review one middle pointer at a time. Keep the client fast path, checkpoint mutex and the separate `msg_lsn` copy. |
| Registry to logging | `__dbreg_new_id`, `src/dbreg/dbreg.c:244-266` | `env = dbp->env`, `dblp = env->env_lg_handle`, `lp = dblp->reginfo.primary`. The single-use handle is the candidate. Retain the typed LOG and FNAME pointers. |
| Macro captures a local | `__repmgr_is_server`, `src/repmgr/repmgr_util.c:93-94` | `SITE_FROM_EID` uses the unpassed `db_rep` at `src/dbinc/repmgr.h:433`. Removing it on the strength of the visible argument would break expansion. |
| Same name, different types | `src/btree/bt_compact.c:62,71,725,1255,1626,2404` and `src/mp/mp_fput.c:92` | Five P bindings called `dbmp` refer to DB_MPOOLFILE in the first file, while 51 P bindings of that spelling across the library refer to DB_MPOOL. Prefer the established file-handle spelling `dbmfp` in a narrow rename if unambiguous. |
| Typed cursor view | `__bam_compact_dups`, `src/btree/bt_compact.c:76` | Keep the typed `BTREE_CURSOR *cp` when it makes the access-method-specific tail visible. There are 173 P bindings from `dbc->internal` across seven target types, including 82 BTREE_CURSOR and 53 HASH_CURSOR. |
| Restoration snapshot | `src/env/env_open.c:117,173-193,859` and `src/db/db_cam.c:2331,2382` | `orig_flags` captures public DB_ENV state before opening and `save_pkey_flags` saves DBT state. A live reread cannot restore the earlier word. |
| Optimistic snapshot | `__memp_fget_opt`, `src/mp/mp_fget.c:1298,1326-1340` | `gen` must be the earlier value compared after pin publication and a fence. Keep page identity, mapping and generation validation together. |
| Replication snapshot | `__rep_resend_req`, `src/rep/rep_record.c:2082-2107` | `repflags` and `sync_state` are copied by value. `lsn` is copied under mtx_clientdb, then used after unlock. Preserve sampling times and separately audit consistency. |
| Independent result | `__log_name`, `src/log/log_put.c:1594-1604` | `mode` selects environment default or log-specific mode. `flags` is adjusted in one branch. Neither is a redundant alias. |
| Reacquisition and output | `src/env/env_open.c:995,1161` and `src/db/db_method.c:137-151` | `infop` is fetched again in the attach path. `dbenv` can be returned by db_env_create or read from an existing ENV. Inspect both paths. |
| Owned result | `__rep_stat`, `src/rep/rep_stat.c:218-231` | `stats` is separately allocated output. `rep` and `lp` are views of shared state. Do not alias the public result to the shared counters. |

**Recovery.** There are 59 `file_dbp = rec.dbp` bindings, distributed across `src/btree/bt_rec.c` (14), `src/db/db_rec.c` (20), `src/db/crdel_rec.c` (1), `src/hash/hash_rec.c` (15), `src/heap/heap_rec.c` (4) and `src/qam/qam_rec.c` (5). The library already contains 277 `rec.dbc`, 462 `rec.mpf` and 59 `rec.args` spellings in ordinary C. At `src/btree/bt_rec.c:159-175,202-206,448`, distinguish the typed record output, the DB_DELETED branch, the custom cursor creation and cleanup. `REC_FGET` and `REC_DIRTY` use `file_dbp` implicitly. Keep `rec.args` ownership, pointer replacement and the first-error rule in `src/dbinc/db_am.h:323-357`. Do not flatten aliases first.

### Common paths beyond ENV

| Source chain | P sites | Most frequent locals | Example |
|---|---|---|---|
| `dbp->env` | 232 | `env` 232 | `src/btree/bt_compact.c:348` |
| `dbc->dbp` | 229 | `dbp` 226, `db` 1, `sdbp` 1, `file_dbp` 1 | `src/btree/bt_compact.c:31` |
| `dbenv->env` | 182 | `env` 182 | `src/db/db_backup.c:116` |
| `dbc->internal` | 173 | `cp` 114, `hcp` 51, `orig_cp` 3, `jc` 2 | `src/btree/bt_compact.c:76` |
| `db_rep->region` | 123 | `rep` 123 | `src/common/db_err.c:718` |
| `dbp->mpf` | 118 | `mpf` 114, `dbmp` 4 | `src/btree/bt_compact.c:71` |
| `dblp->reginfo.primary` | 96 | `lp` 95, `lg` 1 | `src/dbreg/dbreg.c:111` |
| `rec.dbp` | 59 | `file_dbp` 59 | `src/btree/bt_rec.c:162` |
| `infop->primary` | 50 | `renv` 39, `c_mp` 9, `lp` 1, `mp` 1 | `src/crypto/crypto.c:33` |
| `dbp->bt_internal` | 46 | `t` 41, `bt` 5 | `src/btree/bt_compact.c:463` |
| `lt->reginfo.primary` | 36 | `region` 33, `lrp` 3 | `src/lock/lock.c:318` |
| `dbmfp->env` | 26 | `env` 26 | `src/mp/mp_bh.c:212` |
| `dbp->q_internal` | 23 | `qp` 12, `t` 6, `q` 5 | `src/btree/bt_method.c:160` |
| `dbp->h_internal` | 22 | `hashp` 13, `t` 5, `ht` 2, `h` 1 | `src/db/db_compact.c:974` |
| `mgr->reginfo.primary` | 22 | `region` 22 | `src/rep/rep_backup.c:2645` |
| `dbc->env` | 20 | `env` 20 | `src/btree/bt_compress.c:828` |
| `dbmfp->mfp` | 19 | `mfp` 19 | `src/mp/mp_bh.c:213` |
| `dbmp->env` | 18 | `env` 18 | `src/mp/mp_alloc.c:50` |
| `dbp->heap_internal` | 13 | `h` 12, `hp` 1 | `src/db/db_pr.c:194` |
| `dblp->env` | 13 | `env` 13 | `src/dbreg/dbreg_util.c:438` |

## Ordered modernization plan

Each row is a boundary for review and verification. Where a row calls for repetition, change one file, type or predicate per iteration. Keep existing headers and ordinary C names. Do not introduce a generic access layer, a second field spelling, a list framework, or a new ownership model. Keep project release policy, public source contracts, formats and algorithms unchanged.

| Order | Small change | Completion check |
|---|---|---|
| 0 | Re-resolve lts, compare to this SHA, check the diff and capture compiler warnings, CuTest exits and layout baselines. Check supported optional modes separately. | Establish the actual starting results. In particular record the outcome of TestChannelFeature, the assertion callback and any sanitizer failure. |
| 1 | Follow TODO.md’s BH priority. In `src/dbinc/mp.h` add only needed typed 16-bit operations and migrate the two exclusive helpers first. | Inspect set → generation → fence and fence → generation → clear at lines 774–785. Check matching-bit returns, mask width, exclusive transitions, sizeof and offsets. |
| 2 | Migrate one BH caller file at a time. Start with `mp_region.c` or `mp_stat.c`, then the larger files. Keep the all-bits test separate. Treat assignments in `mp_fget.c:676,823,1004-1006` and `mp_resize.c:256` as replacements, never OR. | Recount the field tokens including the diagnostic arm. Test dirty/exclusive combinations, freeze/thaw, resize, pin/revalidate and eviction. Do not change the generation protocol. |
| 3 | Use the existing ENV test helper at the two DB-local checks. In a separate step move DB_FH assertion reads to the existing byte-width helper. Decide on the diagnostic whole-word read separately. | Test same and different environments with local and nonlocal DBs, plus ordinary file open/map/stat and flag display. Confirm no direct private ENV.flags C tokens remain. |
| 4 | Repair one group of stale references per optional mode or test harness. Start with the exact ENV field in the affected source. | Parse or compile the actual branch. Check CONFIG_TEST, DIAG_MVCC, non-hybrid, Tcl and the named standalone tests independently. Keep obsolete stubs separately scoped. |
| 5 | Finish one ENV field rename at a time with all of its users. Defer XA queue selectors to a dedicated step. Try the small DB_MPREG prefix before larger process types. | Search both arrow and dot, token arguments, initializers, offsets and tools. Verify no stale selectors for the changed type. Keep public names and structure signatures identical. Test XA map/unmap and both list representations if touched. |
| 6 | Remove one intermediate pointer in `__log_set_lg_filemode`. Repeat for `__lock_get_env_timeout` only after inspection. Leave the typed region pointer intact. | Compare open, unopened and error paths. No changed lock span, duplicate fetch, value snapshot or lifetime assumption. Test configuration getters and setters. |
| 7 | Replace one scalar predicate from MACROS.md. Start with ELECTION_MAJORITY, then IS_WRITELOCK, then page size. | Run the stated boundary cases for each. Recount exact names, including Tcl and standalone copies. Require one evaluation of side-effect-free inputs and the same result type and mask behavior. |
| 8 | Separate assertion cleanup from ordinary predicates. Keep the source-location macro and replacement callback. If removing ENV, update the declaration, definition and callers together with a deliberate default reporting policy. | Exercise a callback that returns, default failure in a separate process, diagnostic-off argument suppression, CuTest failure accounting and both compiler modes. Only then remove provably redundant ENV parameters bottom-up. |
| 9 | Convert one REC_FGET site with explicit continuation handling, then one handler at a time. Convert REC_DIRTY separately. Leave queue-specific probes separate. | Match DB_PAGE_NOTFOUND, __db_pgerr, first-error preservation, undo/redo, DB_DELETED, cursor closure and record disposal. Check the 36 fetch and 195 dirty calls independently. |
| 10 | Once each handler has no implicit `file_dbp` consumers, remove its redundant binding. Keep typed `argp` and borrowed cursor views where needed. | Account for all 59 assignments and real file_dbp parameters. Check custom cursor paths and recovery failure injection. |
| 11 | Continue process-handle naming one type at a time. Separate header moves from naming changes. Audit shared types and their consumers before any such rename. | Compare signatures, offsets and alignment on both compilers, plus multiprocess attach and reopen. Preserve list tokens, relative offsets and common cursor fields. No bulk edits to public, log, wire or page structures. |

**Parallel concern for scheduling.** The recorded replication race warrants its own focused reproduction and review before touching REP state or declaring a release ready. It does not require waiting for the naming work. Likewise, a BH accessor migration alone establishes no race-freedom for `gen`, `wired`, live page bytes, counters or AIO completion. Preserve existing memory orders, publication and lock order during every mechanical step.

### Checks for future sessions

The following commands are for a future change in the project’s designated build environment. They were not run for this documentation analysis. Recheck each result and compare against the same baseline. GNU Make builds the C library, CuTest and tuner. Its check recipe at `Makefile:159-166` runs CuTest. It does not run Tcl, the standalone programs or the full sanitizer and multiprocess matrix as part of a single debug check.

```sh
(
    git ls-remote origin refs/heads/lts
    git rev-parse HEAD
    git status --short
    git diff --check
    git grep -n -w env_reandle -- '*.c' '*.h' '*.incl'
    git grep -n -w file_dbp -- '*.c' '*.h' '*.incl'
)
```

```sh
(
    set -e
    CC=gcc sh tools/env_sig_print.sh
    CC=clang sh tools/env_sig_print.sh
    make -k check-gcc_debug check-clang_debug
    make -k check-gcc_release check-clang_release
)
```

For a failed stage, record the actual exit and run independent checks separately. Use the relevant `check-clang_asan`, `check-clang_ubsan` and `check-clang_tsan` targets, real process-sharing and ARM64 checks as appropriate. For manual tests inspect `test/c/suites/TestQueue.c`, `test/bench/bh_layout.c`, `test/bench/pshared_attach_probe.c`, `test/db/recd_handlers.c`, `test/db/recd_compact.c` and `test/MANIFEST`. Verify standalone drivers against the current layout first. Avoid assuming a historical script works under GNU Make. Never discard user databases or logs to reset a region.

Use cscope’s symbol search for the exact field, macro and local declaration. Search raw field tokens as well as arrow expressions. Scope a proposed edit to the declared type and enclosing function, inspect all macro arguments and casts, then repeat the search. Legacy `.in` files, comments, test doubles and hand-maintained `src/dbinc_auto` headers have different roles. Do not regenerate headers.

## Direct source index

The index below covers all **1,340** direct occurrences. File paths are relative to the root. A multiplier is multiple occurrences on the same physical line. **U** is a syntactic update to the ENV slot, **A** explicit address-taking, and **Other** covers the remaining selections. An example function is the first matching typed access in that file for the field. A dash means the field was only identified lexically there.

### `env_dbenv` · 225

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/common/db_err.c` | `__env_panic_msg` | — | — | 110, 135, 303, 319, 334, 440, 791 |
| `src/crypto/aes_method.c` | `__aes_init` | — | — | 195 |
| `src/crypto/crypto.c` | `__crypto_region_init` | — | — | 31, 120, 361 |
| `src/db/db.c` | `__env_setup` | — | — | 411, 632, 640, 706 |
| `src/db/db_am.c` | `__db_cursor_int` | — | — | 200, 324×2 |
| `src/db/db_backup.c` | `backup_data_copy` | — | — | 224, 237, 263 |
| `src/db/db_cam.c` | `__dbc_del_foreign` | — | — | 2867, 2886 |
| `src/db/db_dispatch.c` | `__db_dispatch` | — | — | 76 |
| `src/db/db_iface.c` | `__db_cursor` | — | — | 327, 334 |
| `src/db/db_meta.c` | `__db_lget` | — | — | 1135 |
| `src/db/db_method.c` | `__db_create_internal` | — | — | 144, 150 |
| `src/db/db_pr.c` | `__db_dumptree` | — | — | 89 |
| `src/db/db_setid.c` | `__env_fileid_reset` | — | — | 124 |
| `src/db/db_vrfy.c` | `__db_vrfy_getpagezero` | — | — | 410 |
| `src/dbreg/dbreg.c` | `__dbreg_failchk` | — | — | 645 |
| `src/env/env_config.c` | `__config_parse` | — | — | 327 |
| `src/env/env_failchk.c` | `__env_thread_size` | — | — | 108, 148, 178, 278, 349 |
| `src/env/env_method.c` | `db_env_create` | 79 | — | — |
| `src/env/env_name.c` | `__db_appname` | — | — | 109, 201 |
| `src/env/env_recover.c` | `__db_apprec` | — | — | 64, 760 |
| `src/env/env_region.c` | `__env_attach` | — | — | 42, 812, 1346 |
| `src/env/env_register.c` | `__envreg_register` | — | — | 121, 202, 455, 508, 572 |
| `src/env/env_stat.c` | `__env_print_dbenv_all` | — | — | 233, 373, 471 |
| `src/fileops/fop_util.c` | `__fop_read_meta` | — | — | 1070 |
| `src/hash/hash_open.c` | `__ham_new_file` | — | — | 374, 389 |
| `src/lock/lock.c` | `__loc | 450, 1053, 1864, 1911, 2466 |
| `src/lock/lock_deadlock.c` | `__lock_detect` | — | — | 151, 329, 447 |
| `src/lock/lock_failchk.c` | `__lock_failchk` | — | — | 34 |
| `src/lock/lock_id.c` | `__lock_getlocker_int` | — | — | 569×2, 776 |
| `src/lock/lock_region.c` | `__lock_open` | — | — | 58, 158, 447, 462, 485, 516 |
| `src/lock/lock_stat.c` | `__lock_dump_locker` | — | — | 509×2 |
| `src/log/log.c` | `__log_open` | — | — | 34, 186, 294, 965, 976, 997, 1019, 1146 |
| `src/log/log_method.c` | `__log_check_sizes` | — | — | 386 |
| `src/log/log_verify.c` | `__log_verify_wrap` | — | — | 395 |
| `src/mp/mp_alloc.c` | `__memp_bh_pinned` | — | — | 924 |
| `src/mp/mp_backup.c` | `__memp_backup_open` | — | — | 38, 75×2, 85, 151, 221, 234 |
| `src/mp/mp_bh.c` | `__memp_bhwrite` | — | — | 72, 332, 704, 706 |
| `src/mp/mp_fget.c` | `__memp_fget` | — | — | 1180 |
| `src/mp/mp_fopen.c` | `__memp_fopen` | — | — | 103, 297, 747 |
| `src/mp/mp_fput.c` | `__memp_fput` | — | — | 91 |
| `src/mp/mp_region.c` | `__memp_open` | — | — | 34, 175, 210, 341, 366, 412, 415, 443 |
| `src/mp/mp_resize.c` | `__memp_remove_region` | — | — | 428 |
| `src/mutex/mut_alloc.c` | `__mutex_alloc` | — | — | 29, 63 |
| `src/mutex/mut_failchk.c` | `__mut_failchk` | — | — | 32 |
| `src/mutex/mut_pthread.c` | `__db_pthread_mutex_prep` | — | — | 142, 453, 476, 556 |
| `src/mutex/mut_region.c` | `__mutex_open` | — | — | 34, 119, 277, 290, 308 |
| `src/mutex/mut_stat.c` | `__mutex_print_debug_stats` | — | — | 331 |
| `src/mutex/mut_tas.c` | `__db_tas_mutex_init` | — | — | 80, 122, 307, 446 |
| `src/os/os_dir.c` | `__os_dirlist` | — | — | 31 |
| `src/os/os_fid.c` | `__os_fileid` | — | — | 104 |
| `src/os/os_flock.c` | `__os_fdlock` | — | — | 22 |
| `src/os/os_fsync.c` | `__os_fsync` | — | — | 39 |
| `src/os/os_handle.c` | `__os_closehandle` | — | — | 137 |
| `src/os/os_map.c` | `__os_attach` | — | — | 33, 34, 222, 223, 295, 296, 319, 320, 354, 355 |
| `src/os/os_mkdir.c` | `__os_mkdir` | — | — | 21 |
| `src/os/os_open.c` | `__os_open` | — | — | 24 |
| `src/os/os_rename.c` | `__os_rename` | — | — | 21 |
| `src/os/os_rw.c` | `__os_io` | — | — | 39, 159, 227 |
| `src/os/os_seek.c` | `__os_seek` | — | — | 22 |
| `src/os/os_stat.c` | `__os_exists` | — | — | 18 |
| `src/os/os_tmpdir.c` | `__os_tmpdir` | — | — | 29 |
| `src/os/os_truncate.c` | `__os_truncate` | — | — | 22 |
| `src/os/os_uid.c` | `__os_unique_id` | — | — | 25 |
| `src/os/os_unlink.c` | `__os_unlink` | — | — | 21 |
| `src/qam/qam.c` | `__qamc_get` | — | — | 1101 |
| `src/qam/qam_files.c` | `__qam_fprobe` | — | — | 281 |
| `src/qam/qam_open.c` | `__qam_new_file` | — | — | 297 |
| `src/rep/rep_backup.c` | `__rep_find_dbs` | — | — | 217, 2919, 2922, 3092 |
| `src/rep/rep_method.c` | `__rep_start_int` | — | — | 511, 741, 885 |
| `src/rep/rep_record.c` | `__rep_do_ckp` | — | — | 1709, 1964 |
| `src/rep/rep_region.c` | `__rep_open` | — | — | 95 |
| `src/rep/rep_util.c` | `__rep_send_message` | — | — | 299, 556, 667, 767, 898, 1012, 1051, 1144, 1188, 1914, 1946, 1947, 1956, 1961×2 |
| `src/repmgr/repmgr_elect.c` | `__repmgr_elect_main` | — | — | 134, 136, 140 |
| `src/repmgr/repmgr_method.c` | `request_self` | — | — | 1599 |
| `src/repmgr/repmgr_msg.c` | `message_loop` | — | — | 127, 232 |
| `src/repmgr/repmgr_stat.c` | `__repmgr_print_sites` | — | — | 136 |
| `src/repmgr/repmgr_util.c` | `__repmgr_failchk` | — | — | 1021 |
| `src/txn/txn.c` | `__txn_begin` | — | — | 207, 462 |
| `src/txn/txn_failchk.c` | `__txn_failchk` | — | — | 30 |
| `src/txn/txn_rec.c` | `__txn_regop_recover` | — | — | 79, 80, 374, 457, 458 |
| `src/txn/txn_recover.c` | `__txn_get_prepared` | — | — | 165, 167 |
| `src/txn/txn_region.c` | `__txn_init` | — | — | 73, 362, 378, 401, 576 |
| `src/txn/txn_stat.c` | `__txn_print_stats` | — | — | 182 |
| `src/xa/xa.c` | `__xa_get_txn` | — | — | 83, 410×2, 451, 502,  835, 846, 913 |

### `env_mtx_env` · 9

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_open.c` | `__env_refresh` | — | 712, 1029 | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 374, 523, 528 |
| `src/os/os_handle.c` | `__os_openhandle` | — | — | 34, 36, 146, 148 |

### `env_db_home` · 19

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db_backup.c` | `backup_read_data_dir` | — | — | 305, 331, 333, 441, 467, 562, 641 |
| `src/env/env_method.c` | `__env_get_home` | — | — | 401 |
| `src/env/env_name.c` | `__db_fullpath` | — | — | 50 |
| `src/env/env_open.c` | `__env_config` | 651 | 406 | 405, 650 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 376 |
| `src/log/log_verify.c` | `__log_verify_pp` | — | — | 47 |
| `src/rep/rep_backup.c` | `__rep_find_dbs` | — | — | 243, 2920, 3099 |
| `src/rep/rep_util.c` | `__rep_print_message` | — | — | 2153 |

### `env_open_flags` · 7

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_config.c` | `__config_parse` | — | 569, 571 | — |
| `src/env/env_open.c` | `__env_config` | 411, 986 | — | 424, 894 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 377 |

### `env_db_mode` · 17

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_open.c` | `__env_config` | 414 | — | — |
| `src/env/env_region.c` | `__env_attach` | — | — | 100 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 378 |
| `src/log/log_put.c` | `__log_name` | — | — | 1596 |
| `src/mp/mp_mvcc.c` | `__memp_bh_freeze` | — | — | 183, 195, 389 |
| `src/os/os_map.c` | `__os_attach` | — | — | 176, 470, 474, 476, 478, 480, 482, 484 |
| `src/rep/rep_backup.c` | `__rep_write_page` | — | — | 1651, 1665 |

### `env_pid_cache` · 3

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_method.c` | `__db_env_init` | — | 360 | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 380 |
| `src/os/os_pid.c` | `__os_id` | — | — | 29 |

### `env_lockfhp` · 19

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_region.c` | `__env_attach` | 217, 513, 525, 757 | 100, 115 | 147, 187, 189, 196, 216, 497, 511, 512, 523, 524, 754, 755 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 382 |

### `env_lref` · 7

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db_am.c` | `__db_cursor_int` | — | 174 | 173, 178 |
| `src/env/env_open.c` | `__env_refresh` | 703 | — | 700, 701 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 384 |

### `env_recover_dtab` · 50

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_open.c` | `__env_refresh` | — | — | 848, 849, 850, 851, 853, 854, 855, 856 |
| `src/env/env_recover.c` | `__db_apprec` | — | 381, 422, 778, 815, 817, 819, 821, 823, 825, 827, 829, 831, 833, 894, 897, 900, 903, 907, 910, 914, 925, 931, 942, 954, 957, 960, 963, 966, 969, 980, 983, 986, 989, 993, 996 | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 386, 387, 388, 389 |
| `src/rep/rep_record.c` | `__rep_process_txn` | — | 1510, 1942 | — |
| `src/txn/txn.c` | `__txn_dispatch_undo` | — | 1927 | — |

### `env_dir_mode` · 5

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/common/mkpath.c` | `__db_mkpath` | — | — | 43, 52 |
| `src/env/env_config.c` | `__config_parse` | 499 | — `__env_set_intermediate_dir_mode` | 1063 | — | — |
| `src/os/os_open.c` | `__os_open` | — | — | 80 |

### `env_data_len` · 5

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db_pr.c` | `__db_prbytes` | — | — | 849, 850 |
| `src/env/env_method.c` | `__db_env_init` | 364, 1006 | — | 1012 |

### `env_thr_nbucket` · 11

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_failchk.c` | `__env_thread_init` | 220 | — | 245, 284, 308, 326, 367 |
| `src/env/env_method.c` | `__env_get_isalive` | — | — | 1190, 1209 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 391, 491 |
| `src/mp/mp_alloc.c` | `__memp_bh_pinned` | — | — | 929 |

### `env_thr_hashtab` · 12

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_failchk.c` | `__env_thread_init` | 184, 219 | — | 244, 275, 325, 350 |
| `src/env/env_open.c` | `__env_refresh` | — | — | 796 |
| `src/env/env_region.c` | `__env_detach` | 788 | — | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 392, 474 |
| `src/lock/lock.c` | `__lock_get_internal` | — | — | 1659 |
| `src/mp/mp_alloc.c` | `__memp_bh_pinned` | — | — | 922 |

### `env_mtx_dblist` · 14

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db.c` | `__env_setup` | — | — | 478, 516, 703, 705, 870, 897, 963, 1261, 1307 |
| `src/db/db_method.c` | `__db_create_internal` | — | — | 155, 157 |
| `src/env/env_open.c` | `__env_refresh` | — | 734, 1070 | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 394 |

### `env_db_ref` · 5

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db.c` | `__db_close` | 704 | — | — |
| `src/db/db_method.c` | `__db_create_internal` | 156 | — | — |
| `src/env/env_method.c` | `__db_env_init` | 362 | — | — |
| `src/env/env_open.c` | `__env_refresh` | — | — | 724 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 395 |

### `env_dblist` · 8

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db.c` | `__env_setup` | — | 480, 511, 514, 947 | — |
| `src/env/env_open.c` | `__env_close` | — | 585, 726, 733, 1068 | — |

### `env_fdlist` · 7

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_method.c` | `__db_env_init` | — | 365 | — |
| `src/env/env_open.c` | `__file_handle_cleanup` | — | 872, 876 | — |
| `src/env/env_stat.c` | `__env_print_fh` | — | 517, 525 | — |
| `src/os/os_handle.c` | `__os_openhandle` | — | 35, 147 | — |

### `env_mtx_mt` · 6

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/crypto/mersenne/mt19937db.c` | `__db_generate_iv` | — | — | 66, 69, 84 |
| `src/env/env_open.c` | `__env_refresh` | — | 736, 1090 | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 397 |

### `env_mti` · 6

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/crypto/mersenne/mt19937db.c` | `__db_generate_iv` | 73, 170, 173 | 156 | 137, 140 |

### `env_mt` · 18

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/crypto/mersenne/mt19937db.c` | `__db_generate_iv` | — | 68 | 67, 156, 160×2, 161×2, 164×2, 165×2, 167×2, 168×2, 173 |
| `src/env/env_open.c` | `__env_refresh` | 740 | — | 739 |

### `env_crypto_handle` · 27

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/btree/bt_open.c` | `__bam_init_meta` | — | — | 378 |
| `src/cryp/crypto.c` | `__crypto_region_init` | 137 | — | 34, 132, 258 |
| `src/db/db_conv.c` | `__db_pgin` | — | — | 90, 307, 360 |
| `src/db/db_method.c` | `__db_set_encrypt` | — | — | 590 |
| `src/db/db_open.c` | `__db_chk_meta` | — | — | 413 |
| `src/env/env_method.c` | `__env_get_encrypt_flags` | 624, 661 | — | 585, 626 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 399 |
| `src/hash/hash_open.c` | `__ham_init_meta` | — | — | 253 |
| `src/heap/heap_open.c` | `__heap_init_meta` | — | — | 370 |
| `src/log/log.c` | `__log_valid` | — | — | 581 |
| `src/log/log_get.c` | `__logc_get_int` | — | — | 344 |
| `src/log/log_put.c` | `__log_put` | — | — | 90, 679, 737, 1694, 1730, 1861 |
| `src/qam/qam_open.c` | `__qam_init_meta` | — | — | 222 |
| `src/txn/txn.c` | `__txn_force_abort` | — | — | 2066 |

### `env_lk_handle` · 93

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db.c` | `__db_refresh` | — | — | 1030 |
| `src/db/db_am.c` | `__db_cursor_int` | — | — | 445 |
| `src/db/db_cam.c` | `__dbc_close` | — | — | 147 |
| `src/env/env_method.c` | `__env_get_memory_init` | — | — | 417, 419, 424, 426, 431, 433 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 400, 658, 659 |
| `src/lock/lock.c` | `__lock_vec_pp` | — | — | 80, 98, 185, 317, 376, 453, 769, 794, 797, 799, 801, 802, 815, 1820, 1839, 1867, 1914, 2352, 2469, 2608, 2648 |
| `src/lock/lock_deadlock.c` | `__lock_detect_pp` | — | — | 73, 119, 374, 814 |
| `src/lock/lock_failchk.c` | `__lock_failchk` | — | — | 35 |
| `src/lock/lock_id.c` | `__lock_id_pp` | — | — | 53, 73, 195, 206, 210, 237, 264, 266, 608, 813 |
| `src/lock/lock_list.c` | `__lock_get_list` | — | — | 224 |
| `src/lock/lock_method.c` | `__lock_get_lk_conflicts` | — | — | 64, 66, 115, 118, 142, 165, 198, 202, 229, 233, 260, 264, 290, 294, 320, 324, 359, 388, 407, 411, 460, 464 |
| `src/lock/lock_region.c` | `__lock_open` | 88, 134, 435 | — | 374 |
| `src/lock/lock_stat.c` | `__lock_stat_pp` | — | — | 36, 62, 203, 257, 348, 386, 409 |
| `src/lock/lock_timer.c` | `__lock_set_timeout_internal` | — | — | 43 |
| `src/mp/mp_fget.c` | `__memp_fget` | — | — | 1155 |
| `src/txn/txn.c` | `__txn_begin` | — | — | 299, 349, 582, 727, 731, 1246, 1731, 1756 |
| `src/txn/txn_rec.c` | `__txn_prepare_recover` | — | — | 197 |

### `env_lg_handle` · 164

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db_am.c` | `__db_cursor_int` | — | — | 396 |
| `src/db/db_meta.c` | `__db_pg_truncate` | — | — | 614, 883 |
| `src/db/db_open.c` | `__db_meta_setup` | — | — | 508 |
| `src/dbreg/dbreg.c` | `__dbreg_setup` | — | — | 99, 218, 254, 285, 357, 471, 528, 552, 596, 639, 689, 740, 779, 807, 853 |
| `src/dbreg/dbreg_rec.c` | `__dbreg_register_recover` | — | — | 54, 286 |
| `src/dbreg/dbreg_stat.c` | `__dbreg_print_all` | — | — | 66 |
| `src/dbreg/dbreg_util.c` | `__dbreg_log_files` | — | — | 87, 138, 161, 217, 242, 270, 308, 518, 744 |
| `src/env/env_method.c` | `__env_get_memory_init` | — | — | 438, 441 |
| `src/env/env_open.c` | `__env_attach_regions` | — | — | 1114 |
| `src/env/env_recover.c` | `__db_apprec` | — | — | 77, 89, 523, 600, 767 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 401, 662×2 |
| `src/lock/lock_stat.c` | `__lock_print_all` | — | — | 477 |
| `src/log/log.c` | `__log_open` | 72, 168, 268, 933 | — | 844, 945, 1061, 1139, 1197, 1477, 1504 |
| `src/log/log_archive.c` | `__log_a | — | 33, 69, 252 |
| `src/log/log_compare.c` | `__log_check_page_lsn` | — | — | 32 |
| `src/log/log_debug.c` | `__log_printf_pp` | — | — | 48 |
| `src/log/log_get.c` | `__log_cursor_pp` | — | — | 44, 345, 620, 791, 792, 1190, 1265, 1308, 1346 |
| `src/log/log_method.c` | `__log_get_lg_bsize` | — | — | 44, 48, 77, 80, 104, 107, 128, 131, 157, 160, 181, 185, 245, 270, 305, 339, 389 |
| `src/log/log_print.c` | `__log_print_record` | — | — | 43 |
| `src/log/log_put.c` | `__log_put_pp` | — | — | 48, 88, 354, 416, 507, 850, 903, 1479, 1503, 1686, 1754, 1895 |
| `src/log/log_stat.c` | `__log_stat_pp` | — | — | 31, 54, 99, 180, 207 |
| `src/log/log_verify.c` | `__log_verify` | — | — | 114 |
| `src/mp/mp_bh.c` | `__memp_pgwrite_prep` | — | — | 328 |
| `src/mp/mp_sync.c` | `__memp_sync_pp` | — | — | 110 |
| `src/rep/rep_backup.c` | `__rep_update_req` | — | — | 116, 599, 810, 1262, 1762, 2078, 2325, 2368, 2642 |
| `src/rep/rep_elect.c` | `__rep_elect_int` | — | — | 114, 637, 845 |
| `src/rep/rep_lease.c` | `__rep_update_grant` | — | — | 38, 265 |
| `src/rep/rep_log.c` | `__rep_log` | — | — | 235, 726, 885 |
| `src/rep/rep_method.c` | `__rep_set_config` | — | — | 233, 500, 1189, 1372, 1436, 1864, 2109, 2372 |
| `src/rep/rep_record.c` | `__rep_process_message_int` | — | — | 216, 664, 1028, 1645, 1792, 1862, 2075, 2140, 2221 |
| `src/rep/rep_region.c` | `__rep_preclose` | — | — | 309, 375 |
| `src/rep/rep_stat.c` | `__rep_stat` | — | — | 220, 580 |
| `src/rep/rep_util.c` | `__rep_send_message` | — | — | 302, 519, 820, 951, 2291, 2379 |
| `src/rep/rep_verify.c` | `__rep_verify` | — | — | 37, 239, 553 |
| `src/txn/txn.c` | `__txn_set_commit_token` | — | — | 1098, 1913, 2138, 2140, 2214, 2243 |
| `src/txn/txn_chkpt.c` | `__txn_checkpoint` | — | — | 122 |
| `src/txn/txn_recover.c` | `__txn_get_prepared` | — | — | 187 |
| `src/txn/txn_util.c` | `__txn_fname_recorded` | — | — | 364, 386, 439 |

### `env_mp_handle` · 81

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 402, 477 |
| `src/mp/mp_alloc.c` | `__memp_purge_obsolete` | — | — | 770, 925 |
| `src/mp/mp_backup.c` | `__memp_check_backup` | — | — | 240, 255 |
| `src/mp/mp_bh.c` | `__memp_pg` | — | — | 681 |
| `src/mp/mp_fget.c` | `__memp_fget` | — | — | 198, 1264, 1404 |
| `src/mp/mp_fmethod.c` | `__memp_fn` | — | — | 448 |
| `src/mp/mp_fopen.c` | `__memp_fopen` | — | — | 102, 627, 845, 1086 |
| `src/mp/mp_fput.c` | `__memp_fput` | — | — | 92, 299, 367, 400 |
| `src/mp/mp_fset.c` | `__memp_dirty` | — | — | 37 |
| `src/mp/mp_method.c` | `__memp_get_cachesize` | — | — | 55, 58, 90, 145, 168, 174, 199, 205, 226, 229, 253, 256, 277, 280, 307, 310, 334, 337, 361, 364, 390, 393, 411, 426, 429, 446, 461, 464, 481, 521, 750, 787, 816, 843 |
| `src/mp/mp_mvcc.c` | `__memp_skip_curadj` | — | — | 64 |
| `src/mp/mp_region.c` | `__memp_open` | 153, 181, 574 | — | 476 |
| `src/mp/mp_register.c` | `__memp_register_pp` | — | — | 27, 52 |
| `src/mp/mp_resize.c` | `__memp_get_bucket` | — | — | 34, 523, 527 |
| `src/mp/mp_stat.c` | `__memp_stat_pp` | — | — | 40, 65, 219, 248, 291, 434, 518 |
| `src/mp/mp_sync.c` | `__memp_walk_files` | — | — | 43, 77, 103, 127, 250, 814, 904, 995 |
| `src/mp/mp_trickle.c` | `__memp_trickle_pp` | — | — | 28, 46 |

### `env_mutex_handle` · 21

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_stat.t_env_all` | — | — | 403 |
| `src/mutex/mut_alloc.c` | `__mutex_alloc_int` | — | — | 64, 236 |
| `src/mutex/mut_failchk.c` | `__mut_failchk` | — | — | 33 |
| `src/mutex/mut_method.c` | `__mutex_get_align` | — | — | 113, 183, 216, 250, 281 |
| `src/mutex/mut_region.c` | `__mutex_open` | 93, 99, 176, 264 | — | 243 |
| `src/mutex/mut_stat.c` | `__mutex_stat_pp` | — | — | 33, 55, 92, 138, 241 |
| `src/mutex/mut_tas.c` | `__db_tas_mutex_lock_int` | — | — | 127, 312 |

### `env_rep_handle` · 282

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/common/db_err.c` | `__dbc_logging` | — | — | 699 |
| `src/db/db_method.c` | `__db_create_internal` | — | — | 170 |
| `src/dbreg/dbreg.c` | `__dbreg_revoke_id` | — | — | 454 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 404 |
| `src/log/log.c` | `__log_open` | — | — | 116 |
| `src/log/log_put.c` | `__log_put` | — | — | 91 |
| `src/rep/rep_backup.c` | `__rep_update_req` | — | — | 105, 526, 600, 808, 1115, 1452, 1624, 1761, 1948, 2054, 2366, 2700, 2804 |
| `src/rep/rep_elect.c` | `__rep_elect_pp` | — | — | 49, 112, 635, 843, 1139, 1237, 1289, 1353 |
| `src/rep/rep_lease.c` | `__rep_update_grant` | — | — | 36, 94, 120, 164, 263, 415, 446 |
| `src/rep/rep_log.c` | `__rep_allreq` | — | — | 38, 233, 335, 500 |
| `src/rep/rep_method.c` | `__rep_env_create` | 71, 89 | — | 84, 86, 88, 114, 150, 335, 411, 921, 988, 1069, 1203, 1204, 1236, 1456, 1492, 1525, 1546, 1569, 1593, 1617, 1638, 1748, 1803, 1844, 1890, 1931, 1949, 1978, 2046, 2097, 2192, 2309, 2370, 2579 |
| `src/rep/rep_record.c` | `__rep_process_message_int` | — | — | 214, 1018, 1420, 1647, 1717, 1762, 1795, 1860, 2073, 2219, 2311, 2332 |
| `src/rep/rep_region.c` | `__rep_open` | — | — | 31, 187, 211, 276, 308, 374 |
| `src/rep/rep_stat.c` | `__rep_stat` | — | — | 218, 519, 626 |
| `src/rep/rep_util.c` | `__rep_bulk_message` | — | — | 65, 204, 268, 300, 517, 818, 901, 950, 1015, 1054, 1118, 1147, 1191, 1238, 1260, 1310, 1321, 1427, 1921, 2199, 2240, 2290, 2377, 2416 |
| `src/rep/rep_verify.c` | `__rep_verify` | — | — | 35, 191, 237, 365, 416, 554 |
| `src/repmgr/repmgr_elect.c` | `__repmgr_init_election` | — | — | 34, 113, 331, 362, 451, 472, 492 |
| `src/repmgr/repmgr_method.c` | `__repmgr_start` | — | — | 63, 380, 408, 453, 547, 588, 620, 650, 693, 736, 786, 829, 894, 932, 1037, 1070, 1182, 1224, 1326, 1413, 1574, 1666, 1926, 2019, 2079, 2299, 2346, 2419, 2456, 2539, 2595, 2637 |
| `src/repmgr/repmgr_msg.c` | `message_loop` | — | — | 71, 172, 252, 281, 383, 425, 606, 679, 802, 925, 1086, 1126, 1144, 1177, 1219, 1299, 1337, 1368, 1393, 1457 |
| `src/repmgr/repmgr_net.c` | `__repmgr_propose_version` | — | — | 180, 241, 584, 603, 642, 728, 860, 890, 908, 922, 997, 1078, 1207, 1248, 1466, 1544, 1618, 1646 |
| `src/repmgr/repmgr_posix.c` | `__repmgr_await_cond` | — | — | 114, 144, 200, 275, 343, 411, 423, 480 |
| `src/repmgr/repmgr_queue.c` | `__repmgr_queue_destroy` | — | — | 25, 55, 87, 114, 128 |
| `src/repmgr/repmgr_rec.c` | `__repmgr_member_recover` | — | — | 35 |
| `src/repmgr/repmgr_sel.c` | `__repmgr_bow_out` | — | — | 65, 82, 157, 206, 261, 282, 303, 346, 381, 410, 468, 547, 586, 606, 703, 941, 1166, 1186, 1232, 1298, 1385, 1533, 1705, 1775, 1825 |
| `src/repmgr/repmgr_stat.c` | `__repmgr_stat` | — | — | 47, 203 |
| `src/repmgr/repmgr_util.c` | `__repmgr_schedule_connection_attempt` | — | — | 44, 93, 199, 387, 423, 448, 520, 638, 688, 730, 831, 873, 945, 998, 1022,  1403, 1422, 1460, 1492, 1510, 1534, 1565, 1615, 1702, 1734 |
| `src/txn/txn.c` | `__txn_build_token` | — | — | 1141, 1912 |
| `src/txn/txn_chkpt.c` | `__txn_checkpoint` | — | — | 242, 251, 291, 292, 293 |
| `src/txn/txn_recover.c` | `__txn_get_prepared` | — | — | 181 |

### `env_tx_handle` · 61

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db_method.c` | `__db_set_flags` | — | — | 731 |
| `src/dbreg/dbreg_rec.c` | `__dbreg_open_file` | — | — | 371 |
| `src/env/env_method.c` | `__env_get_memory_init` | — | — | 446, 449, 743, 824, 849 |
| `src/env/env_recover.c` | `__db_apprec` | — | — | 90 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 405, 660, 661 |
| `src/lock/lock.c` | `__lock_get_internal` | — | — | 1117, 1128 |
| `src/lock/lock_deadlock.c` | `__lock_detect` | — | — | 189 |
| `src/mp/mp_mvcc.c` | `__memp_bh_settxn` | — | — | 41 |
| `src/mp/mp_resize.c` | `__memp_merge_buckets` | — | — | 271 |
| `src/rep/rep_backup.c` | `__rep_log_setup` | — | — | 2644 |
| `src/rep/rep_method.c` | `__rep_start_int` | — | — | 707, 1187 |
| `src/txn/txn.c` | `__txn_begin_pp` | — | — | 135, 208, 391, 568, 644, 669, 1873, 2123, 2155 |
| `src/txn/txn_chkpt.c` | `__txn_checkpoint_pp` | — | — | 64, 124, 383, 423, 447 |
| `src/txn/txn_failchk.c` | `__txn_failchk` | — | — | 29 |
| `src/txn/txn_method.c` | `__txn_get_tx_max` | — | — | 43, 47 |
| `src/txn/txn_rec.c` | `__txn_restore_txn` | — | — | 359 |
| `src/txn/txn_recover.c` | `__txn_recover_pp` | — | — | 30, 32, 100 |
| `src/txn/txn_region.c` | `__txn_open` | 50, 54, 339 | — | 254, 421, 423, 454, 495, 575, 612 |
| `src/txn/txn_stat.c` | `__txn_stat_pp` | — | — | 36, 61, 135, 211, 279 |
| `src/txn/txn_util.c` | `__txn_fname_recorded` | — | — | 363, 385, 438, 609 |
| `src/xa/xa_map.c` | `__db_xid_to_txn` | — | — | 58, 115 |

### `env_backup_handle` · 13

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db_backup.c` | `backup_data_copy` | — | — | 189 |
| `src/env/env_backup.c` | `__env_backup_alloc` | — | 22 | 20, 22, 29, 61, 93, 114 |
| `src/env/env_open.c` | `__env_close` | 654 | — | 653 |
| `src/mp/mp_backup.c` | `__memp_backup_open` | — | — | 34, 104, 208 |

### `env_xa_rmid` · 3

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/xa/xa_map.c` | `__db_rmid_to_env` | 85 | — | 37, 96 |

### `env_xa_ref` · 4

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/xa/xa.c` | `__db_xa_open` | 279, 320, 403 | — | 402 |

### `links` · 0

All six uses pass the field name to the queue macros in `src/xa/xa_map.c`. See the selector list above.

### `dbt_usercopy` · 5

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/common/dbt.c` | `__dbt_usercopy` | — | — | 26 |
| `src/db/db_overflow.c` | `__db_goff` | — | — | 190 |
| `src/db/db_ret.c` | `__db_retcopy` | — | — | 230 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 407 |
| `src/heap/heap.c` | `__heapc_gsplit` | — | — | 2513 |

### `log_verify_wrap` · 1

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/env/env_method.c` | `__db_env_init` | 363 | — | — |

### `env_reginfo` · 109

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/common/db_err.c` | `__env_panic_msg` | — | — | 122×2, 150×2 |
| `src/crypto/crypto.c` | `__crypto_region_init` | — | — | 32, 156, 354 |
| `src/db/db.c` | `__db_refresh` | â.c` | `__db_cursor_pp` | — | — | 272 |
| `src/db/db_method.c` | `__db_create_internal` | — | — | 164 |
| `src/env/env_alloc.c` | `__env_alloc` | — | — | 209, 370, 524 |
| `src/env/env_failchk.c` | `__env_thread_init` | — | — | 179, 238, 279, 391 |
| `src/env/env_method.c` | `__env_get_memory_max` | — | — | 504, 505, 736×2 |
| `src/env/env_open.c` | `__env_refresh` | — | — | 788, 831, 995, 1161 |
| `src/env/env_recover.c` | `__db_apprec` | — | — | 83 |
| `src/env/env_region.c` | `__env_attach` | 334, 518, 787 | — | 583, 619, 658, 659, 671, 699, 733, 749, 833, 996, 1066 |
| `src/env/env_register.c` | `__envreg_add` | — | — | 362 |
| `src/env/env_stat.c` | `__env_print_stats` | — | — | 141, 369, 482, 499, 655, 656 |
| `src/lock/lock_region.c` | `__lock_open` | — | — | 77, 163, 168 |
| `src/log/log.c` | `__log_open` | — | — | 53, 199, 205 |
| `src/mp/mp_alloc.c` | `__memp_bh_pinned` | — | — | 949 |
| `src/mp/mp_fget.c` | `__memp_fget` | — | — | 1125, 1309, 1407 |
| `src/mp/mp_fput.c` | `__memp_fput` | — | — | 164, 300 |
| `src/rep/rep_backup.c` | `__rep_update_setup` | — | — | 812, 1625, 1764, 1949, 2055, 2131, 2185, 2470 |
| `src/rep/rep_elect.c` | `__rep_tally` | — | — | 962, 964, 1299 |
| `src/rep/rep_lease.c` | `__rep_lease_table_alloc` | — | — | 122, 224, 261, 417 |
| `src/rep/rep_log.c` | `__rep_logready` | — | — | 823 |
| `src/rep/rep_method.c` | `__rep_start_int` | — | — | 413, 923, 2310, 2320 |
| `src/rep/rep_record.c` | `__rep_process_message_int` | — | — | 218, 906, 2222 |
| `src/rep/rep_region.c` | `__rep_open` | — | — | 32, 213, 255 |
| `src/rep/rep_stat.c` | `__rep_print_all` | — | — | 521 |
| `src/rep/rep_util.c` | `__rep_new_master` | — | — | 794, 904, 1056, 1216 |
| `src/rep/rep_verify.c` | `__rep_verify_match` | — | — | 559 |
| `src/repmgr/repmgr_method.c` | `get_shared_netaddr` | — | — | 1048, 2428, 2493 |
| `src/repmgr/repmgr_net.c` | `__repmgr_bust_connection` | — | — | 1171 |
| `src/repmgr/repmgr_util.c` | `__repmgr_join` | — | — | 731, 833, 874, 951, 1617 |
| `src/txn/txn.c` | `__txn_commit` | — | — | 861, 1137, 1223, 2248 |
| `src/txn/txn_chkpt.c` | `__txn_checkpoint` | — | — | 126 |
| `src/txn/txn_region.c` | `__txn_open` | — | — | 43, 99, 156, 157 |

### `test_abort` · 10

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `lang/tcl/tcl_env.c` | — | — | 2275, 2315, 2319, 2323, 2351, 2355 | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 409 |
| `src/rep/rep_backup.c` | — | — | — | 551 |
| `src/repmgr/repmgr_msg.c` | — | — | — | 322, 327 |

### `test_check` · 5

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `lang/tcl/tcl_env.c` | — | — | 2278 | — |
| `src/db/db_iface.c` | — | — | — | 434 |
| `src/db/db_truncate.c` | — | — | — | 60 |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 410 |
| `src/rep/rep_record.c` | — | — | — | 1720 |

### `test_copy` · 2

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `lang/tcl/tcl_env.c` | — | — | 2285 | — |
| `src/env/env_stat.c` | `__env_print_env_all` | — | — | 411 |

### `flags` · 6

| Source | Function example | U | A | Other |
|---|---|---|---|---|
| `src/db/db_iface.c` | `__db_associate_arg` | — | — | 179×2 |
| `src/dbinc/env.h` | `env_get_flags` | 177, 182 | — | 167, 172 |

## Macro expansion index

The first table counts all 76 literal ENV field selections inside replacement lists. Names and line numbers refer to the **member tokens**, which can be below the defining line. A repeated field means repeated text even if a branch may suppress evaluation.

| Macro | File and field lines | Member occurrences |
|---|---|---|
| `ALIVE_ON` | `src/db_int.h:543` | `env_dbenv` |
| `CHECK_THREAD` | `src/db_int.h:633` | `env_thr_hashtab` |
| `CRYPTO_ON` | `src/db_int.h:545` | `env_crypto_handle` |
| `DB_EVENT` | `src/db_int.h:717` | `env_dbenv` |
| `ENV_ENTER_RET` | `src/db_int.h:594` | `env_thr_src/db_int.h:566` | `env_lg_handle` |
| `LOCKING_ON` | `src/db_int.h:546` | `env_lk_handle` |
| `LOGGING_ON` | `src/db_int.h:547` | `env_lg_handle` |
| `MPOOL_ON` | `src/db_int.h:548` | `env_mp_handle` |
| `MUTEX_ON` | `src/db_int.h:549` | `env_mutex_handle` |
| `REP_ON` | `src/db_int.h:551×2` | `env_rep_handle` ×2 |
| `TXN_ON` | `src/db_int.h:552` | `env_tx_handle` |
| `IS_ENV_AUTO_COMMIT` | `src/dbinc/db_am.h:87` | `env_dbenv` |
| `DB_ENV_TEST_RECOVERY` | `src/dbinc/debug.h:157, 162, 164` | `test_copy`, `test_abort` ×2 |
| `DB_TEST_RECOVERY` | `src/dbinc/debug.h:175, 182, 184` | `test_copy`, `test_abort` ×2 |
| `DB_TEST_SUBLOCKS` | `src/dbinc/debug.h:149` | `test_abort` |
| `LOCKER_TD` | `src/dbinc/lock.h:415` | `env_tx_handle` |
| `LOCK_HOLDER` | `src/dbinc/lock.h:417` | `env_lk_handle` |
| `LOCK_REGION_LOCK` | `src/dbinc/lock.h:84` | `env_lk_handle` |
| `LOCK_REGION_UNLOCK` | `src/dbinc/lock.h:86` | `env_lk_handle` |
| `LOG_SYSTEM_LOCK` | `src/dbinc/log.h:217` | `env_lg_handle` |
| `LOG_SYSTEM_UNLOCK` | `src/dbinc/log.h:219` | `env_lg_handle` |
| `BH_OWNER` | `src/dbinc/mp.h:811` | `env_tx_handle` |
| `MPOOL_SYSTEM_LOCK` | `src/dbinc/mp.h:156` | `env_mp_handle` |
| `MPOOL_SYSTEM_UNLOCK` | `src/dbinc/mp.h:158` | `env_mp_handle` |
| `MP_GET_BUCKET` | `src/dbinc/mp.h:366` | `env_mp_handle` |
| `MP_GET_REGION` | `src/dbinc/mp.h:348` | `env_mp_handle` |
| `MUTEXP_SET` | `src/dbinc/mutex_int.h:206, 208` | `env_mutex_handle` ×2 |
| `MUTEX_IS_OWNED` | `src/dbinc/mutex_int.h:215` | `env_dbenv` |
| `MUTEX_SYSTEM_LOCK` | `src/dbinc/mutex_int.h:98` | `env_mutex_handle` |
| `MUTEX_SYSTEM_UNLOCK` | `src/dbinc/mutex_int.h:100` | `env_mutex_handle` |
| `LAST_PANIC_CHECK_BEFORE_IO` | `src/dbinc/os.h:104` | `env_dbenv` |
| `PANIC_ISSET` | `src/dbinc/region.h:311×2, 312` | `env_reginfo` ×2, `env_dbenv` |
| `APP_IS_BASEAPI` | `src/dbinc/rep.h:956, 957` | `env_rep_handle` ×2 |
| `APP_IS_REPMGR` | `src/dbinc/rep.h:947, 948` | `env_rep_handle` ×2 |
| `APP_SET_BASEAPI` | `src/dbinc/rep.h:980, 981, 984, 985` | `env_rep_handle` ×4 |
| `APP_SET_REPMGR` | `src/dbinc/rep.h:968, 969, 972, 973` | `env_rep_handle` ×4 |
| `IS_CLIENT_PGRECOVER` | `src/dbinc/rep.h:634` | `env_rep_handle` |
| `IS_REP_CLIENT` | `src/dbinc/rep.h:625` | `env_rep_handle` |
| `IS_REP_MASTER` | `src/dbinc/rep.h:623` | `env_rep_handle` |
| `IS_REP_STARTED` | `src/dbinc/rep.h:628` | `env_rep_handle` |
| `IS_USING_LEASES` | `src/dbinc/rep.h:631` | `env_rep_handle` |
| `REP_EVENT_LOCK` | `src/dbinc/rep.h:225` | `env_rep_handle` |
| `REP_EVENT_UNLOCK` | `src/dbinc/rep.h:226` | `env_rep_handle` |
| `REP_FLAGS_SET` | `src/dbinc/rep.h:643×2, 644` | `env_rep_handle` ×3 |
| `REP_PRINT_MESSAGE` | `src/dbinc/rep.h:171` | `env_dbenv` |
| `REP_SYSTEM_LOCK` | `src/dbinc/rep.h:217` | `env_rep_handle` |
| `REP_SYSTEM_UNLOCK` | `src/dbinc/rep.h:218` | `env_rep_handle` |
| `RPRINT` | `src/dbinc/rep.h:161` | `env_dbenv` |
| `VPRINT` | `src/dbinc/rep.h:166` | `env_dbenv` |
| `TXN_SYSTEM_LOCK` | `src/dbinc/txn.h:224` | `env_tx_handle` |
| `TXN_SYSTEM_UNLOCK` | `src/dbinc/txn.h:226` | `env_tx_handle` |
| `CFG_GET_INT` | `src/env/env_config.c:284` | `env_dbenv` |
| `CFG_GET_LONG` | `src/env/env_config.c:291` | `env_dbenv` |
| `CFG_GET_UINT` | `src/env/env_config.c:298` | `env_dbenv` |
| `CFG_GET_UINT32` | `src/env/env_config.c:304` | `env_dbenv` |
| `REGISTRY_LOCK` | `src/env/env_register.c:22` | `env_dbenv` |
| `REGISTRY_UNLOCK` | `src/env/env_register.c:23` | `env_dbenv` |

### References introduced by expansion

For the debug library AST, group resolved references to `struct __env when the spelling location does not contain that field. This yields **2,231 distinct location/field pairs** at **1,767 locations**. Multiple expanded occurrences of a field at one outer location count once. Include nested and object-like expansions. The left column is the source token at the outer location, which may wrap another macro that actually reads ENV. It does not imply every use of that token reads those fields. For example, `ENV_ENTER` reaches `ENV_ENTER_RET` and `PANIC_CHECK_RET` through `src/db_int.h:590-608` and `src/dbinc/region.h:310` onward. The `flags` in `(env)->env_dbenv->flags` belongs to DB_ENV.

| Outer spelling | Locations | Distinct locations per field | Example |
|---|---|---|---|
| `ENV_ENTER` | 159 | `env_dbenv` 159, `env_reginfo` 159, `env_thr_hashtab` 159 | `src/db/db_backup.c:38` |
| `RPRINT` | 159 | `env_dbenv` 159 | `src/rep/rep_backup.c:298` |
| `REP_SYSTEM_UNLOCK` | 118 | `env_rep_handle` 118 | `src/rep/rep_backup.c:110` |
| `REP_SYSTEM_LOCK` | 96 | `env_rep_handle` 96 | `src/rep/rep_backup.c:108` |
| `CHECK_LSN` | 73 | `env_rep_handle` 73 | `src/btree/bt_rec.c:223` |
| `VPRINT` | 66 | `env_dbenv` 66 | `src/rep/rep_backup.c:269` |
| `REP_ON` | 58 | `env_rep_handle` 58 | `src/db/db_method.c:164` |
| `LOCKING_ON` | 57 | `env_lk_handle` 57 | `src/db/db.c:1028` |
| `LOG_SYSTEM_UNLOCK` | 51 | `env_lg_handle` 51 | `src/dbreg/dbreg.c:135` |
| `LOG_SYSTEM_LOCK` | 46 | `env_lg_handle` 46 | `src/dbreg/dbreg.c:106` |
| `IS_ENV_REPLICATED` | 45 | `env_rep_handle` 45 | `src/db/db_iface.c:83` |
| `CRYPTO_ON` | 40 | `env_crypto_handle` 40 | `src/crypto/crypto.c:38` |
| `LOGGING_ON` | 40 | `env_lg_handle` 40 | `src/btree/bt_cursor.c:2427` |
| `REPLICATION_WRAP` | 39 | `env_rep_handle` 39 | `src/db/db_backup.c:39` |
| `CHECK_ABORT` | 38 | `env_rep_handle` 38 | `src/btree/bt_rec.c:375` |
| `TXN_SYSTEM_UNLOCK` | 37 | `env_tx_handle` 37 | `src/env/env_method.c:745` |
| `TXN_ON` | 33 | `env_tx_handle` 33 | `src/common/db_err.c:574` |
| `IS_USING_LEASES` | 31 | `env_rep_handle` 31 | `src/db/db_iface.c:649` |
| `TXN_SYSTEM_LOCK` | 29 | `env_tx_handle` 29 | `src/env/env_method.c:742` |
| `STD_LOCKING` | 26 | `env_lk_handle` 26 | `src/btree/bt_cursor.c:882` |
| `DB_ASSERT` | 25 | `env_crypto_handle` 2, `env_dbenv` 1, `env_lg_handle` 5, `env_mutex_handle` 1, `env_rep_handle` 12, `env_tx_handle` 5 | `src/btree/bt_open.c:329` |
| `ACQUIRE_CUR` | 23 | `env_lk_handle` 23 | `src/btree/bt_cursor.c:186` |
| `IS_REP_CLIENT` | 23 | `env_rep_handle` 23 | `src/common/db_err.c:701` |
| `DB_EVENT` | 21 | `env_dbenv` 21 | `src/common/db_err.c:123` |
| `IS_REP_MASTER` | 21 | `env_rep_handle` 21 | `src/common/db_err.c:733` |
| `MPOOL_ON` | 21 | `env_mp_handle` 21 | `src/db/db_iface.c:1362` |
| `MPOOL_SYSTEM_UNLOCK` | 21 | `env_mp_handle` 21 | `src/mp/mp_fget.c:1174` |
| `MUTEXP_SET` | 21 | `env_mutex_handle` 21 | `src/mutex/mut_alloc.c:112` |
| `ENV_GET_THREAD_INFO` | 20 | `env_dbenv` 20, `env_reginfo` 20, `env_thr_hashtab` 20 | `src/btree/bt_recno.c:1025` |
| `MUTEX_ON` | 20 | `env_mutex_handle` 20 | `src/env/env_open.c:828` |
| `MPOOL_SYSTEM_LOCK` | 19 | `env_mp_handle` 19 | `src/mp/mp_fget.c:1172` |
| `DBENV_LOGGING` | 16 | `env_lg_handle` 16, `env_rep_handle` 16 | `src/btree/bt_open.c:571` |
| `LOCK_REGION_UNLOCK` | 13 | `env_lk_handle` 13 | `src/lock/lock.c:2040` |
| `IS_RECOVERING` | 12 | `env_lg_handle` 12 | `src/common/db_err.c:546` |
| `LOCK_REGION_LOCK` | 12 | `env_lk_handle` 12 | `src/lock/lock.c:2037` |
| `MUTEX_REQUIRED` | 12 | `env_dbenv` 12, `env_mutex_handle` 12 | `src/env/env_alloc.c:193` |
| `CLIENT_ONLY` |  | `env_dbenv` 10, `env_rep_handle` 10 | `src/rep/rep_record.c:548` |
| `PANIC_CHECK` | 10 | `env_dbenv` 10, `env_reginfo` 10 | `src/db/db_iface.c:1898` |
| `APP_IS_REPMGR` | 9 | `env_rep_handle` 9 | `src/log/log_archive.c:300` |
| `BAM_GET_ROOT` | 9 | `env_lk_handle` 9 | `src/btree/bt_compact.c:480` |
| `LAST_PANIC_CHECK_BEFORE_IO` | 9 | `env_dbenv` 9, `env_reginfo` 9 | `src/os/os_rename.c:25` |
| `CFG_GET_UINT32` | 8 | `env_dbenv` 8 | `src/env/env_config.c:402` |
| `DB_IS_READONLY` | 8 | `env_rep_handle` 8 | `src/db/db_iface.c:400` |
| `LOCKER_TD` | 8 | `env_tx_handle` 8 | `src/lock/lock.c:166` |
| `BH_OBSOLETE` | 7 | `env_tx_handle` 7 | `src/mp/mp_alloc.c:402` |
| `ALIVE_ON` | 6 | `env_dbenv` 6 | `src/env/env_failchk.c:38` |
| `APP_IS_BASEAPI` | 6 | `env_rep_handle` 6 | `src/rep/rep_method.c:168` |
| `BH_OWNER` | 6 | `env_tx_handle` 6 | `src/mp/mp_bh.c:785` |
| `CFG_GET_INT` | 6 | `env_dbenv` 6 | `src/env/env_config.c:348` |
| `GET_ENVLOCK` | 6 | `env_lk_handle` 6 | `src/fileops/fop_util.c:280` |
| `IS_REP_STARTED` | 6 | `env_rep_handle` 6 | `src/rep/rep_elect.c:68` |
| `LOCK_OWNER` | 6 | `env_lk_handle` 6, `env_tx_handle` 6 | `src/lock/lock.c:205` |
| `RECOVERING_SKIP` | 6 | `env_rep_handle` 6 | `src/rep/rep_record.c:541` |
| `APP_SET_REPMGR` | 5 | `env_dbenv` 5, `env_reginfo` 5, `env_rep_handle` 5, `env_thr_hashtab` 5 | `src/rep/rep_method.c:278` |
| `BH_OWNED_BY` | 5 | `env_tx_handle` 5 | `src/mp/mp_fget.c:317` |
| `MUTEX_SYSTEM_UNLOCK` | 5 | `env_mutex_handle` 5 | `src/mutex/mut_alloc.c:83` |
| `PANIC_CHECK_RET` | 5 | `env_dbenv` 5, `env_reginfo` 5 | `src/xa/xa.c:454` |
| `QAM_WAKEUP` | 5 | `env_lk_handle` 5 | `src/qam/qam.c:317` |
| `CFG_GET_UINT` | 4 | `env_dbenv` 4 | `src/env/env_config.c:362` |
| `MASTER_UPDATE` | 4 | `env_rep_handle` 4 | `src/rep/rep_record.c:651` |
| `MP_GET_BUCKET` | 4 | `env_mp_handle` 4 | `src/mp/mp_fget.c:295` |
| `MUTEX_SYSTEM_LOCK` | 4 | `env_mutex_handle` 4 | `src/mutex/mut_alloc.c:74` |
| `ENV_ENTER_RET` | 3 | `env_dbenv` 3, `env_reginfo` 3, `env_thr_hashtab` 3 | `src/xa/xa.c:84` |
| `IS_ENV_AUTO_COMMIT` | 3 | `env_dbenv` 3 | `src/db/db_iface.c:1215` |
| `LOCK_HOLDER` | 3 | `env_lk_handle` 3 | `src/lock/lock.c:163` |
| `LOG_COMPARE` | 3 | `env_lk_handle` 3, `env_tx_handle` 3 | `src/lock/lock.c:198` |
| `REGISTRY_LOCK` | 3 | `env_dbenv` 3 | `src/env/env_register.c:285` |
| `REP_EVENT_LOCK` | 3 | `env_rep_handle` 3 | `src/rep/rep_elect.c:1203` |
| `REP_EVENT_UNLOCK` | 3 | `env_rep_handle` 3 | `src/rep/rep_elect.c:1208` |
| `RESERVED_MSG_TH` | 3 | `env_rep_handle` 3 | `src/repmgr/repmgr_method.c:268` |
| `TIMESTAMP_CHECK` | 3 | `env_rep_handle` 3 | `src/rep/rep_util.c:908` |
| `ACQUIRE_WRITE_LOCK` | 2 | `env_lk_handle` 2 | `src/btree/bt_cursor.c:2167` |
| `APP_SET_BASEAPI` | 2 | `env_dbenv` 2, `env_reginfo` 2, `env_rep_handle` 2, `env_thr_hashtab` 2 | `src/rep/rep_method.c:1536` |
| `CHECK_MTX_THREAD` | 2 | `env_thr_hashtab` 2 | `src/mutex/mut_tas.c:131` |
| `IS_CLIENT_PGRECOVER` | 2 | `env_rep_handle` 2 | `src/mp/mp_bh.c:317` |
| `MASTER_ONLY` | 2 | `env_dbenv` 2 | `src/rep/rep_record.c:638` |
| `PANIC_ISSET` | 2 | `env_dbenv` 2, `env_reginfo` 2 | `src/env/env_open.c:468` |
| `REGISTRY_EXCL_UNLOCK` | 2 | `env_dbenv` 2 | `src/env/env_register.c:169` |
| `REGISTRY_UNLOCK` | 2 | `env_dbenv` 2 | `src/env/env_register.c:286` |
| `REP_PRINT_MESSAGE` | 2 | `env_dbenv` 2 | `src/rep/rep_record.c:267` |
| `TXN_SI_PAST_CHECK` | 2 | `env_lk_handle` 2, `env_tx_handle` 2 | `src/lock/lock.c:917` |
| `VISIBLE_LSN` | 2 | `env_tx_handle` 2 | `src/mp/mp_stat.c:641` |
| `ACQUIRE` | 1 | `env_lk_handle` 1 | `src/heap/heap.c:601` |
| `BH_VISIBLE` | 1 | `env_tx_handle` 1 | `src/mp/mp_fget.c:318` |
| `CFG_GET_LONG` | 1 | `env_dbenv` 1 | `src/env/env_config.c:355` |
| `FIRST_OFFSET` | 1 | `env_crypto_handle` 1 | `src/log/log_verify.c:253` |
| `IS_MAX_LSN` | 1 | `env_lk_handle` 1, `env_tx_handle` 1 | `src/lock/lock.c:240` |
| `LOG_HDR_SUM` | 1 | `env_crypto_handle` 1 | `src/log/log_put.c:782` |
| `MP_GET_REGION` | 1 | `env_mp_handle` 1 | `src/mp/mp_fget.c:728` |
| `MUTEX_IS_OWNED` | 1 | `env_dbenv` 1, `env_mutex `src/lock/lock.c:2168` |
| `REGISTRY_EXCL_LOCK` | 1 | `env_dbenv` 1 | `src/env/env_register.c:142` |
| `TXN_SI_CONCURRENT` | 1 | `env_lk_handle` 1, `env_tx_handle` 1 | `src/lock/lock.c:890` |

## Local assignment index

The following tables are a lookup aid for the 3,510 sites above. Within a file the same spelling and type can appear in several functions. Each line denotes the left-hand identifier, grouped only for display. **P** is a pointer or address candidate, **V** a value copy and **W** a variable with further writes or address use. **P1** marks the stricter 154-site ENV shortlist. **Pᵐ** flags a possible macro-only reference for an ENV binding. These last two are subsets of P. Review the full function including disabled branches and implicit uses before editing any entry.

### `src/btree/bt_compact.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 31, 70, 257, 347, 724, 859, 1148, 1254, 1624 | `__bam_truncate_root_page` |
| W | `bo` | `BOVERFLOW *` | `(BOVERFLOW *)(bi->data)` | 35 | `__bam_truncate_root_page` |
| W | `pgnop` | `db_pgno_t *` | `&bo->pgno` | 36, 45 | `__bam_truncate_root_page` |
| W | `tlen` | `uint32_t` | `bo->tlen` | 37, 46 | `__bam_truncate_root_page` |
| W | `pgnop` | `db_pgno_t *` | `&bi->pgno` | 41 | `__bam_truncate_root_page` |
| P | `dbmp` | `DB_MPOOLFILE *` | `dbp->mpf` | 71, 725, 1255, 1626 | `__bam_compact_dups` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 76, 142, 229, 349, 473, 726, 862, 1149, 1256, 2405 | `__bam_compact_dups` |
| W | `pgno` | `db_pgno_t` | `bo->pgno` | 101 | `__bam_compact_dups` |
| P | `t` | `BTREE *` | `dbc->dbp->bt_internal` | 230 | `__bam_compact_isdone` |
| P | `env` | `ENV *` | `dbp->env` | 348, 860, 1625 | `__bam_savekey` |
| W | `pg` | `PAGE *` | `cp->csp->page` | 350, 508, 556, 728, 737, 864, 1041, 1643, 1820, 1924, 1953, 1967, 2057, 2078, 2112, 2217 | `__bam_savekey` |
| W | `data` | `uint8_t *` | `bi->data` | 364, 409 | `__bam_savekey` |
| W | `len` | `uint32_t` | `bi->len` | 365, 410 | `__bam_savekey` |
| W | `pgno` | `db_pgno_t` | `bi->pgno` | 376 | `__bam_savekey` |
| W | `data` | `uint8_t *` | `bk->data` | 399 | `__bam_savekey` |
| W | `len` | `uint32_t` | `bk->len` | 400 | `__bam_savekey` |
| P | `bt` | `BTREE *` | `dbp->bt_internal` | 463 | `__bam_truncate_ipages` |
| P | `ncp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)ndbc->internal` | 727, 863, 1150, 1257 | `__bam_merge_pages` |
| W | `npg` | `PAGE *` | `ncp->csp->page` | 729, 738, 880, 1042, 1271 | `__bam_merge_pages` |
| P | `t` | `BTREE *` | `dbp->bt_internal` | 861 | `__bam_merge_records` |
| W | `pfree` | `uint32_t` | `dbp->pgsize` | 958, 1331 | `__bam_merge_records` |
| W | `func` | `size_t (*)(DB *, const DBT *, const DBT *)` | `t->bt_prefix` | 990 | `__bam_merge_records` |
| P | `pg` | `PAGE *` | `cp->csp->page` | 1151, 1266 | `__bam_merge` |
| P | `npg` | `PAGE *` | `ncp->csp->page` | 1152 | `__bam_merge` |
| P | `bo` | `BOVERFLOW *` | `(BOVERFLOW *)(bi->data)` | 1207 | `__bam_truncate_internal_overflow` |
| P | `save_csp` | `EPG *` | `cp->csp` | 1264 | `__bam_merge_internal` |
| W | `nsave_csp` | `EPG *` | `ncp->csp` | 1269 | `__bam_merge_internal` |
| W | `epg` | `EPG *` | `ncp->csp` | 1311, 1315, 1342 | `__bam_merge_internal` |
| W | `nrecs` | `int32_t` | `(int32_t)bip->nrecs` | 1411 | `__bam_merge_internal` |
| W | `nrecs` | `int32_t` | `(int32_t)rk->nrecs` | 1420 | `__bam_merge_internal` |
| W | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 1627 | `__ba`c_data->compact_pages_free` | 1628 | `__bam_compact_int` |
| W | `next_recno` | `db_recno_t` | `cp->recno` | 1645, 2013, 2183, 2271 | `__bam_compact_int` |
| W | `ncp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)ndbc->internal` | 1797, 1871, 1918, 2132, 2275, 2350 | `__bam_compact_int` |
| W | `epg` | `EPG *` | `cp->sp` | 1987 | `__bam_compact_int` |
| P | `dbmp` | `DB_MPOOLFILE *` | `dbc->dbp->mpf` | 2404 | `__bam_compact_opd` |
| V | `level` | `int` | `dpg->level` | 2414 | `__bam_compact_opd` |

### `src/btree/bt_compare.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 62 | `__bam_cmp` |
| W | `bo` | `BOVERFLOW *` | `(BOVERFLOW *)(bi->data)` | 118 | `__bam_cmp` |
| W | `p2` | `uint8_t *` | `b->data` | 158, 174 | `__bam_defcmp` |

### `src/btree/bt_compress.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `ptr` | `uint8_t *` | `(uint8_t *)destbuf->data` | 255 | `__bam_compress_marshal_data` |
| W | `k` | `const uint8_t *` | `(const uint8_t *)key->data` | 308 | `__bam_defcompress` |
| W | `p` | `const uint8_t *` | `(const uint8_t *)prevKey->data` | 309 | `__bam_defcompress` |
| W | `k` | `const uint8_t *` | `(const uint8_t *)data->data` | 319 | `__bam_defcompress` |
| W | `p` | `const uint8_t *` | `(const uint8_t *)prevData->data` | 320 | `__bam_defcompress` |
| W | `ptr` | `uint8_t *` | `(uint8_t *)dest->data` | 335, 358 | `__bam_defcompress` |
| W | `s` | `uint8_t *` | `(uint8_t *)compressed->data` | 400 | `__bam_defdecompress` |
| W | `d` | `uint8_t *` | `(uint8_t *)destData->data` | 441 | `__bam_defdecompress` |
| W | `d` | `uint8_t *` | `(uint8_t *)destKey->data` | 491 | `__bam_defdecompress` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 526, 562, 657, 697, 754, 829, 1044, 1223, 1425, 1486, 1518, 1555, 1596, 1657, 1692, 1752, 1789, 1840, 1891, 2058, 2223, 2366, 2421 | `__bamc_start_decompress` |
| P | `db` | `DB *` | `dbc->dbp` | 563 | `__bamc_next_decompress` |
| P | `dbp` | `DB *` | `dbc->dbp` | 656, 830, 1045, 1224, 1487, 1519, 1597, 1658, 1693, 1753, 1892, 2059, 2222, 2420, 2669 | `__bamc_compress_seek` |
| P | `cp_n` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc_n->internal` | 760, 2679 | `__bamc_compress_relocate` |
| P | `env` | `ENV *` | `dbc->env` | 828, 1043, 1222, 2060 | `__bamc_compress_merge_insert` |
| P | `t` | `BTREE *` | `(BTREE *)dbp->bt_internal` | 1488, 1520, 1598, 1659, 2670 | `__bamc_compress_get_prev_dup` |
| W | `key` | `DBT *` | `&cp->del_key` | 2373 | `__bamc_compress_count` |
| W | `key` | `DBT *` | `cp->currentKey` | 2375 | `__bamc_compress_count` |
| P | `ocp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)other_dbc->internal` | 2422 | `__bamc_compress_cmp` |
| P | `dbp` | `DB *` | `new_dbc->dbp` | 2475 | `__bamc_compress_dup` |
| P | `orig` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)orig_dbc->internal` | 2477 | `__bamc_compress_dup` |
| P | `new` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)new_dbc->internal` | 2478 | `__bamc_compress_dup` |
| P | `env` | `ENV *` | `dbp->env` | 2546 | `__bam_compress_salvage` |
| W | `compcursor` | `uint8_t *` | `(uint8_t *)data->data` | 2564 | `__bam_compress_salvage` |

### `src/btree/bt_conv.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `pginfo` | `DB_PGINFO *` | `(DB_PGINFO *)cookie->data` | 25, 43 | `__bam_pgin` |

### `src/btree/bt_curadj.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 38 | `__bam_ca_delete_func` |
| P | `cp` | `DBC_INTERNAL *` | `dbc->internal` | 152, 447, 515 | `__bam_ca_di_func` |
| P | `dbp` | `DB *` | `my_dbc->dbp` | 178, 313, 420, 479 | `__bam_ca_di` |
| P | `orig_cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 206, 269, 342 | `__bam_opd_cursor` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc_nopd->internal` | 222 | `__bam_opd_cursor` |
| P | `dbp` | `DB *bam_ca_dup_func` |

### `src/btree/bt_cursor.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 168, 251, 309, 338, 657, 695, 789, 931, 1224, 1263, 1502, 1601, 1668, 1933, 2013, 2091, 2471, 2505, 2557, 2657, 2954, 3090 | `__bamc_next` |
| V | `pagesize` | `uint32_t` | `dbc->dbp->pgsize` | 337 | `__bam_bulk` |
| P | `dbuf` | `uint8_t *` | `data->data` | 345 | `__bam_bulk` |
| W | `space` | `uint32_t` | `data->ulen` | 349 | `__bam_bulk` |
| W | `indx` | `db_indx_t` | `cp->indx` | 381, 462, 558, 1935, 2676, 2807, 2814 | `__bam_bulk` |
| W | `pg` | `PAGE *` | `cp->page` | 382, 463, 559 | `__bam_bulk` |
| W | `key_size` | `uint32_t` | `bo->tlen` | 432 | `__bam_bulk` |
| W | `key_size` | `uint32_t` | `bk->len` | 476 | `__bam_bulk` |
| W | `size` | `uint32_t` | `bo->tlen` | 529, 2842 | `__bam_bulk` |
| P | `dbp` | `DB *` | `dbc->dbp` | 655, 693, 787, 928, 1262, 1501, 1599, 1666, 1878, 1932, 2012, 2090, 2149, 2555, 2655, 2783, 2953, 3088 | `__bamc_getstack` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 656, 694, 930, 1600, 1667, 1879, 2150, 2656, 3089 | `__bamc_getstack` |
| P | `env` | `ENV *` | `dbp->env` | 929 | `__bamc_close` |
| P | `cp_c` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc_c->internal` | 1060 | `__bamc_close` |
| P | `t` | `BTREE *` | `dbp->bt_internal` | 1264, 2423, 2556 | `__bamc_search` |
| W | `bt_lpgno` | `db_pgno_t` | `cp->pgno` | 1323 | `__bamc_search` |
| W | `bt_lpgno` | `db_pgno_t` | `t->bt_lpgno` | 1337 | `__bamc_search` |
| W | `h` | `PAGE *` | `cp->page` | 1362, 2014, 2029, 2092, 2123 | `__bamc_search` |
| W | `top` | `db_indx_t` | `cp->indx` | 1542 | `__bam_getboth_finddatum` |
| V | `orig_pgno` | `db_pgno_t` | `cp->pgno` | 1669 | `__bamc_get` |
| V | `orig_indx` | `db_indx_t` | `cp->indx` | 1670 | `__bamc_get` |
| P | `h` | `PAGE *` | `cp->page` | 1934 | `__bam_dup_alldeleted` |
| V | `indx` | `db_indx_t` | `cp->indx` | 2015, 2093 | `__bam_rekey_slot` |
| W | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 2151, 2784 | `__bamc_put` |
| W | `root_pgno` | `db_pgno_t` | `cp->root` | 2152 | `__bamc_put` |
| W | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)cp->opd->internal` | 2456 | `__bamc_put` |
| P | `env` | `ENV *` | `dbc->env` | 2497, 2631 | `__bamc_init` |
| P | `bcp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 2632 | `__bamc_cmp` |
| P | `obcp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)other_dbc->internal` | 2633 | `__bamc_cmp` |
| P | `orig` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)orig_dbc->internal` | 2730 | `__bamc_dup` |
| P | `new` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)new_dbc->internal` | 2731 | `__bamc_dup` |
| W | `opd` | `DBC *` | `cp->opd` | 2785 | `__bam_bulk_duplicates` |
| V | `pagesize` | `uint32_t` | `opd->dbp->pgsize` | 2795 | `__bam_bulk_duplicates` |
| W | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)opd->internal` | 2796 | `__bam_bulk_duplicates` |
| P | `pg` | `PAGE *` | `cp->page` | 2813 | `__bam_bulk_duplicates` |
| W | `size` | `uint32_t` | `bk->len` | 2876 | `__bam_bulk_duplicates` |
| P | `ocp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)cp->opd->internal` | 3002 | `__bam_getlte` |

### `src/btree/bt_delete.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 64, 157, 202 | `__bam_ditem` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 203 | `__bam_dpages` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 204, 471 | `__bam_dpages` |
| W | `stack_epg` | `EPG *` | `cp->sp` | 220 | `__bam_dpages` |
| W | `stack_epg` | `EPG *` | `cp->csp` | 222 | `__bam_dpages` |
| P | `save_sp` | `EPG *` | `cp->csp` | 255 | `__bam_dpages` |
| W | `epg` | `EPG *` | `cp->sp` | 275 | `__bam_dpages` |
| W | `root_pgno` | `db_pgno_t` | `cp->root` | 359 | `__bam_dpages` |
| W | `pgno` | `db_pgno_t` | `bi->pgno` | 376 | `__bam_dpages` |
| P | `env` | `ENV *` | `dbc->env` | 470 | `__bam_pupdate` |

### `src/btree/bt_method.c`

| Class | Local | Type | Source esignment lines | First function |
|---|---|---|---|---|---|
| P | `t` | `BTREE *` | `dbp->bt_internal` | 26, 46, 63, 79, 98, 120, 135, 156, 182, 203, 218, 347, 418, 444, 496, 574, 602 | `__bam_set_bt_minkey` |
| P | `q` | `QUEUE *` | `dbp->q_internal` | 160, 186, 571, 599 | `__ram_set_re_len` |
| W | `s` | `BAM_RSNAP *` | `t->bt_rsnap` | 299 | `__bam_db_close` |
| W | `snext` | `BAM_RSNAP *` | `s->next` | 300, 304 | `__bam_db_close` |
| W | `s` | `BAM_RSNAP *` | `t->bt_rsnap_free` | 303 | `__bam_db_close` |
| P | `s` | `BTREE *` | `src->bt_internal` | 508 | `__bam_copy_config` |
| P | `d` | `BTREE *` | `dst->bt_internal` | 509 | `__bam_copy_config` |

### `src/btree/bt_open.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `t` | `BTREE *` | `dbp->bt_internal` | 66, 277, 367 | `__bam_open` |
| P | `env` | `ENV *` | `dbp->env` | 103, 366, 442 | `__bam_metachk` |
| V | `vers` | `uint32_t` | `btm->dbmeta.version` | 109 | `__bam_metachk` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 279, 443 | `__bam_read_root` |
| P | `env` | `ENV *` | `mdbp->env` | 544 | `__bam_new_subdb` |
| P | `mpf` | `DB_MPOOLFILE *` | `mdbp->mpf` | 545 | `__bam_new_subdb` |
| W | `lsn` | `DB_LSN` | `meta->dbmeta.lsn` | 561 | `__bam_new_subdb` |

### `src/btree/bt_put.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 65, 180, 275, 402, 447, 915, 970, 1047 | `__bam_build` |
| P | `t` | `BTREE *` | `dbp->bt_internal` | 66, 451 | `__bam_build` |
| P | `rdata` | `DBT *` | `&dbc->my_rdata` | 69 | `__bam_build` |
| W | `tlen` | `uint32_t` | `dbt->doff` | 96, 123, 146 | `__bam_build` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 276, 449 | `__bam_dup_convert` |
| P | `env` | `ENV *` | `dbp->env` | 448 | `__bam_iitem` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 450 | `__bam_iitem` |
| W | `h` | `PAGE *` | `cp->page` | 452 | `__bam_iitem` |
| W | `indx` | `db_indx_t` | `cp->indx` | 453 | `__bam_iitem` |
| W | `data_size` | `uint32_t` | `t->re_len` | 480 | `__bam_iitem` |
| V | `len` | `uint32_t` | `bk->len` | 917 | `__bam_ritem` |
| P | `dp` | `uint8_t *` | `bk->data` | 918 | `__bam_ritem` |
| V | `type` | `uint8_t` | `bk->type` | 919 | `__bam_ritem` |
| W | `t` | `uint8_t *` | `data->data` | 932 | `__bam_ritem` |
| W | `bi` | `BINTERNAL *` | `(BINTERNAL *)hdr->data` | 983 | `__bam_ritem_nolog` |
| P | `bn` | `BINTERNAL *` | `(BINTERNAL *)hdr->data` | 1050 | `__bam_irep` |

### `src/btree/bt_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `file_dbp` | `DB *` | `rec.dbp` | 162, 474, 784, 1063, 1183, 1251, 1332, 1407, 1526, 1596, 1658, 1721, 1809, 1975 | `__bam_split_recover` |
| V | `parent_pgno` | `db_pgno_t` | `argp->ppgno` | 198, 510 | `__bam_split_recover` |
| W | `plsnp` | `DB_LSN *` | `&argp->plsn` | 221, 533 | `__bam_split_recover` |
| V | `root_pgno` | `db_pgno_t` | `argp->root_pgno` | 813, 1074 | `__bam_split_42_recover` |
| W | `dp` | `uint8_t *` | `bk->data` | 1438, 1467 | `__bam_repl_recover` |
| W | `len` | `uint32_t` | `bk->len` | 1439, 1468 | `__bam_repl_recover` |
| W | `p` | `uint8_t *` | `dbt.data` | 1446, 1475 | `__bam_repl_recover` |
| W | `bn` | `BINTERNAL *` | `(BINTERNAL *)argp->hdr.data` | 1551 | `__bam_irep_recover` |
| W | `bn` | `BINTERNAL *` | `(BINTERNAL *)argp->old.data` | 1558 | `__bam_irep_recover` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)rdbc->internal` | 175adj_recover` |
| W | `ninp` | `db_indx_t *` | `argp->ind.data` | 1854, 1938 | `__bam_merge_44_recover` |

### `src/btree/bt_recno.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `t` | `BTREE *` | `dbp->bt_internal` | 106, 187, 908, 958, 997 | `__ram_open` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 149, 186, 334, 573, 725, 740, 1238 | `__ram_append` |
| P | `dbp` | `DB *` | `dbc->dbp` | 185, 333, 571, 873, 907, 1147 | `__ramc_del` |
| P | `env` | `ENV *` | `dbp->env` | 572, 831, 957, 998 | `__ramc_put` |
| P | `arg` | `void *` | `&cp->recno` | 646 | `__ramc_put` |
| P | `cp_arg` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)my_dbc->internal` | 741 | `__ram_ca_setorder` |
| V | `recno` | `db_recno_t` | `cp_arg->recno` | 748, 833 | `__ram_ca_setorder` |
| P | `dbp` | `DB *` | `dbc_arg->dbp` | 830 | `__ram_ca` |
| P | `cp_arg` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc_arg->internal` | 832 | `__ram_ca` |
| P | `rdata` | `DBT *` | `&dbc->my_rdata` | 937 | `__ram_update` |
| W | `delim` | `uint8_t` | `t->re_delim` | 1074 | `__ram_writeback` |
| P | `t` | `BTREE *` | `dbc->dbp->bt_internal` | 1146 | `__ram_sread` |
| V | `was_modified` | `int` | `t->re_modified` | 1148 | `__ram_sread` |
| P | `rdata` | `DBT *` | `&dbc->my_rkey` | 1159 | `__ram_sread` |
| W | `len` | `size_t` | `t->re_len` | 1174 | `__ram_sread` |

### `src/btree/bt_rsearch.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 72, 369, 414 | `__bam_rsearch` |
| P | `env` | `ENV *` | `dbp->env` | 73 | `__bam_rsearch` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 74, 370, 415 | `__bam_rsearch` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 75, 371 | `__bam_rsearch` |
| W | `lock_mode` | `db_lockmode_t` | `cp->csp->lock_mode` | 99 | `__bam_rsearch` |
| W | `lock` | `DB_LOCK` | `cp->csp->lock` | 101 | `__bam_rsearch` |
| W | `h` | `PAGE *` | `cp->csp->page` | 102 | `__bam_rsearch` |
| W | `pg` | `db_pgno_t` | `bi->pgno` | 211, 241 | `__bam_rsearch` |
| W | `h` | `PAGE *` | `cp->sp->page` | 234 | `__bam_rsearch` |
| W | `pg` | `db_pgno_t` | `ri->pgno` | 237, 261 | `__bam_rsearch` |
| W | `epg` | `EPG *` | `cp->sp` | 375 | `__bam_adjust` |
| W | `h` | `PAGE *` | `epg->page` | 376 | `__bam_adjust` |

### `src/btree/bt_search.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 170, 283, 395, 466, 522, 742, 1561 | `__bam_opt_child` |
| V | `psize` | `uint32_t` | `dbp->pgsize` | 171, 416 | `__bam_opt_child` |
| P | `env` | `ENV *` | `dbp->env` | 284, 396, 743 | `__bam_opt_descend` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 285, 397, 523, 744, 1562 | `__bam_opt_descend` |
| P | `ip` | `DB_THREAD_INFO *` | `dbc->thread_info` | 286 | `__bam_opt_descend` |
| P | `t` | `BTREE *` | `dbp->bt_internal` | 398, 467, 748 | `__bam_rsnap_refresh` |
| W | `root_pgno` | `db_pgno_t` | `t->bt_root` | 399 | `__bam_rsnap_refresh` |
| P | `snap` | `BAM_RSNAP *` | `t->bt_rsnap` | 468 | `__bam_rsnap_child` |
| P | `func` | `int (*)(DB *, const DBT *, const DBT *)` | `t->bt_compare` | 486 | `__bam_rsnap_child` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 524, 745, 1563 | `__bam_get_root` |
| W | `lock_mode` | `db_lockmode_t` | `cp->csp->lock_mode` | 872 | `__bam_search` |
| W | `h` | `PAGE *` | `cp->csp->page` | 874 | `__bam_search` |
| W | `lock` | `DB_LOCK` | `cp->csp->locm_search` |
| W | `h` | `PAGE *` | `cp->sp->page` | 1087, 1097 | `__bam_search` |
| W | `lock` | `DB_LOCK` | `cp->sp->lock` | 1099 | `__bam_search` |
| W | `epg` | `EPG *` | `cp->sp` | 1571 | `__bam_stkrel` |

### `src/btree/bt_split.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 67, 567, 767 | `__bam_split` |
| P | `dbp` | `DB *` | `dbc->dbp` | 204, 330, 566, 699, 766, 1043 | `__bam_root` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 205, 331 | `__bam_root` |
| P | `bc` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 419 | `__bam_page` |
| W | `save_lsn` | `DB_LSN` | `alloc_rp->lsn` | 485 | `__bam_page` |
| W | `save_lsn` | `DB_LSN` | `cp->page->lsn` | 491 | `__bam_page` |
| W | `child_bo` | `BOVERFLOW *` | `(BOVERFLOW *)child_bi->data` | 591, 831 | `__bam_broot` |
| P | `t` | `BTREE *` | `dbp->bt_internal` | 768 | `__bam_pinsert` |
| P | `ppage` | `PAGE *` | `parent->page` | 769 | `__bam_pinsert` |
| W | `nksize` | `uint32_t` | `child_bk->len` | 869, 912 | `__bam_pinsert` |
| W | `func` | `size_t (*)(DB *, const DBT *, const DBT *)` | `t->bt_prefix` | 899 | `__bam_pinsert` |
| P | `pp` | `PAGE *` | `cp->page` | 1044 | `__bam_psplit` |

### `src/btree/bt_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 35, 216, 299, 505 | `__bam_stat` |
| P | `env` | `ENV *` | `dbp->env` | 36, 217 | `__bam_stat` |
| P | `t` | `BTREE *` | `dbp->bt_internal` | 39 | `__bam_stat` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 43, 506 | `__bam_stat` |
| W | `pgno` | `db_pgno_t` | `meta->dbmeta.free` | 65 | `__bam_stat` |
| W | `pgno` | `db_pgno_t` | `h->next_pgno` | 71 | `__bam_stat` |
| P | `env` | `ENV *` | `dbc->env` | 400 | `__bam_print_cursor` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 401, 442 | `__bam_print_cursor` |
| W | `sp` | `EPG *` | `cp->sp` | 450 | `__bam_key_range` |

### `src/btree/bt_upgrade.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 26 | `__bam_30_btreemeta` |

### `src/btree/bt_verify.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 34, 218, 308, 396, 508, 868, 1196, 1314, 1919, 2053, 2431 | `__bam_vrfy_meta` |
| W | `len` | `uint32_t` | `bk->len` | 268 | `__ram_vrfy_leaf` |
| W | `himark` | `uint32_t` | `dbp->pgsize` | 410, 544, 2092 | `__ram_vrfy_inp` |
| P | `bt` | `BTREE *` | `(BTREE *)dbp->bt_internal` | 888 | `__bam_vrfy_itemorder` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 897, 1315, 2482 | `__bam_vrfy_itemorder` |
| W | `cpgno` | `db_pgno_t` | `bi->pgno` | 901 | `__bam_vrfy_itemorder` |
| W | `func` | `int (*)(DB *, const DBT *, const DBT *)` | `bt->bt_compare` | 911, 915 | `__bam_vrfy_itemorder` |
| W | `bo` | `BOVERFLOW *` | `(BOVERFLOW *)(bi->data)` | 962 | `__bam_vrfy_itemorder` |
| W | `buf2` | `void *` | `p2->data` | 1047 | `__bam_vrfy_itemorder` |
| P | `pgset` | `DB *` | `vdp->pgset` | 1198, 1859 | `__bam_vrfy_structure` |
| V | `root` | `db_pgno_t` | `mip->root` | 1214 | `__bam_vrfy_structure` |
| W | `level` | `uint32_t` | `pip->bt_level` | 1331 | `__bam_vrfy_subtree` |
| W | `prev_pgno` | `db_pgno_t` | `vdp->prev_pgno` | 1352 | `__bam_vrfy_subtree` |
| W | `next_pgno` | `db_pgno_t` | `vdp->next_pgno` | 1353 | `__bam_vrfy_subtree` |
| W | `leaf_type` | `uint8_t` | `vdp->leaf_type` | 1354 | `__bam_vrfy_subtree` |
| W | `nrecs` | `db_recno_t` | `pip->rec_cnt` | 1761 | `__bam_vrfy_subtree` |
| W | `bo` | `BOVERFLOW *` | `(BOVERFLOW *)lp->data` | 1965 | `__bam_vrfy_treeorder` |
| W | `bo` | `BOVERFLOW *` | `(BOVERFLOW *)rp->data` | 1998 | `__bam_vrfy_treeorder` |
| W | `ovfl_bufsz` | `uint32_t` | `dbp->pgsize` | 2079 | `__bam_salvage` |
| W | `current` | `db_pgno_t` | `btmeta->root` | 2486 | `__bam_meta2pgset` |
| W | `current` | `db_pgno_t | 2505 | `__bam_meta2pgset` |
| W | `current` | `db_pgno_t` | `ri->pgno` | 2508 | `__bam_meta2pgset` |

### `src/common/db_err.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 110, 135, 791 | `__env_panic_msg` |
| P | `env` | `ENV *` | `dbp->env` | 536 | `__db_check_txn` |
| P | `env` | `ENV *` | `dbc->env` | 698 | `__dbc_logging` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 699 | `__dbc_logging` |
| P | `rep` | `REP *` | `db_rep->region` | 718 | `__dbc_logging` |

### `src/crypto/aes_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 195 | `__aes_init` |
| P | `aes` | `AES_CIPHER *` | `(AES_CIPHER *)db_cipher->data` | 214 | `__aes_derivekeys` |

### `src/crypto/crypto.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 31, 120 | `__crypto_region_init` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 32, 156 | `__crypto_region_init` |
| P | `renv` | `REGENV *` | `infop->primary` | 33, 157, 355 | `__crypto_region_init` |
| P | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 34, 132, 258 | `__crypto_region_init` |
| P | `infop` | `REGINFO *` | `env_src->env_reginfo` | 354 | `__crypto_set_passwd` |

### `src/crypto/rijndael/rijndael-api-fst.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `iv` | `u8 *` | `cipher->IV` | 117, 132, 195 | `__db_blockEncrypt` |
| P | `iv` | `u8 *` | `cipher->IV` | 267 | `__db_blockDecrypt` |

### `src/db/crdel_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `file_dbp` | `DB *` | `rec.dbp` | 47 | `__crdel_metasub_recover` |
| P | `fileid` | `uint8_t *` | `argp->fid.data` | 229 | `__crdel_inmem_rename_recover` |

### `src/db/db.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `mdbp->env` | 147 | `__db_master_update` |
| W | `t_pgno` | `db_pgno_t` | `sdbp->meta_pgno` | 338 | `__db_master_update` |
| P | `env` | `ENV *` | `dbp->env` | 373, 410, 535, 678, 739, 1238 | `__env_dbreg_setup` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 411 | `__env_setup` |
| W | `maxid` | `uint32_t` | `ldbp->adj_fileid` | 497 | `__env_setup` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 613 | `__env_mpool` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 740 | `__db_refresh` |
| W | `renv` | `REGENV *` | `infop->primary` | 742 | `__db_refresh` |
| P | `fdbp` | `DB *` | `sdbp->s_foreign` | 1186 | `__db_disassociate_foreign` |

### `src/db/db_am.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 103, 482, 846 | `__db_cursor_int` |
| W | `cp` | `DBC_INTERNAL *` | `dbc->internal` | 252, 401 | `__db_cursor_int` |
| W | `nskey` | `uint32_t` | `skey.size` | 959 | `__db_associate` |
| W | `tskeyp` | `DBT *` | `(DBT *)skey.data` | 960 | `__db_associate` |
| P | `primary` | `DB *` | `sdbp->s_primary` | 1025 | `__db_secondary_close` |
| P | `env` | `ENV *` | `primary->env` | 1026 | `__db_secondary_close` |
| P | `env` | `ENV *` | `fdbp->env` | 1066 | `__db_associate_foreign` |

### `src/db/db_backup.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 116, 188, 301, 430, 580, 629 | `backup_dir_clean` |
| P | `backup` | `DB_BACKUP *` | `env->env_backup_handle` | 189 | `backup_data_copy` |
| P | `savecall` | `void (*)(const DB_ENV *, const char *, const char *)` | `dbenv->db_errcall` | 378 | `backup_read_data_dir` |
| P | `savefile` | `FILE *` | `dbenv->db_errfile` | 380 | `backup_read_data_dir` |
| W | `logd` | `char *` | `env->env_db_home` | 441 | `backup_re*` | `dbenv->db_data_dir` | 643 | `__db_backup` |

### `src/db/db_cam.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 80, 189, 385, 443, 732, 1095, 1134, 1222, 1276, 1342, 1593, 1834, 2127, 2703, 2831 | `__dbc_close` |
| P | `env` | `ENV *` | `dbp->env` | 81, 190, 386, 560, 733, 1096, 1135, 1223, 1277, 1343, 1594, 2003, 2704, 2832, 3132 | `__dbc_close` |
| P | `cp` | `DBC_INTERNAL *` | `dbc->internal` | 82 | `__dbc_close` |
| P | `opd` | `DBC *` | `cp->opd` | 83 | `__dbc_close` |
| P | `env` | `ENV *` | `dbc->env` | 235, 335, 496 | `__dbc_cmp` |
| W | `dbc_int` | `DBC_INTERNAL *` | `dbc->internal` | 262 | `__dbc_cmp` |
| W | `odbc_int` | `DBC_INTERNAL *` | `other_dbc->internal` | 263 | `__dbc_cmp` |
| W | `curr_dbc` | `DBC *` | `dbc_int->opd` | 284 | `__dbc_cmp` |
| W | `curr_odbc` | `DBC *` | `odbc_int->opd` | 285 | `__dbc_cmp` |
| W | `dbc_int` | `DBC_INTERNAL *` | `dbc_int->opd->internal` | 286 | `__dbc_cmp` |
| W | `odbc_int` | `DBC_INTERNAL *` | `odbc_int->opd->internal` | 287 | `__dbc_cmp` |
| P | `opd` | `DBC *` | `dbc->internal->opd` | 459 | `__dbc_idel` |
| P | `dbp` | `DB *` | `dbc_orig->dbp` | 558 | `__dbc_idup` |
| P | `int_n` | `DBC_INTERNAL *` | `dbc_n->internal` | 569 | `__dbc_idup` |
| P | `int_orig` | `DBC_INTERNAL *` | `dbc_orig->internal` | 570 | `__dbc_idup` |
| P | `dbp` | `DB *` | `dbc_parent->dbp` | 648 | `__dbc_newopd` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 734, 2128 | `__dbc_iget` |
| W | `cp` | `DBC_INTERNAL *` | `dbc->internal` | 784 | `__dbc_iget` |
| W | `opd` | `DBC *` | `cp->opd` | 790 | `__dbc_iget` |
| W | `cp_n` | `DBC_INTERNAL *` | `dbc_n->internal` | 884, 1007 | `__dbc_iget` |
| V | `orig_ulen` | `uint32_t` | `data->ulen` | 980 | `__dbc_iget` |
| W | `cp` | `DBC_INTERNAL *` | `ddbc->internal` | 1033 | `__dbc_iget` |
| W | `size` | `uint32_t` | `data->size` | 1294 | `__dbc_put_fixed_len` |
| W | `size` | `uint32_t` | `out_data->size` | 1316 | `__dbc_put_fixed_len` |
| W | `nskey` | `uint32_t` | `skeyp->size` | 1402, 1415 | `__dbc_put_secondaries` |
| W | `tskeyp` | `DBT *` | `(DBT *)skeyp->data` | 1414, 1816 | `__dbc_put_secondaries` |
| W | `opd` | `DBC *` | `dbc_n->internal->opd` | 1930, 2171 | `__dbc_iput` |
| P | `oldopd` | `DBC *` | `dbc_n->internal->opd` | 1963 | `__dbc_iput` |
| P | `dbp` | `DB *` | `sdbp->s_primary` | 2002 | `__dbc_del_oldskey` |
| W | `toldskeyp` | `DBT *` | `(DBT *)oldskey.data` | 2022 | `__dbc_del_oldskey` |
| W | `noldskey` | `uint32_t` | `oldskey.size` | 2023 | `__dbc_del_oldskey` |
| W | `nskey` | `uint32_t` | `skey->size` | 2030 | `__dbc_del_oldskey` |
| P | `internal` | `DBC_INTERNAL *` | `dbc->internal` | 2129 | `__dbc_cleanup` |
| W | `opd` | `DBC *` | `internal->opd` | 2139 | `__dbc_cleanup` |
| P | `sdbp` | `DB *` | `dbc->dbp` | 2252 | `__dbc_pget` |
| P | `pdbp` | `DB *` | `sdbp->s_primary` | 2253, 2529, 2842, 3040, 3078 | `__dbc_pget` |
| V | `save_pkey_flags` | `uint32_t` | `pkey->flags` | 2331 | `__dbc_pget` |
| W | `save_data` | `DBT *` | `dbc_n->rdata` | 2359 | `__dbc_pget` |
| P | `sdbp` | `DB *` | `sdbc->dbp` | 2528 | `__dbc_pget_recno` |
| P | `env` | `ENV *` | `sdbp->env` | 2530, 3203 | `__dbc_pget_recno` |
| P | `pdbp` | `DB *` | `dbc->dbp->s_primary` | 2624 | `__dbc_del_secondary` |
| P | `env` | `ENV *` | `pdbp->env` | 2625, 3041, 3079, 3106 | `__dbc_del_secondary` |
| W | `tskeyp` | `DBT *` | `(DBT *)skey.data` | 2741 | `__dbc_del_primary` |
| W | `nskey` | `uint32_t` | `skey.size` | 2742 | `__dbc_del_primary` |
| P | `sdbp` | `DB *` | `f_info->dbp` | 2841 | `__dbc_del_foreign` |
| V | `flags` | `uint32_t` | `f_info->flags` | 2843 | `__dbc_del_foreign` |
| P | `first_key` | `DBT *` | `(DBT *)skeyp->data` | 3205 | `__db_check_skeyset` |

### `src/db/db_cds.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `env` | `ENV *` | `txn->mgrp->env` | 52, 65 | `__cdsgroup_commit` |
| P | `locker` | `DB_LOCKER *` | `txn->locker` | 66 | `__cdsgroup_commit` |
| P | `env` | `ENV roup_begin_pp` |

### `src/db/db_compact.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 54 | `__db_compact_int` |
| V | `empty_buckets` | `uint32_t` | `c_data->compact_empty_buckets` | 71 | `__db_compact_int` |
| W | `truncated` | `uint32_t` | `c_data->compact_pages_truncated` | 118 | `__db_compact_int` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 270, 662 | `__db_setup_freelist` |
| P | `dbp` | `DB *` | `dbc->dbp` | 357, 538, 592, 661, 800, 901 | `__db_exchange_page` |
| P | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)dbc->internal` | 483 | `__db_exchange_page` |
| W | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 803, 809 | `__db_relink` |
| W | `nlsnp` | `DB_LSN *` | `&np->lsn` | 824 | `__db_relink` |
| W | `plsnp` | `DB_LSN *` | `&pp->lsn` | 833 | `__db_relink` |
| W | `lock_locker` | `DB_LOCKER *` | `dbp->cur_locker` | 949 | `__db_move_metadata` |
| W | `lock_locker` | `DB_LOCKER *` | `dbc->txn->locker` | 952 | `__db_move_metadata` |
| W | `lock_locker` | `DB_LOCKER *` | `dbp->locker` | 955 | `__db_move_metadata` |
| W | `handle_lock` | `DB_LOCK` | `dbp->handle_lock` | 959 | `__db_move_metadata` |
| P | `ht` | `HASH *` | `dbp->h_internal` | 974 | `__db_move_metadata` |
| P | `bt` | `BTREE *` | `dbp->bt_internal` | 978 | `__db_move_metadata` |

### `src/db/db_conv.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `pginfo` | `DB_PGINFO *` | `(DB_PGINFO *)cookie->data` | 78, 223 | `__db_pgin` |
| P | `env` | `ENV *` | `dbenv->env` | 79, 224 | `__db_pgin` |
| P | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 90, 307, 360 | `__db_pgin` |
| W | `sum_len` | `size_t` | `pginfo->db_pagesize` | 128 | `__db_pgin` |
| W | `pg_len` | `size_t` | `dbp->pgsize` | 339, 387 | `__db_decrypt_pg` |
| W | `key` | `uint8_t *` | `db_cipher->mac_key` | 369 | `__db_encrypt_and_checksum_pg` |
| W | `sum_len` | `size_t` | `dbp->pgsize` | 411 | `__db_encrypt_and_checksum_pg` |
| P | `env` | `ENV *` | `dbp->env` | 474 | `__db_byteswap` |
| W | `bo` | `BOVERFLOW *` | `(BOVERFLOW *)bi->data` | 597, 773 | `__db_byteswap` |

### `src/db/db_dispatch.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 76 | `__db_dispatch` |
| W | `i` | `size_t` | `dtab->ext_size` | 331 | `__db_add_recovery` |
| W | `i` | `size_t` | `dtab->int_size` | 362 | `__db_add_recovery_int` |

### `src/db/db_dup.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 27, 74, 100, 143 | `__db_ditem_nolog` |
| P | `mpf` | `MPOOLFILE *` | `dbp->mpf->mfp` | 144 | `__db_pitem` |

### `src/db/db_iface.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 74, 146, 212, 256, 323, 385, 426, 482, 554, 603, 735, 878, 1095, 1177, 1299, 1457, 1562, 1623, 1676, 1805, 1896, 1971, 2015, 2064, 2097, 2129, 2157, 2199, 2242, 2278, 2436, 2481, 2517, 2585, 2622, 2730 | `__db_associate_pp` |
| P | `renv` | `REGENV *` | `env->env_reginfo->primary` | 272 | `__db_cursor_pp` |
| P | `env` | `ENV *` | `primary->env` | 1027, 1059 | `__db_join_pp` |
| P | `env` | `ENV *` | `fdbp->env` | 1930 | `__db_associate_foreign_arg` |
| P | `dbp` | `DB *` | `dbc->dbp` | 2014, 2062, 2096, 2128, 2156, 2198, 2241, 2277, 2480, 2516, 2584, 2621 | `__dbc_close_pp` |
| P | `txn` | `DB_TXN *` | `dbc->txn` | 2016 | `__dbc_close_pp` |
| P | `odbp` | `DB *` | `other_cursor->dbp` | 2063 | `__dbc_cmp_pp` |

### `src/db/db_join.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `primary->env` | 76 | `__db_join` |
| P | `dbp` | `DB *` | `dbc->dbp` | 240, 285, 353, 674, 739 | `__db_join_close_pp` |
| P | `env` | `ENV *` | `dbp->env` | 241, 286, 354, 675 | `__db_join_close_pp` |
| P | `jc` | `JOIN_CURSOR *` | `(JOIN_CURSOR *)dbc->internal` | 355, 673 | `__db_join_get` |

### `src/db/db_meta.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| V | `save_lsn` | `DB_LSN` | `meta->lsn` | 70 | `__db_init_meta` |
| P | `dbp` | `DB *` | `dbc->dbp` | 96, 265, 581, 854, 968, 991 | `__db_new` |
| P | `env` | `ENV *` | `dbp->env` | 97, 739, 969, 992 | `__db_new` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 98, 266, 582, 740, 855 | `__db_new` |
| W | `last` | `db_pgno_t` | `meta->last_pgno` | 124 | `__db_new` |
| W | `pgno` | `db_pgno_t` | `meta->free` | 134 | `__db_new` |
| W | `newnext` | `db_pgno_t` | `h->next_pgno` | 152 | `__db_new` |
| W | `lsn` | `DB_LSN` | `h->lsn` | 153 | `__db_new` |
| W | `last_pgno` | `db_pgno_t` | `meta->last_pgno` | 315, 361 | `__db_free` |
| W | `next_pgno` | `db_pgno_t` | `meta->free` | 316 | `__db_free` |
| V | `free_pgno` | `db_pgno_t` | `pp->pgno` | 886 | `__db_truncate_freelist` |
| W | `lpgno` | `db_pgno_t` | `meta->last_pgno` | 887 | `__db_truncate_freelist` |
| P | `txn` | `DB_TXN *` | `dbc->txn` | 993 | `__db_lget` |
| P | `env` | `ENV *` | `dbc->env` | 1219 | `__db_lput` |

### `src/db/db_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 144 | `__db_create_internal` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 170 | `__db_create_internal` |
| P | `dbenv` | `DB_ENV *` | `dbp->dbenv` | 500 | `__db_set_create_dir` |
| P | `db_cipher` | `DB_CIPHER *` | `dbp->env->env_crypto_handle` | 590 | `__db_set_encrypt` |
| P | `env` | `ENV *` | `dbp->env` | 724 | `__db_set_flags` |

### `src/db/db_open.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 55, 727 | `__db_open` |
| P | `mpf` | `DB_MPOOLFILE *` | `mdbp->mpf` | 338 | `__db_init_subdb` |
| W | `swap_lsn` | `DB_LSN` | `meta->lsn` | 441 | `__db_chk_meta` |
| V | `magic` | `uint32_t` | `meta->magic` | 442, 490 | `__db_chk_meta` |
| P | `dbp` | `DB *` | `dbc->dbp` | 617 | `__db_reopen` |
| P | `ht` | `HASH *` | `(HASH *)dbp->h_internal` | 646 | `__db_reopen` |
| W | `oldpgno` | `db_pgno_t` | `ht->meta_pgno` | 647 | `__db_reopen` |
| P | `bt` | `BTREE *` | `(BTREE *)dbp->bt_internal` | 649 | `__db_reopen` |
| W | `oldpgno` | `db_pgno_t` | `bt->bt_root` | 650 | `__db_reopen` |
| W | `newpgno` | `db_pgno_t` | `bt->bt_root` | 683 | `__db_reopen` |
| V | `old_flags` | `uint32_t` | `dbp->flags` | 729 | `__db_handle_lock` |

### `src/db/db_overflow.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 77, 231, 359, 399, 469, 549 | `__db_goff` |
| P | `cp` | `DBC_INTERNAL *` | `dbc->internal` | 78 | `__db_goff` |
| P | `env` | `ENV *` | `dbp->env` | 79 | `__db_goff` |
| P | `ip` | `DB_THREAD_INFO *` | `dbc->thread_info` | 80, 470, 550 | `__db_goff` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 81, 233, 360, 400, 471, 552 | `__db_goff` |
| P | `txn` | `DB_TXN *` | `dbc->txn` | 82, 551 | `__db_goff` |
| W | `start` | `uint32_t` | `dbt->doff` | 91 | `__db_goff` |
| W | `needed` | `uint32_t` | `dbt->dlen` | 97 | `__db_goff` |
| W | `curoff` | `uint32_t` | `cp->stream_off` | 147 | `__db_goff` |
| W | `p` | `uint8_t *` | `dbt->data` | 158, 235 | `__db_goff` |
| W | `sz` | `uint32_t` | `dbt->size` | 236 | `__db_poff` |
| W | `pgno` | `db_pgno_t` | `dbc->internal->stream_curr_pgno` | 244 | `__db_poff` |
| W | `space` | `uint32_t` | `dbt->dlen` | 258 | `__db_poff` |
| W | `key_left` | `uint32_t` | `dbt->size` | 491 | `__db_moff` |

### `src/db/db_ovfl_vrfy.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 102 | `__db_vrfy_ovfl_structure` |
| P | `pgset` | `DB *` | `vdp->pgset` | 103 | `__db_vrfy_ovfl_structure` |
| V | `refcount` | `uint32_t` | `pip->refcount` | 119 | `__db_vrfy_ovfl__pgno_t` | `pip->prev_pgno` | 128 | `__db_vrfy_ovfl_structure` |
| V | `next` | `db_pgno_t` | `pip->next_pgno` | 220 | `__db_vrfy_ovfl_structure` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 281 | `__db_safe_goff` |

### `src/db/db_pr.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 56, 146, 510, 1032, 1071 | `__db_dumptree` |
| W | `orig_fp` | `FILE *` | `dbp->dbenv->db_msgfile` | 76 | `__db_dumptree` |
| P | `bt` | `BTREE *` | `dbp->bt_internal` | 157 | `__db_prdb` |
| P | `h` | `HASH *` | `dbp->h_internal` | 178 | `__db_prdb` |
| P | `q` | `QUEUE *` | `dbp->q_internal` | 186 | `__db_prdb` |
| P | `hp` | `HEAP *` | `dbp->heap_internal` | 194 | `__db_prdb` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 217, 248, 368 | `__db_prtree` |
| V | `pagesize` | `uint32_t` | `(uint32_t)dbp->mpf->mfp->pagesize` | 274 | `__db_prpage` |
| W | `pgno` | `db_pgno_t` | `h->next_pgno` | 377 | `__db_meta` |
| W | `p` | `uint8_t *` | `dbtp->data` | 1220, 1233 | `__db_prdbt` |
| W | `env` | `ENV *` | `dbp->env` | 1274 | `__db_prheader` |
| W | `dbtype` | `DBTYPE` | `dbp->type` | 1331 | `__db_prheader` |
| W | `tmp_u_int32` | `uint32_t` | `pip->bt_minkey` | 1374 | `__db_prheader` |
| W | `tmp_u_int32` | `uint32_t` | `pip->h_ffactor` | 1390 | `__db_prheader` |
| W | `tmp_u_int32` | `uint32_t` | `pip->h_nelem` | 1402 | `__db_prheader` |
| W | `tmp_u_int32` | `uint32_t` | `vdp->re_len` | 1460 | `__db_prheader` |
| W | `tmp_int` | `int` | `(int)vdp->re_pad` | 1470 | `__db_prheader` |
| W | `tmp_u_int32` | `uint32_t` | `vdp->page_ext` | 1482 | `__db_prheader` |
| W | `tmp_u_int32` | `uint32_t` | `pip->re_len` | 1513 | `__db_prheader` |
| W | `tmp_int` | `int` | `(int)pip->re_pad` | 1523 | `__db_prheader` |

### `src/db/db_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `file_dbp` | `DB *` | `rec.dbp` | 229, 327, 400, 556, 713, 790, 844, 1256, 1290, 1353, 1436, 1608, 1716, 1846, 2122, 2155, 2189, 2328, 2447, 2731 | `__db_addrem_recover` |
| P | `pglist` | `db_pglist_t *` | `(db_pglist_t *)argp->list.data` | 1446, 1623, 1726 | `__db_pg_trunc_recover` |
| W | `last_pgno` | `db_pgno_t` | `argp->last_pgno` | 1453 | `__db_pg_trunc_recover` |
| W | `pgno` | `db_pgno_t` | `argp->last_pgno` | 1729 | `__db_pg_sort_44_recover` |
| W | `bt` | `BTREE *` | `file_dbp->bt_internal` | 2524, 2672 | `__db_merge_recover` |
| W | `handle_lock` | `DB_LOCK` | `file_dbp->handle_lock` | 2533, 2690 | `__db_merge_recover` |
| P | `ht` | `HASH *` | `file_dbp->h_internal` | 2665 | `__db_merge_recover` |
| W | `pgnop` | `db_pgno_t *` | `&bi->pgno` | 2761, 2766 | `__db_pgno_recover` |
| W | `lp` | `db_pglist_t *` | `(db_pglist_t *)list->data` | 2832 | `__db_pglist_print` |

### `src/db/db_reclaim.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `mpf` | `DB_MPOOLFILE *` | `dbc->dbp->mpf` | 30 | `__db_traverse_big` |
| P | `dbp` | `DB *` | `dbc->dbp` | 63, 96 | `__db_reclaim_callback` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 97 | `__db_truncate_callback` |

### `src/db/db_remove.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 36 | `__env_dbremove_pp` |
| P | `env` | `ENV *` | `dbp->env` | 140, 208, 281, 407 | `__db_remove_pp` |

### `src/db/db_rename.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 35 | `__env_dbrename_pp` |
| P | `env` | `ENV *` | `dbp->env` | 133, 202, 287 | `__db_rename_pp` |

### `src/db/db_ret.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| V | `pgsize` | `size_t` | `dbp->pgsize` | 36 | `__db_ret_okitem` |
| P | `dbp` | `DB *` | `dbc->dbp` | 143 | `__db_ret` |
| W | `len` | `uint32_t` | `hdr->size` | 170 | `__db_ret` |
| W | `len` | `uint32_t` | `b| `data` | `void *` | `bk->data` | 182 | `__db_ret` |

### `src/db/db_setid.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 26 | `__env_fileid_reset_pp` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 159 | `__env_fileid_reset` |

### `src/db/db_setlsn.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 29 | `__env_lsn_reset_pp` |

### `src/db/db_sort_multiple.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `t` | `BTREE *` | `(BTREE *)db->bt_internal` | 25 | `__db_compare_both` |
| P | `env` | `ENV *` | `db->env` | 101 | `__db_quicksort` |

### `src/db/db_stati.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 38, 74, 121, 145, 206, 278, 340, 398 | `__db_stat_pp` |
| P | `dbp` | `DB *` | `dbc->dbp` | 397 | `__db_print_citem` |
| P | `cp` | `DBC_INTERNAL *` | `dbc->internal` | 399 | `__db_print_citem` |

### `src/db/db_truncate.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 33, 117 | `__db_truncate_pp` |

### `src/db/db_upg.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 28, 102, 154, 417, 450 | `__db_upgrade_pp` |
| W | `fhp` | `DB_FH *` | `dbp->mpf->fhp` | 318 | `__db_upgrade` |

### `src/db/db_vrfy.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 78, 106, 166, 399, 472, 655, 861, 1039, 1121, 1155, 1291, 1425, 1498, 1613, 1758, 1879, 1924, 2061, 2158, 2290, 2385, 2535 | `__db_verify_internal` |
| W | `freelist` | `db_pgno_t` | `meta->free` | 607 | `__db_vrfy_pagezero` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 656, 1614, 1925, 2233, 2293, 2386, 2536, 2618 | `__db_vrfy_walkpages` |
| P | `pgset` | `DB *` | `vdp->pgset` | 862, 1426 | `__db_vrfy_structure` |
| W | `next_pgno` | `db_pgno_t` | `pip->free` | 1431 | `__db_vrfy_freelist` |
| V | `cur_pgno` | `db_pgno_t` | `pip->pgno` | 1432 | `__db_vrfy_freelist` |
| V | `type` | `uint8_t` | `pip->type` | 1529 | `__db_vrfy_subdbs` |
| P | `h_internal` | `HASH *` | `(HASH *)dbp->h_internal` | 1685 | `__db_vrfy_orderchkonly` |
| W | `ovfl_bufsz` | `uint32_t` | `dbp->pgsize` | 1931 | `__db_salvage_unknowns` |
| W | `len` | `db_indx_t` | `bk->len` | 2121 | `__db_vrfy_inpitem` |

### `src/db/db_vrfyutil.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `pgdbp` | `DB *` | `vdp->pgdbp` | 172, 214 | `__db_vrfy_getpageinfo` |
| P | `env` | `ENV *` | `pgdbp->env` | 173 | `__db_vrfy_getpageinfo` |
| W | `pip` | `VRFY_PAGEINFO *` | `data.data` | 183 | `__db_vrfy_getpageinfo` |
| P | `cdbp` | `DB *` | `vdp->cdbp` | 360, 379 | `__db_vrfy_childcursor` |
| P | `dbp` | `DB *` | `vdp->salvage_pages` | 576, 620, 667, 712 | `__db_salvage_getnext` |

### `src/db/partition.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->dbenv->env` | 123, 494 | `__partition_set` |
| P | `part` | `DB_PARTITION *` | `dbp->p_internal` | 142, 391, 493, 753, 865, 1028, 1059, 1148, 1194, 1224, 1575 | `__partition_set` |
| P | `dbenv` | `DB_ENV *` | `dbp->dbenv` | 169 | `__partition_set_dirs` |
| P | `env` | `ENV *` | `dbp->env` | 170, 243, 393, 628, 714, 998, 1060, 1437, 1538 | `__partition_set_dirs` |
| W | `part` | `DB_PARTITION *` | `dbp->p_internal` | 209, 587, 606 | `__partition_set_dirs` |
| P | `dbp` | `DB *` | `dbc->dbp` | 242, 713, 750, 862, 1058, 1147 | `__partition_setup_keys` |
| W | `t` | `BTREE *` | `dbc->dbp->bt_internal` | 288, 331 | `__partition_setup_keys` |
| W | `compare` | `int (*)(DB  const DBT *, const DBT *)` | `t->bt_compare` | 289, 332 | `__partition_setup_keys` |
| W | `kp` | `DBT *` | `part->keys` | 347 | `__partition_setup_keys` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 392 | `__partition_chk_meta` |
| W | `dirp` | `const char **` | `part->dirs` | 523 | `__partition_open` |
| W | `dirp` | `const char **` | `part->dirs)` | 554 | `__partition_open` |
| P | `cp` | `PART_CURSOR *` | `(PART_CURSOR *)dbc->internal` | 664, 679, 694, 751, 808, 863 | `__partc_close` |
| P | `env` | `ENV *` | `dbc->env` | 695, 821 | `__partc_destroy` |
| W | `part_id` | `uint32_t` | `cp->part_id` | 752, 869, 897, 907 | `__partc_put` |
| P | `orig_dbc` | `DBC *` | `cp->sub_cursor` | 864 | `__partc_get` |
| W | `pdbp` | `DB **` | `part->handles` | 1066, 1149, 1195, 1225, 1464, 1590 | `__partition_stat` |
| P | `part` | `DB_PARTITION *` | `dbc->dbp->p_internal` | 1284 | `__part_key_range` |
| W | `cp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)new_dbc->internal` | 1299, 1328 | `__part_key_range` |
| P | `part` | `DB_PARTITION *` | `tmpdbp->p_internal` | 1463 | `__part_rr` |
| P | `ip` | `DB_THREAD_INFO *` | `vdp->thread_info` | 1541 | `__part_verify` |

### `src/dbreg/dbreg.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 98, 253, 284, 356, 445, 527, 852 | `__dbreg_setup` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 99, 218, 285, 357, 471, 689, 779, 807, 853 | `__dbreg_setup` |
| P | `infop` | `REGINFO *` | `&dblp->reginfo` | 100, 219, 741 | `__dbreg_setup` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 111, 221, 255, 286, 358, 472, 529, 597, 644, 780, 808, 854 | `__dbreg_setup` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 254, 528, 596, 740 | `__dbreg_new_id` |
| P | `fnp` | `FNAME *` | `dbp->log_filename` | 256, 287, 359, 530, 855 | `__dbreg_new_id` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 454 | `__dbreg_revoke_id` |
| W | `id` | `int32_t` | `fnp->old_id` | 489 | `__dbreg_revoke_id_int` |
| W | `id` | `int32_t` | `fnp->id` | 491 | `__dbreg_revoke_id_int` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 645 | `__dbreg_failchk` |
| P | `lp` | `LOG *` | `infop->primary` | 742 | `__dbreg_push_id` |

### `src/dbreg/dbreg_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 54, 286 | `__dbreg_register_recover` |
| V | `id` | `uint32_t` | `txn->txnid` | 368 | `__dbreg_open_file` |

### `src/dbreg/dbreg_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 66 | `__dbreg_print_all` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 67 | `__dbreg_print_all` |

### `src/dbreg/dbreg_util.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `i` | `int32_t` | `dblp->dbentry_cnt` | 43 | `__dbreg_add_dbentry` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 87, 161, 217, 308, 518 | `__dbreg_log_files` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 88, 139, 243, 271, 439, 468, 745 | `__dbreg_log_files` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 138, 242, 270, 744 | `__dbreg_log_nofiles` |
| P | `env` | `ENV *` | `dblp->env` | 438, 467 | `__dbreg_id_to_fname` |
| W | `env` | `ENV *` | `dbp->env` | 739, 743 | `__dbreg_lazy_id` |
| P | `fnp` | `FNAME *` | `dbp->log_filename` | 746 | `__dbreg_lazy_id` |

### `src/env/env_alloc.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `infop->env` | 121, 191, 360, 452, 638 | `__env_alloc_init` |
| P | `head` | `ALLOC_LAYOUT *` | `infop->head` | 130, 249, 385, 458, 639 | `__env_alloc_init` |
| W | `envinfop` | `REGINFO *` | `env->env_reginfo` | 209 | `__env_alloc` |
| V | `tlen` | `size_t` | `(size_t)elp_tmp->len` | 487 | `__env_alloc_extend` |
| P | `rp` | `REGION *` | `infop->rp` | 562 | `__env_region_extend` |
| W | `size` | `uintmax_t` | `elp->ulen` | 602 | `__env_elem_size` |

### `src/env/env_backup.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 19 | `__env_backup_alloc` |
| P | `backup` | `DB_BACKUP *` | `dbenv->env->env_backup_handle` | 29, 61, 93, 114 | `__env_get_backup_config` |

### `src/env/env_config.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 327 | `__config_parse` |

### `src/env/env_failchk.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 30, 69 | `__env_failchk_pp` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 108, 148, 178, 278, 349 | `__env_thread_size` |
| W | `max` | `uint32_t` | `dbenv->thr_max` | 111 | `__env_thread_size` |
| W | `max` | `uint32_t` | `dbenv->thr_init` | 115 | `__env_thread_size` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 179, 238, 279, 391 | `__env_thread_init` |
| P | `renv` | `REGENV *` | `infop->primary` | 180, 239, 280, 392 | `__env_thread_init` |
| P | `htab` | `DB_HASHTAB *` | `env->env_thr_hashtab` | 325, 350 | `__env_clear_state` |

### `src/env/env_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 359, 398, 413, 469, 501, 520, 564, 582, 608, 734, 762, 905, 941, 976, 1025, 1082, 1103, 1188, 1207, 1233, 1305, 1326 | `__db_env_init` |
| P | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 585 | `__env_get_encrypt_flags` |
| W | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 626 | `__env_set_encrypt` |
| P | `tenv` | `DB_TXNREGION *` | `(DB_TXNREGION *)env->env_tx_handle->reginfo.primary` | 849 | `__env_set_backup` |

### `src/env/env_name.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 109 | `__db_appname` |
| W | `ddp` | `char **` | `dbenv->db_data_dir` | 142 | `__db_appname` |
| W | `dir` | `const char *` | `dbenv->db_create_dir` | 157 | `__db_appname` |
| W | `dir` | `const char *` | `dbenv->db_log_dir` | 161 | `__db_appname` |
| W | `dir` | `const char *` | `dbenv->db_tmp_dir` | 165 | `__db_appname` |
| W | `dir` | `const char *` | `dbenv->db_md_dir` | 169 | `__db_appname` |

### `src/env/env_open.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 69, 103, 233, 346, 383, 447, 564, 672, 890, 909 | `__env_open_pp` |
| V | `orig_flags` | `uint32_t` | `dbenv->flags` | 117 | `__env_open` |
| W | `flags` | `uint32_t` | `env->env_open_flags` | 424 | `__env_config` |
| W | `p` | `char **` | `dbenv->db_data_dir` | 642 | `__env_close` |
| W | `infop` | `REGINFO *` | `env->env_reginfo` | 995, 1161 | `__env_attach_regions` |

### `src/env/env_recover.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 64, 760 | `__db_apprec` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 83 | `__db_apprec` |
| P | `renv` | `REGENV *` | `infop->primary` | 84 | `__db_apprec` |
| P | `region` | `DB_TXNREGION *` | `env->env_tx_handle->reginfo.primary` | 90 | `__db_apprec` |
| W | `first_lsn` | `DB_LSN` | `ckp_n` | 236, 551 | `__db_apprec` |
| W | `vtrunc_ckp` | `DB_LSN *` | `&region->last_ckp` | 478 | `__db_apprec` |
| W | `lsn` | `DB_LSN` | `ckp_args->last_ckp` | 677 | `__log_backup` |

### `src/env/env_region.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 42, 812 | `__env_attach` |
| W | `size` | `size_t` | `ref.size` | 205 | `__env_attach` |
| V | `max` | `size_t` | `ref.max` | 206 | `__env_attach` |
| V | `segid` | `long` | `ref.segid` | 207 | `__env_attach` |
| W | `renv` | `REGENV *` | `infop->primary` | 236, 421 | `__env_attach` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 583, 671, 749, 833 | `__env_turn_on` |
| P | `renv` | `REGENV *` | `infop->primary` | 584, 620, 672, 702, 734, 750, 834 | `__env_turn_on` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 619, 733 | `__env_turn_off` |
| P | `env` | `ENV *` | `dbenv->env` | 732 | `__env_ref_get` |
| P | `envinfo` | `REGINFO *` | `env->env_reginfo` | 1066 | `__env_region_share` |
| P | `rp` | `REGION *` | `envinfo->rp` | 1067 | `__env_region_share` |
| P | `rp` | `REGION *` | `infop->rp` | 1096 | `__env_region_detach` |
| W | `mem` | `REGION_MEM *` | `infop->mem` | 1105 | `__env_region_detach` |
| P | `next` | `REGION_MEM *` | `mem->next` | 1106 | `__env_region_detach` |
| P | `renv` | `REGENV *` | `env_infop->primary` | 1231 | `__env_des_get` |
| W | `maxid` | `uint32_t` | `rp->id` | 1263 | `__env_des_get` |

### `src/env/env_register.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 121, 202, 455, 508, 572 | `__envreg_register` |
| V | `orig_flags` | `uint32_t` | `dbenv->flags` | 331 | `__envreg_add` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 362 | `__envreg_add` |
| P | `renv` | `REGENV *` | `infop->primary` | 363 | `__envreg_add` |

### `src/env/env_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 39 | `__env_stat_print_pp` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 141, 369, 482 | `__env_print_stats` |
| P | `renv` | `REGENV *` | `infop->primary` | 142, 370, 483 | `__env_print_stats` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 233, 471 | `__env_print_dbenv_all` |
| W | `p` | `char **` | `dbenv->db_data_dir` | 259 | `__env_print_dbenv_all` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 477 | `__env_print_thread` |

### `src/fileops/fop_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `dirname` | `const char *` | `(const char *)argp->dirname.data` | 73, 291 | `__fop_create_recover` |
| P | `fileid` | `uint8_t *` | `argp->fileid.data` | 286, 397 | `__fop_rename_recover_int` |
| W | `appname` | `APPNAME` | `(APPNAME)argp->appname` | 296 | `__fop_rename_recover_int` |

### `src/fileops/fop_util.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 203, 701, 753, 912, 1112, 1172, 1224, 1325, 1405 | `__fop_file_setup` |
| W | `save_type` | `DBTYPE` | `dbp->type` | 217, 296 | `__fop_file_setup` |
| W | `fhp` | `DB_FH *` | `dbp->saved_open_fhp` | 942 | `__fop_remove_setup` |
| P | `ip` | `DB_THREAD_INFO *` | `txn->thread_info` | 1300, 1363 | `__fop_inmem_read_meta` |
| V | `child_txnid` | `uint32_t` | `txn->txnid` | 1523 | `__fop_ondisk_swap`txn->parent` | 1524, 1583 | `__fop_ondisk_swap` |
| P | `env` | `ENV *` | `olddbp->env` | 1582 | `__fop_inmem_swap` |

### `src/hash/hash.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 101, 179, 236, 259, 313, 338, 425, 964, 1096, 1155, 1296, 1326, 1508, 1706, 1804, 1829, 1931, 2063 | `__ham_quick_delete` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbc->dbp->mpf` | 102, 177 | `__ham_quick_delete` |
| P | `env` | `ENV *` | `dbc->env` | 137, 312 | `__hamc_init` |
| P | `dbp` | `DB *` | `dbc->dbp` | 257, 336, 426, 607, 962, 1091, 1153, 1295, 1325, 1506, 1705, 1930 | `__hamc_count` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 258, 337, 428, 609, 963, 1092, 1154 | `__hamc_count` |
| P | `ohcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)other_dbc->internal` | 314 | `__hamc_cmp` |
| P | `orig` | `HASH_CURSOR *` | `(HASH_CURSOR *)orig_dbc->internal` | 399 | `__hamc_dup` |
| P | `new` | `HASH_CURSOR *` | `(HASH_CURSOR *)new_dbc->internal` | 400 | `__hamc_dup` |
| P | `env` | `ENV *` | `dbp->env` | 427, 1507, 2032 | `__hamc_get` |
| V | `pagesize` | `uint32_t` | `dbp->pgsize` | 608 | `__ham_bulk` |
| P | `cp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 610 | `__ham_bulk` |
| P | `dbuf` | `uint8_t *` | `data->data` | 614 | `__ham_bulk` |
| W | `space` | `uint32_t` | `data->ulen` | 618 | `__ham_bulk` |
| W | `indx` | `db_indx_t` | `cp->indx` | 631, 745 | `__ham_bulk` |
| P | `pg` | `PAGE *` | `cp->page` | 632 | `__ham_bulk` |
| W | `dup_len` | `db_indx_t` | `cp->dup_len` | 784 | `__ham_bulk` |
| W | `dup_off` | `db_indx_t` | `cp->dup_off` | 785 | `__ham_bulk` |
| W | `dup_tlen` | `db_indx_t` | `cp->dup_tlen` | 786 | `__ham_bulk` |
| P | `hdr` | `HMETA *` | `hcp->hdr` | 1097 | `__ham_contract_table` |
| W | `mmeta` | `DBMETA *` | `(DBMETA *)hcp->hdr` | 1160 | `__ham_expand_table` |
| W | `mpgno` | `db_pgno_t` | `mmeta->pgno` | 1161 | `__ham_expand_table` |
| W | `lsn` | `DB_LSN` | `h->lsn` | 1196 | `__ham_expand_table` |
| P | `hashp` | `HASH *` | `dbp->h_internal` | 1297 | `__ham_call_hash` |
| P | `pp` | `PAGE *` | `hcp->page` | 1329 | `__ham_dup_return` |
| V | `nondup_size` | `uint32_t` | `tmp_val.size` | 1527 | `__ham_overwrite` |
| P | `lcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)cp->internal` | 1807, 1830 | `__hamc_update_getorder` |
| V | `tmp_lock` | `DB_LOCK` | `hcp->lock` | 2066 | `__hamc_writelock` |

### `src/hash/hash_compact.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 34, 203, 260, 351 | `__ham_compact_int` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 35, 204, 261 | `__ham_compact_int` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 36, 202, 262, 350, 397 | `__ham_compact_int` |
| W | `stop_bucket` | `uint32_t` | `hcp->hdr->max_bucket` | 46 | `__ham_compact_int` |
| W | `pg` | `PAGE *` | `hcp->page` | 205 | `__ham_compact_bucket` |
| W | `pgno` | `db_pgno_t` | `hcp->pgno` | 209 | `__ham_compact_bucket` |
| P | `ncp` | `HASH_CURSOR *` | `(HASH_CURSOR *)newdbc->internal` | 267 | `__ham_copy_data` |
| P | `meta` | `HMETA *` | `hcp->hdr` | 402 | `__ham_compact_hash` |

### `src/hash/hash_conv.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `pginfo` | `DB_PGINFO *` | `(DB_PGINFO *)cookie->data` | 26, 54 | `__ham_pgin` |

### `src/hash/hash_dup.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 85, 247, 420, 624, 688, 736, 820 | `__ham_add_dup` |
| P | `env` | `ENV *` | `dbp->env` | 86, 248 | `__ham_add_dup` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 87, 249, 421 | `__ham_add_dup` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 88, 250, 422, 689, 737 | `__ham_add_dup` |
| W | `item_size` | `db_indx_t` | `(db_indx_t)notdup->size` | 373 | `__ham_make_dup` |
| W | `p` | `uint8_t *` | `duplicate->da` | 385 | `__ham_make_dup` |
| W | `next_pagep` | `PAGE *` | `hcp->page` | 465 | `__ham_check_move` |
| W | `len` | `db_indx_t` | `hcp->dup_len` | 695 | `__ham_dsearch` |
| P | `dcp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)hcp->opd->internal` | 742 | `__ham_dcursor` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)cp->internal` | 782 | `__hamc_chgpg_func` |

### `src/hash/hash_meta.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 29 | `__ham_get_meta` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 30 | `__ham_get_meta` |
| P | `hashp` | `HASH *` | `dbp->h_internal` | 31 | `__ham_get_meta` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 32, 73, 99, 135 | `__ham_get_meta` |
| V | `revision` | `uint32_t` | `hashp->revision` | 35 | `__ham_get_meta` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbc->dbp->mpf` | 72, 103 | `__ham_release_meta` |
| P | `hashp` | `HASH *` | `dbc->dbp->h_internal` | 98 | `__ham_dirty_meta` |

### `src/hash/hash_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `hashp` | `HASH *` | `dbp->h_internal` | 33, 65, 80, 94, 110, 154, 169 | `__ham_db_create` |
| P | `t` | `HASH *` | `dbp->h_internal` | 124, 141 | `__ham_get_h_compare` |
| P | `s` | `HASH *` | `src->h_internal` | 181 | `__ham_copy_config` |
| P | `d` | `HASH *` | `dst->h_internal` | 182 | `__ham_copy_config` |

### `src/hash/hash_open.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 68, 128, 229, 327 | `__ham_open` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 82 | `__ham_open` |
| P | `hashp` | `HASH *` | `dbp->h_internal` | 83, 230 | `__ham_open` |
| P | `dbmeta` | `DBMETA *` | `&hcp->hdr->dbmeta` | 90 | `__ham_open` |
| V | `vers` | `uint32_t` | `hashm->dbmeta.version` | 134 | `__ham_metachk` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 328 | `__ham_new_file` |
| P | `env` | `ENV *` | `mdbp->env` | 426 | `__ham_new_subdb` |
| P | `mpf` | `DB_MPOOLFILE *` | `mdbp->mpf` | 427 | `__ham_new_subdb` |
| W | `lsn` | `DB_LSN` | `meta->dbmeta.lsn` | 446 | `__ham_new_subdb` |

### `src/hash/hash_page.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 77, 140, 239, 426, 565, 633, 750, 834, 874, 913, 1233, 1587, 1923, 2183, 2406, 2474, 2511, 2588, 2794 | `__ham_item` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 78, 142, 161, 201, 216, 238, 342, 835, 915, 1235, 1591, 2185, 2513, 2590, 2617 | `__ham_item` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 141, 914, 1590, 1926, 2184, 2475, 2512, 2589 | `__ham_item_reset` |
| P | `t` | `HASH *` | `dbp->h_internal` | 567, 636, 754 | `__ham_getindex_unsorted` |
| W | `offp` | `uint8_t *` | `key->data` | 689 | `__ham_getindex_sorted` |
| P | `env` | `ENV *` | `dbp->env` | 753, 1234, 1589, 1925 | `__ham_verify_sorted_page` |
| V | `ndx` | `db_indx_t` | `hcp->indx` | 917 | `__ham_del_pair` |
| P | `p` | `PAGE *` | `hcp->page` | 922 | `__ham_del_pair` |
| V | `orig_indx` | `db_indx_t` | `hcp->indx` | 1368 | `__ham_replpair` |
| W | `memp` | `void *` | `tdata.data` | 1387 | `__ham_replpair` |
| V | `pgsize` | `size_t` | `dbp->pgsize` | 1530 | `__ham_onpage_replace` |
| W | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 1927 | `__ham_split_page` |
| W | `temp_pagep` | `PAGE *` | `hcp->s51 | `__ham_split_page` |
| W | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)tmp_dbc->internal` | 2037 | `__ham_split_page` |
| W | `new_pagep` | `PAGE *` | `hcp->page` | 2226 | `__ham_add_el` |
| V | `tmp_lock` | `DB_LOCK` | `hcp->lock` | 2544 | `__ham_get_cpage` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)cp->internal` | 2690, 2714 | `__hamc_delpg_getorder` |

### `src/hash/hash_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `file_dbp` | `DB *` | `rec.dbp` | 207, 305, 413, 557, 675, 770, 874, 985, 1187, 1254, 1422, 1477, 1636, 1679, 1853 | `__ham_insdel_recover` |
| W | `dindx` | `db_indx_t` | `(db_indx_t)argp->ndx` | 260, 366 | `__ham_insdel_recover` |
| W | `off` | `int` | `argp->off` | 595 | `__ham_replace_recover` |
| W | `pgno` | `db_pgno_t` | `argp->pgno` | 1006, 1065, 1707 | `__ham_metagroup_recover` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)rec.dbc->internal` | 1081, 1197, 1432, 1520, 1750 | `__ham_metagroup_recover` |
| W | `mmeta` | `DBMETA *` | `(DBMETA *)hcp->hdr` | 1143, 1810 | `__ham_metagroup_recover` |
| W | `meta` | `HMETA *` | `hcp->hdr` | 1200, 1206, 1216, 1435, 1442, 1447 | `__ham_contract_recover` |
| P | `file_dbp` | `DB *` | `dbc->dbp` | 1372 | `__ham_alloc_pages` |
| P | `mpf` | `DB_MPOOLFILE *` | `file_dbp->mpf` | 1373 | `__ham_alloc_pages` |
| P | `ip` | `DB_THREAD_INFO *` | `dbc->thread_info` | 1374, 1942 | `__ham_alloc_pages` |
| V | `mode` | `db_ham_curadj` | `(db_ham_curadj)argp->add` | 1490 | `__ham_curadj_recover` |
| P | `lcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)cp->internal` | 1546 | `__ham_chgpg_recover_func` |
| V | `order` | `uint32_t` | `argp->new_indx` | 1550 | `__ham_chgpg_recover_func` |
| P | `opdcp` | `BTREE_CURSOR *` | `(BTREE_CURSOR *)lcp->opd->internal` | 1592 | `__ham_chgpg_recover_func` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbc->dbp->mpf` | 1941 | `__ham_alloc_pages_42` |

### `src/hash/hash_reclaim.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 33 | `__ham_reclaim` |

### `src/hash/hash_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 34, 131, 197, 325 | `__ham_stat` |
| P | `env` | `ENV *` | `dbp->env` | 35, 132 | `__ham_stat` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 37, 327 | `__ham_stat` |
| P | `hcp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 40, 328 | `__ham_stat` |
| W | `pgno` | `db_pgno_t` | `hcp->hdr->dbmeta.free` | 71 | `__ham_stat` |
| W | `pgno` | `db_pgno_t` | `h->next_pgno` | 77 | `__ham_stat` |
| P | `env` | `ENV *` | `dbc->env` | 284 | `__ham_print_cursor` |
| P | `cp` | `HASH_CURSOR *` | `(HASH_CURSOR *)dbc->internal` | 285 | `__ham_print_cursor` |

### `src/hash/hash_upgrade.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 28, 110 | `__ham_30_hashmeta` |
| V | `nelem` | `uint32_t` | `newmeta.nelem` | 65 | `__ham_30_hashmeta` |
| V | `fillf` | `uint32_t` | `newmeta.ffactor` | 66 | `__ham_30_hashmeta` |
| V | `maxb` | `uint32_t` | `newmeta.max_bucket` | 67 | `__ham_30_hashmeta` |
| P | `o_spares` | `uint32_t *` | `oldmeta->spares` | 79 | `__ham_30_hashmeta` |
| P | `n_spares` | `uint32_t *` | `newmeta.spares` | 80 | `__ham_30_hashmeta` |
| V | `pagesize` | `uint32_t` | `meta->dbmeta.pagesize` | 114 | `__ham_30_sizefix` |

### `src.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 39, 175, 482 | `__ham_vrfy_meta` |
| P | `hashp` | `HASH *` | `dbp->h_internal` | 45, 487 | `__ham_vrfy_meta` |
| W | `hfunc` | `uint32_t (*)(DB *, const void *, uint32_t)` | `hashp->h_hash` | 48, 489 | `__ham_vrfy_meta` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 370, 679, 927 | `__ham_vrfy_structure` |
| P | `pgset` | `DB *` | `vdp->pgset` | 371 | `__ham_vrfy_structure` |
| V | `next_pgno` | `db_pgno_t` | `pip->next_pgno` | 624 | `__ham_vrfy_bucket` |
| P | `dbp` | `DB *` | `dbc->dbp` | 678 | `__ham_vrfy_hashing` |
| W | `ovfl_bufsz` | `uint32_t` | `dbp->pgsize` | 750 | `__ham_salvage` |
| W | `himark` | `uint32_t` | `dbp->pgsize` | 752 | `__ham_salvage` |
| P | `ip` | `DB_THREAD_INFO *` | `vdp->thread_info` | 923 | `__ham_meta2pgset` |

### `src/heap/heap.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbc->env` | 93 | `__heapc_init` |
| P | `dbp` | `DB *` | `dbc->dbp` | 135, 309, 424, 503, 913, 1291, 1494, 1695, 2044, 2134, 2313, 2405 | `__heap_bulk` |
| P | `cp` | `HEAP_CURSOR *` | `(HEAP_CURSOR *)dbc->internal` | 136, 284, 312, 477, 505, 914, 1292, 1496, 1697, 2048, 2136, 2408, 2588 | `__heap_bulk` |
| P | `dbuf` | `uint8_t *` | `data->data` | 150 | `__heap_bulk` |
| W | `space` | `uint32_t` | `data->ulen` | 154 | `__heap_bulk` |
| P | `pg` | `PAGE *` | `cp->page` | 174 | `__heap_bulk` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 310, 504, 1495, 1696, 2045, 2135, 2407 | `__heapc_del` |
| P | `h` | `HEAP *` | `dbp->heap_internal` | 311, 1698 | `__heapc_del` |
| W | `dpage` | `HEAPPG *` | `(HEAPPG *)cp->page` | 542, 568, 627, 665, 683, 734, 767, 823 | `__heapc_get` |
| W | `pgno` | `db_pgno_t` | `meta->dbmeta.last_pgno` | 605 | `__heapc_get` |
| W | `indx` | `int` | `cp->indx` | 705, 786 | `__heapc_get` |
| W | `old_size` | `uint32_t` | `old_hdr->size` | 932 | `__heapc_reloc_partial` |
| W | `doff` | `uint32_t` | `data->doff` | 933, 2141 | `__heapc_reloc_partial` |
| W | `dlen` | `uint32_t` | `data->dlen` | 936, 942, 1550, 1556 | `__heapc_reloc_partial` |
| W | `data_size` | `uint32_t` | `old_hdr->size` | 993 | `__heapc_reloc_partial` |
| W | `buf` | `uint8_t *` | `t_data.data` | 1056, 2237 | `__heapc_reloc_partial` |
| W | `left` | `uint32_t` | `data->size` | 1310, 2155 | `__heapc_reloc` |
| V | `old_flags` | `uint32_t` | `dbc->flags` | 1503 | `__heapc_put` |
| W | `tot_size` | `uint32_t` | `old_hdr->size` | 1547 | `__heapc_put` |
| W | `data_size` | `uint32_t` | `data->size` | 1560 | `__heapc_put` |
| W | `region_pgno` | `db_pgno_t` | `h->curregion` | 1699 | `__heap_getpage` |
| V | `start` | `int` | `h->curpgindx` | 1754 | `__heap_getpage` |
| W | `buflen` | `uint32_t` | `t_data.size` | 2223 | `__heapc_split` |
| P | `orig` | `HEAP_CURSOR *` | `(HEAP_CURSOR *)orig_dbc->internal` | 2379 | `__heapc_dup` |
| P | `new` | `HEAP_CURSOR *` | `(HEAP_CURSOR *)new_dbc->internal` | 2380 | `__heapc_dup` |
| P | `env` | `ENV *` | `dbp->env` | 2406 | `__heapc_gsplit` |
| W | `dpage` | `HEAPPG *` | `cp->page` | 2419 | `__heapc_gsplit` |
| V | `tlen` | `uint32_t` | `hdr->tsize` | 2422 | `__heapc_gsplit` |
| W | `start` | `uint32_t` | `dbt->doff` | 2429 | `__heapc_gsplit` |
| W | `needed` | `uint32_t` | `dbt->dlen` | 2435 | `__heapc_gsplit` |
| W | `p` | `uint8_t *` | `dbt->data` | 2495 | `__heapc_gsplit` |
| W | `bytes` | `db_indx_t` | `hdr->std_hdr.size` | 2498 | `__heapc_gsplit` |

### ckup.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| V | `max_pgno` | `db_pgno_t` | `dbp->mpf->mfp->last_pgno` | 24 | `__heap_backup` |
| V | `high_pgno` | `db_pgno_t` | `p->high_pgno` | 34 | `__heap_backup` |

### `src/heap/heap_conv.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `pginfo` | `DB_PGINFO *` | `(DB_PGINFO *)cookie->data` | 23, 41 | `__heap_pgin` |

### `src/heap/heap_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `h` | `HEAP *` | `dbp->heap_internal` | 61, 77, 93, 115 | `__heap_get_heapsize` |

### `src/heap/heap_open.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `h` | `HEAP *` | `(HEAP *)dbp->heap_internal` | 31, 63, 200 | `__heap_open` |
| P | `env` | `ENV *` | `dbp->env` | 62, 197, 358 | `__heap_metachk` |
| V | `vers` | `uint32_t` | `hm->dbmeta.version` | 69 | `__heap_metachk` |
| P | `h` | `HEAP *` | `dbp->heap_internal` | 117, 359 | `__heap_read_meta` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 119, 198, 298 | `__heap_read_meta` |
| P | `dbp` | `DB *` | `dbc->dbp` | 297 | `__heap_create_region` |

### `src/heap/heap_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `file_dbp` | `DB *` | `rec.dbp` | 71, 153, 305, 369 | `__heap_addrem_recover` |

### `src/heap/heap_reclaim.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 34 | `__heap_truncate` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 35 | `__heap_truncate` |

### `src/heap/heap_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 32, 115, 157, 206 | `__heap_stat` |
| P | `env` | `ENV *` | `dbp->env` | 33, 116 | `__heap_stat` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 37, 207 | `__heap_stat` |

### `src/heap/heap_verify.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `h` | `HEAP *` | `(HEAP *)dbp->heap_internal` | 59 | `__heap_vrfy_meta` |
| V | `last_pgno` | `db_pgno_t` | `meta->dbmeta.last_pgno` | 61 | `__heap_vrfy_meta` |
| W | `high_pgno` | `db_pgno_t` | `pip->prev_pgno` | 279 | `__heap_vrfy_structure` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 362 | `__heap_safe_gsplit` |
| W | `buf` | `uint8_t *` | `dbt->data` | 363 | `__heap_safe_gsplit` |
| W | `bufsz` | `uint32_t` | `dbt->size` | 364 | `__heap_safe_gsplit` |
| V | `reclen` | `uint32_t` | `hdr->std_hdr.size` | 371 | `__heap_safe_gsplit` |
| V | `last` | `db_pgno_t` | `heapmeta->dbmeta.last_pgno` | 413 | `__heap_meta2pgset` |

### `src/hmac/hmac.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `mac_key` | `uint8_t *` | `db_cipher->mac_key` | 163 | `__db_check_chksum` |

### `src/lock/lock.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 78, 767, 1818 | `__lock_vec_pp` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 185, 317, 376, 453, 815, 1839, 1867, 1914, 2352, 2469, 2608, 2648 | `__lock_siclean_obj` |
| P | `region` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 318, 377, 454, 1050, 1868, 1915, 1960, 2076, 2226, 2379, 2470, 2490, 2574, 2649 | `__lock_sicleanup` |
| W | `np` | `DBT *` | `(DBT *)objlist->data` | 531 | `__lock_vec` |
| V | `ndx` | `uint32_t` | `sh_obj->indx` | 548 | `__lock_vec` |
| P | `region` | `DB_LOCKREGION *` | `env->env_lk_handle->reginfo.primary` | 794 | `__lock_get_api` |
| P | `env` | `ENV *` | `lt->env` | 1049, 1959, 2075, 2225, 2378 | `__lock_get_internal` |
| W | `ndx` | `uint32_t` | `sh_obj->indx` | 1145 | `__lock_get_internal` |
| W | `ndx` | `uint32_t` | `lock->ndxck_get_internal` |
| W | `holder` | `roff_t` | `lp->holder` | 1277 | `__lock_get_internal` |
| W | `p` | `void *` | `sh_obj->objdata` | 2257 | `__lock_getobj` |

### `src/lock/lock_deadlock.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 71 | `__lock_detect_pp` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 119, 374, 814 | `__lock_detect` |
| P | `region` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 126, 375, 815 | `__lock_detect` |
| V | `lock_max` | `uint32_t` | `region->stat.st_cur_maxid` | 142 | `__lock_detect` |
| W | `indx` | `uint32_t` | `op->indx` | 393, 527 | `__dd_build` |
| W | `gen` | `uint32_t` | `op->generation` | 394, 528 | `__dd_build` |
| W | `min_timeout` | `struct timespec` | `lockerp->lk_expire` | 415, 601 | `__dd_build` |
| W | `dd` | `uint32_t` | `lockerp->dd_id` | 572, 620 | `__dd_build` |
| W | `ndx` | `uint32_t` | `lp->indx` | 683, 704 | `__dd_build` |

### `src/lock/lock_failchk.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 34 | `__lock_failchk` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 35 | `__lock_failchk` |
| P | `lrp` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 36 | `__lock_failchk` |

### `src/lock/lock_id.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 51, 193 | `__lock_id_pp` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 73, 206, 237, 608, 813 | `__lock_id` |
| P | `region` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 74, 207, 238, 267, 288, 391, 609, 814, 858, 911 | `__lock_id` |
| P1 | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 266 | `__lock_id_set` |
| P | `env` | `ENV *` | `lt->env` | 287, 390, 670, 859, 912 | `__lock_getlocker` |

### `src/lock/lock_list.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `obj` | `DBT *` | `(DBT *)list_dbt->data` | 115 | `__lock_fix_list` |
| W | `plock` | `DB_LOCK_ILOCK *` | `(DB_LOCK_ILOCK *)obj->data` | 148 | `__lock_fix_list` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 224 | `__lock_get_list` |
| W | `dp` | `void *` | `list->data` | 225, 307 | `__lock_get_list` |
| P | `region` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 239 | `__lock_get_list` |
| V | `save_pgno` | `db_pgno_t` | `lock->pgno` | 247 | `__lock_get_list` |
| P | `l1` | `DB_LOCK_ILOCK *` | `d1->data` | 288 | `__lock_sort_cmp` |
| P | `l2` | `DB_LOCK_ILOCK *` | `d2->data` | 289 | `__lock_sort_cmp` |
| P | `fidp` | `uint8_t *` | `lock->fileid` | 315 | `__lock_list_print` |

### `src/lock/lock_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 47, 63, 91, 113, 140, 196, 215, 227, 246, 258, 277, 288, 307, 318, 337, 354, 383, 405, 458 | `__lock_env_destroy` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 64, 118 | `__lock_get_lk_conflicts` |
| P1 | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 165, 411, 464 | `__lock_set_lk_detect` |
| P | `region` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 166, 412, 465 | `__lock_set_lk_detect` |

### `src/lock/lock_region.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 58, 158, 447, 462, 485, 516 | `__l `region` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 164 | `__lock_region_init` |
| W | `lk_modes` | `int` | `dbenv->lk_modes` | 180 | `__lock_region_init` |
| W | `lk_conflicts` | `const uint8_t *` | `dbenv->lk_conflicts` | 181 | `__lock_region_init` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 374 | `__lock_env_refresh` |
| P | `reginfo` | `REGINFO *` | `&lt->reginfo` | 375 | `__lock_env_refresh` |
| P | `lr` | `DB_LOCKREGION *` | `reginfo->primary` | 376 | `__lock_env_refresh` |
| W | `count` | `uint32_t` | `dbenv->lk_init_lockers` | 543 | `__lock_region_size` |
| W | `count` | `uint32_t` | `dbenv->lk_init_objects` | 565 | `__lock_region_size` |

### `src/lock/lock_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 34, 201 | `__lock_stat_pp` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 62, 409 | `__lock_stat` |
| P | `region` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 70 | `__lock_stat` |
| V | `tmp` | `DB_LOCK_STAT` | `region->stat` | 157 | `__lock_stat` |
| P | `lrp` | `DB_LOCKREGION *` | `lt->reginfo.primary` | 410, 505 | `__lock_print_all` |
| W | `t` | `time_t` | `(time_t)lrp->next_timeout.tv_sec` | 426 | `__lock_print_all` |
| P | `lg` | `LOG *` | `dblp->reginfo.primary` | 478 | `__lock_print_all` |
| W | `t` | `time_t` | `(time_t)lip->tx_expire.tv_sec` | 513 | `__lock_dump_locker` |
| W | `t` | `time_t` | `(time_t)lip->lk_expire.tv_sec` | 524 | `__lock_dump_locker` |
| V | `ndx` | `uint32_t` | `lp->indx` | 542 | `__lock_dump_locker` |
| P | `env` | `ENV *` | `lt->env` | 619 | `__lock_printlock_fl` |

### `src/lock/lock_timer.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `region` | `DB_LOCKREGION *` | `env->env_lk_handle->reginfo.primary` | 43 | `__lock_set_timeout_internal` |

### `src/log/log.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 34, 186, 294, 976, 997, 1019 | `__log_open` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 201, 296, 410, 809, 1370, 1505 | `__log_init` |
| P | `env` | `ENV *` | `dblp->env` | 293, 409, 580, 1369 | `__log_recover` |
| P | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 581 | `__log_valid` |
| V | `logversion` | `uint32_t` | `persist->version` | 727 | `__log_valid` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 844, 1061, 1139, 1197, 1504 | `__log_env_refresh` |
| P | `reginfo` | `REGINFO *` | `&dblp->reginfo` | 845 | `__log_env_refresh` |
| P | `lp` | `LOG *` | `reginfo->primary` | 846 | `__log_env_refresh` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 945, 1477 | `__log_get_cached_ckp_lsn` |
| P | `lp` | `LOG *` | `(LOG *)dblp->reginfo.primary` | 946, 1062, 1198, 1280, 1443, 1459, 1478 | `__log_get_cached_ckp_lsn` |
| W | `s` | `size_t` | `dbenv->lg_bsize` | 1004 | `__log_region_size` |
| V | `len` | `uint32_t` | `logc->len` | 1054 | `__log_vtruncate` |
| W | `offset` | `size_t` | `lp->b_off` | 1077 | `__log_vtruncate` |
| W | `lp` | `LOG *` | `(LOG *)dblp->reginfo.primary` | 1148, 1171, 1305 | `__log_is_outdated` |
| V | `cfile` | `uint32_t` | `lp->lsn.file` | 1172 | `__log_is_outdated` |
| W | `old_active_lsn` | `DB_LSN` | `lp->active_lsn` | 1387 | `__log_inmem_chkspace` |
| W | `active_lsn` | `DB_LSN` | `lp->lsn` | 1388 | `__log_inmem_chkspace` |
| W | `offset` | `size_t` | `lp->a_off` | 1413 | `__log_inmem_chkspace` |
| V | `firstfnum`lsn.file` | 1532 | `__log_get_oldversion` |

### `src/log/log_archive.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 31 | `__log_archive_pp` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 69 | `__log_archive` |
| P | `lp` | `LOG *` | `(LOG *)dblp->reginfo.primary` | 70 | `__log_archive` |
| W | `fnum` | `uint32_t` | `stable_lsn.file` | 144 | `__log_archive` |
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 252 | `__log_get_stable_lsn` |

### `src/log/log_compare.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 32 | `__log_check_page_lsn` |

### `src/log/log_debug.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 46 | `__log_printf_pp` |

### `src/log/log_get.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 42 | `__log_cursor_pp` |
| P | `env` | `ENV *` | `logc->env` | 98, 116, 141, 164, 212, 249, 343, 732, 790, 1013, 1130, 1189, 1264 | `__logc_close_pp` |
| P | `persist` | `LOGP *` | `(LOGP *)hdrdbt.data` | 188 | `__logc_version` |
| P | `persist` | `LOGP *` | `(LOGP *)dbt->data` | 300 | `__logc_get` |
| P | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 344 | `__logc_get_int` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 345, 791, 1190, 1265 | `__logc_get_int` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 346, 1191, 1295 | `__logc_get_int` |
| V | `logfsz` | `uint32_t` | `lp->persist.log_size` | 350 | `__logc_get_int` |
| W | `nlsn` | `DB_LSN` | `logc->lsn` | 361 | `__logc_get_int` |
| W | `last_lsn` | `DB_LSN` | `logc->lsn` | 605 | `__logc_get_int` |
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 792, 1346 | `__logc_inregion` |
| W | `b_region` | `size_t` | `(uint32_t)lp->b_off` | 917 | `__logc_inregion` |
| W | `nr` | `size_t` | `hdr->size` | 1016 | `__logc_ondisk` |
| W | `offset` | `uint32_t` | `lsn->offset` | 1073 | `__logc_ondisk` |
| W | `nr` | `size_t` | `logc->bp_size` | 1079 | `__logc_ondisk` |

### `src/log/log_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 42, 61, 75, 102, 126, 154, 179, 198, 226, 243, 302, 338 | `__log_get_lg_bsize` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 80, 131, 305, 339 | `__log_get_lg_filemode` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 107, 160 | `__log_set_lg_filemode` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 108, 161, 248, 273 | `__log_set_lg_filemode` |
| W | `flags` | `uint32_t` | `dbenv->lg_flags` | 312 | `__log_get_config` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 386 | `__log_check_sizes` |
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 389 | `__log_check_sizes` |
| W | `inmem` | `int` | `lp->db_log_inmemory` | 390 | `__log_check_sizes` |

### `src/log/log_print.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `bp` | `uint8_t *` | `recbuf->data` | 40 | `__log_print_record` |
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 43 | `__log_print_record` |
| P | `hdrname` | `const char *` | `sp->name` | 165 | `__log_print_record` |
| W | `dbp` | `DB *` | `db__log_print_dbregister` |

### `src/log/log_put.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 46, 848, 1477, 1752 | `__log_put_pp` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 88, 416, 507, 903, 1503, 1686 | `__log_put` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 89, 355, 417, 508, 608, 732, 904, 930, 1218, 1323, 1381, 1534, 1568, 1687 | `__log_put` |
| P | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 90, 679, 737, 1694, 1730 | `__log_put` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 91 | `__log_put` |
| W | `rep` | `REP *` | `db_rep->region` | 93 | `__log_put` |
| W | `key` | `uint8_t *` | `db_cipher->mac_key` | 148 | `__log_put` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 354 | `__log_current_lsn_int` |
| V | `old_lsn` | `DB_LSN` | `lp->lsn` | 427 | `__log_put_next` |
| P | `env` | `ENV *` | `dblp->env` | 607, 731, 929, 1322, 1380, 1533, 1567 | `__log_newfile` |
| W | `lastoff` | `uint32_t` | `lp->lsn.offset` | 635 | `__log_newfile` |
| W | `lsn` | `DB_LSN` | `lp->lsn` | 656 | `__log_newfile` |
| V | `b_off` | `db_size_t` | `lp->b_off` | 749 | `__log_putr` |
| V | `w_off` | `uint32_t` | `lp->w_off` | 750, 1109 | `__log_putr` |
| V | `f_lsn` | `DB_LSN` | `lp->f_lsn` | 751, 1110 | `__log_putr` |
| W | `nr` | `size_t` | `hdr->size` | 795 | `__log_putr` |
| W | `flush_lsn` | `DB_LSN` | `lp->t_lsn` | 1024 | `__log_flush_int` |
| V | `b_off` | `size_t` | `lp->b_off` | 1108 | `__log_flush_int` |
| V | `bsize` | `uint32_t` | `lp->buffer_size` | 1219 | `__log_fill` |
| W | `mode` | `int` | `env->env_db_mode` | 1596 | `__log_name` |
| W | `mode` | `int` | `lp->filemode` | 1599 | `__log_name` |
| W | `txn_num` | `uint32_t` | `txnp->txnid` | 1849 | `__log_put_record_int` |
| W | `bp` | `uint8_t *` | `logrec.data` | 1883 | `__log_put_record_int` |
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 1895 | `__log_put_record_int` |
| W | `uinttmp` | `uint32_t` | `(uint32_t)dbp->log_filename->id` | 1900 | `__log_put_record_int` |

### `src/log/log_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 29, 97 | `__log_stat_pp` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 54, 207 | `__log_stat` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 55 | `__log_stat` |
| P | `lp` | `LOG *` | `(LOG *)dblp->reginfo.primary` | 208 | `__log_print_all` |

### `src/log/log_verify.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `phome` | `const char *` | `dbenv->env->env_db_home` | 47 | `__log_verify_pp` |
| P | `env` | `ENV *` | `dbenv->env` | 82 | `__log_verify` |
| W | `start` | `DB_LSN` | `lvconfig->start_lsn` | 95 | `__log_verify` |
| W | `stop` | `DB_LSN` | `lvconfig->end_lsn` | 96 | `__log_verify` |
| V | `starttime` | `time_t` | `lvconfig->start_time` | 97 | `__log_verify` |
| V | `endtime` | `time_t` | `lvconfig->end_time` | 98 | `__log_verify` |
| W | `max_fileno` | `uint32_t` | `key.file` | 214 | `__log_verify` |

### `src/log/log_verify_int.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| V | `txnid` | `uint32_t` | `txnp->txnid` | 130, 2993, 3112 | `__lv_on_page_update` |
| P | `ptr` | `struct __lv_txnrange *` | `(struct __lv_txnrange *)data.data` | 367 | `__lv_log_fwdscr_onrec` |
| W | `q` | `char *` | `(char *)dbt->data` | 1046 | `__lv_e_t` | `(time_t)argp->timestamp` | 2601 | `__txn_ckp_verify` |
| W | `lastckp_time` | `time_t` | `(time_t)lastckp->timestamp` | 2635 | `__txn_ckp_verify` |
| W | `fid` | `DBT` | `fregp->fileid` | 3016 | `__lv_on_txn_logrec` |
| P | `env` | `ENV *` | `lvh->dbenv->env` | 3116 | `__lv_on_new_txn` |
| V | `abtid` | `uint32_t` | `lvinfo->aborted_txnid` | 3264 | `__lv_on_txn_aborted` |
| V | `lsn` | `DB_LSN` | `lvinfo->aborted_txnlsn` | 3265 | `__lv_on_txn_aborted` |
| V | `slsn` | `DB_LSN` | `lvinfo->lv_config->start_lsn` | 3266 | `__lv_on_txn_aborted` |

### `src/log/log_verify_util.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `envhome` | `const char *` | `cfg->temp_envhome` | 112 | `__create_log_vrfy_info` |
| W | `cachesz` | `uint32_t` | `cfg->cachesize` | 114 | `__create_log_vrfy_info` |
| P | `lvti` | `VRFY_TIMESTAMP_INFO *` | `(VRFY_TIMESTAMP_INFO *)data->data` | 270 | `__lv_seccbk_lsn` |
| P | `txninfop` | `VRFY_TXN_INFO *` | `(VRFY_TXN_INFO *)data->data` | 492 | `__lv_unpack_txn_vrfy_info` |
| P | `env` | `ENV *` | `lvinfo->dbenv->env` | 622 | `__iterate_txninfo` |
| V | `pgsz` | `uint32_t` | `lvinfo->txninfo->pgsize` | 635 | `__iterate_txninfo` |
| W | `pdbtdata` | `void *` | `p->data` | 841 | `__del_file_updated` |
| P | `pflife` | `VRFY_FILELIFE *` | `(VRFY_FILELIFE *)data.data` | 1061 | `__get_filereg_by_dbregid` |
| P | `t1` | `struct __lv_timestamp_info *` | `(struct __lv_timestamp_info *)data.data` | 1406 | `__find_lsnrg_by_timerg` |
| P | `t2` | `struct __lv_timestamp_info *` | `(struct __lv_timestamp_info *)data.data` | 1436 | `__find_lsnrg_by_timerg` |
| W | `ptr` | `struct __lv_txnrange *` | `(struct __lv_txnrange *)data.data` | 1484 | `__add_txnrange` |
| P | `ptr` | `struct __lv_txnrange *` | `(struct __lv_txnrange *)data.data` | 1555 | `__txn_started` |
| W | `p` | `const char *` | `lvinfo->lv_config->dbfile` | 1581 | `__set_logvrfy_dbfuid` |
| W | `pff` | `VRFY_FILELIFE *` | `(VRFY_FILELIFE *)data.data` | 1640 | `__add_page_to_txn` |
| P | `pdb` | `DB *` | `lvinfo->txnrngs` | 1705 | `__is_ancestor_txn` |
| W | `ptid` | `uint32_t` | `tr.ptxnid` | 1729 | `__is_ancestor_txn` |
| P | `sdb` | `DB *` | `lvh->txnpg` | 1752 | `__return_txn_pages` |
| P | `pdb` | `DB *` | `lvh->pgtxn` | 1753 | `__return_txn_pages` |

### `src/mp/mp_alloc.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbmp->env` | 50 | `__memp_alloc` |
| P | `c_mp` | `MPOOL *` | `infop->primary` | 51, 787 | `__memp_alloc` |
| W | `put_counter` | `uint32_t` | `c_mp->put_counter` | 242 | `__memp_alloc` |
| W | `warmth` | `uint32_t` | `current_bhp->priority` | 325 | `__memp_alloc` |
| V | `priority` | `uint32_t` | `bhp->priority` | 422 | `__memp_alloc` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 770, 925 | `__memp_purge_obsolete` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 924 | `__memp_bh_pinned` |

### `src/mp/mp_backup.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `backup` | `DB_BACKUP *` | `env->env_backup_handle` | 34, 104, 208 | `__memp_backup_open` |
| P | `mfp` | `MPOOLFILE *` | `mpf->mfp` | 63, 105, 212 | `__memp_backup_open` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 234 | `__memp_check_backup` |
| P1 | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 255 | `__memp_failchk` |

### `src/mp/mp_bh.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|-|---|---|---|
| P | `env` | `ENV *` | `dbmp->env` | 34, 508, 548, 739 | `__memp_bhwrite` |
| P | `env` | `ENV *` | `dbmfp->env` | 212, 680 | `__memp_pgread` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 213, 512, 682 | `__memp_pgread` |
| V | `pagesize` | `uint32_t` | `mfp->pagesize` | 214 | `__memp_pgread` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 328 | `__memp_pgwrite_prep` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 329 | `__memp_pgwrite_prep` |
| P | `env` | `ENV *` | `c->env` | 391 | `__memp_pgwrite_finish` |
| W | `bhp` | `BH *` | `c->bhp` | 392 | `__memp_pgwrite_finish` |
| P | `hp` | `DB_MPOOL_HASH *` | `c->hp` | 393 | `__memp_pgwrite_finish` |
| P | `dbmfp` | `DB_MPOOLFILE *` | `w->dbmfp` | 511 | `__memp_aio_writeback_finish` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 681 | `__memp_pg` |
| P | `mpreg` | `DB_MPREG *` | `dbmp->pg_inout` | 685 | `__memp_pg` |
| P | `c_mp` | `MPOOL *` | `infop->primary` | 824 | `__memp_bhfree` |

### `src/mp/mp_fget.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbmfp->env` | 31, 197, 1263 | `__memp_fget_pp` |
| P | `rtd` | `TXN_DETAIL *` | `(TXN_DETAIL *)txn->td` | 114 | `__memp_si_rwconflict` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 198, 1264, 1404 | `__memp_fget` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 200, 1265 | `__memp_fget` |
| W | `td` | `TXN_DETAIL *` | `(TXN_DETAIL *)txn->td` | 232 | `__memp_fget` |
| W | `read_lsnp` | `DB_LSN *` | `&td->read_lsn` | 234 | `__memp_fget` |
| W | `c_mp` | `MPOOL *` | `infop->primary` | 298, 668 | `__memp_fget` |
| P | `reginfo` | `REGINFO *` | `env->env_reginfo` | 1125 | `__memp_fget` |
| V | `pinmax` | `uint32_t` | `ip->dbth_pinmax` | 1127 | `__memp_fget` |
| P | `renv` | `REGENV *` | `reginfo->primary` | 1128 | `__memp_fget` |
| P1 | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 1155 | `__memp_fget` |
| P | `c_mp` | `MPOOL *` | `infop->primary` | 1283 | `__memp_fget_opt` |
| V | `gen` | `uint8_t` | `bhp->gen` | 1298 | `__memp_fget_opt` |
| V | `region` | `int` | `sample->bhp->region` | 1405 | `__memp_fget_opt_release` |

### `src/mp/mp_fmethod.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 31 | `__memp_fcreate_pp` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 150, 175, 417 | `__memp_get_flags` |
| P | `env` | `ENV *` | `dbmfp->env` | 174, 258, 285, 322, 416 | `__memp_set_flags` |

### `src/mp/mp_fopen.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbmfp->env` | 32, 101, 818, 844 | `__memp_fopen_pp` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 102, 627, 845, 1086 | `__memp_fopen` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 103 | `__memp_fopen` |
| P | `env` | `ENV *` | `dbmp->env` | 719, 989 | `__memp_mpf_alloc` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 909 | `__memp_fclose` |
| P | `sp` | `DB_MPOOL_STAT *` | `&mp->stat` | 1050 | `__memp_mf_discard` |

### `src/mp/mp_fput.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbmfp->env` | 53, 90, 366, 399 | `__memp_fput_pp` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 91 | `__memp_fput` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 92, 299 | `__memp_fput` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 93 | `__memp_fput` |
| P | `c_mp` | `MPOOL *emp_fput` |
| P | `reginfo` | `REGINFO *` | `env->env_reginfo` | 164, 300 | `__memp_fput` |
| V | `warmth` | `uint32_t` | `bhp->priority` | 267 | `__memp_fput` |
| P1 | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 367, 400 | `__memp_wire` |

### `src/mp/mp_fset.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbmfp->env` | 36, 139 | `__memp_dirty` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 37 | `__memp_dirty` |
| W | `pgno` | `db_pgno_t` | `bhp->pgno` | 43 | `__memp_dirty` |
| W | `ancestor` | `DB_TXN *` | `ancestor->parent)` | 61 | `__memp_dirty` |
| P | `c_mp` | `MPOOL *` | `infop->primary` | 101 | `__memp_dirty` |

### `src/mp/mp_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 53, 88, 166, 197, 224, 251, 275, 305, 332, 359, 388, 409, 424, 444, 459, 479 | `__memp_get_cachesize` |
| P1 | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 58, 174, 205, 229, 256, 280, 310, 337, 364, 393, 429, 464 | `__memp_get_cachesize` |
| W | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 521 | `__memp_nameop` |
| P | `env` | `ENV *` | `dbmfp->env` | 683, 749, 786, 815, 842 | `__memp_ftruncate` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 684, 751, 788, 817, 844, 876 | `__memp_ftruncate` |
| V | `last_pgno` | `db_pgno_t` | `mfp->last_pgno` | 688 | `__memp_ftruncate` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 750, 787, 816, 843 | `__memp_alloc_freelist` |

### `src/mp/mp_mvcc.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbmp->env` | 26, 122, 343 | `__memp_bh_settxn` |
| P | `env` | `ENV *` | `dbc->env` | 63 | `__memp_skip_curadj` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 64 | `__memp_skip_curadj` |
| P | `dbmfp` | `DB_MPOOLFILE *` | `dbc->dbp->mpf` | 65 | `__memp_skip_curadj` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 66 | `__memp_skip_curadj` |
| W | `txn` | `DB_TXN *` | `dbc->txn` | 70 | `__memp_skip_curadj` |
| W | `txn` | `DB_TXN *` | `txn->parent)` | 70 | `__memp_skip_curadj` |
| P | `c_mp` | `MPOOL *` | `infop->primary` | 123, 345 | `__memp_bh_freeze` |
| V | `pagesize` | `uint32_t` | `mfp->pagesize` | 127, 348 | `__memp_bh_freeze` |
| V | `mutex` | `db_mutex_t` | `frozen_bhp->mtx_buf` | 234 | `__memp_bh_freeze` |
| V | `mutex` | `db_mutex_t` | `alloc_bhp->mtx_buf` | 365 | `__memp_bh_thaw` |

### `src/mp/mp_region.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 34, 210, 341, 366, 412, 443 | `__memp_open` |
| W | `cache_size` | `roff_t` | `reginfo.rp->max` | 66 | `__memp_open` |
| P | `mp` | `MPOOL *` | `infop->primary` | 216 | `__memp_init` |
| W | `max_nreg` | `size_t` | `dbenv->mp_ncache` | 353 | `__memp_max_regions` |
| W | `htab_buckets` | `uint32_t` | `dbenv->mp_mtxcount` | 429 | `__memp_region_mutex_count` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 476 | `__memp_env_refresh` |
| V | `nreg` | `uint32_t` | `mp->nreg` | 484 | `__memp_env_refresh` |
| W | `c_mp` | `MPOOL *` | `infop->primary` | 498, 557 | `__memp_env_refresh` |

### `src/mp/mp_register.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 25 | `__memp_register_pp` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 52 | `__memp_register` |

### `src/mp/mp_resize.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 34, 527 | `__memp_get_bucket` |
| V | `nbuckets` | `uint32_t` | `mp->nbuckets` | 40 | `__memp_get_bucket` |
| P | `c_mp` | `MPOOL *` | `infop->primary` | 55 | `__memp_get_bucket` |
| V | `new_nbuckets` | `uint32_t` | `mp->nbuckets` | 83 | `__memp_get_bucket` |
| P | `env` | `ENV *` | `dbmp->env` | 117, 32, 452, 489 | `__memp_merge_buckets` |
| P | `old_mp` | `MPOOL *` | `old_infop->primary` | 126 | `__memp_merge_buckets` |
| P | `new_mp` | `MPOOL *` | `new_infop->primary` | 132 | `__memp_merge_buckets` |
| V | `new_bucket` | `uint32_t` | `mp->nbuckets` | 316 | `__memp_add_bucket` |
| P | `env` | `ENV *` | `dbenv->env` | 521, 545 | `__memp_get_cache_max` |

### `src/mp/mp_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 38, 289 | `__memp_stat_pp` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 65, 219, 248, 434, 518 | `__memp_stat` |
| P | `c_mp` | `MPOOL *` | `reginfo->primary` | 569 | `__memp_print_hash` |

### `src/mp/mp_sync.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 43, 77, 250, 814, 904, 995 | `__memp_walk_files` |
| P | `env` | `ENV *` | `dbenv->env` | 101 | `__memp_sync_pp` |
| P1 | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 127 | `__memp_sync` |
| P | `env` | `ENV *` | `dbmfp->env` | 164 | `__memp_fsync_pp` |
| P | `mfp` | `MPOOLFILE *` | `dbmfp->mfp` | 181, 1024 | `__memp_fsync` |
| V | `maxopenfd` | `int` | `mp->mp_maxopenfd` | 353 | `__memp_sync_int` |
| V | `mutex` | `db_mutex_t` | `hp->mtx_hash` | 530 | `__memp_sync_int` |
| W | `last_mf_offset` | `roff_t` | `bhp->mf_offset` | 622 | `__memp_sync_int` |
| P | `env` | `ENV *` | `dbmp->env` | 956 | `__memp_mf_sync` |

### `src/mp/mp_trickle.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 26 | `__memp_trickle_pp` |
| P | `dbmp` | `DB_MPOOL *` | `env->env_mp_handle` | 46 | `__memp_trickle` |

### `src/mutex/mut_alloc.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 63 | `__mutex_alloc_int` |
| P | `mtxmgr` | `DB_MUTEXMGR *` | `env->env_mutex_handle` | 64 | `__mutex_alloc_int` |
| P | `mtxregion` | `DB_MUTEXREGION *` | `mtxmgr->reginfo.primary` | 65, 237 | `__mutex_alloc_int` |
| P1 | `mtxmgr` | `DB_MUTEXMGR *` | `env->env_mutex_handle` | 236 | `__mutex_free_int` |

### `src/mutex/mut_failchk.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 32 | `__mut_failchk` |
| P1 | `mtxmgr` | `DB_MUTEXMGR *` | `env->env_mutex_handle` | 33 | `__mut_failchk` |
| P | `mtxregion` | `DB_MUTEXREGION *` | `mtxmgr->reginfo.primary` | 34 | `__mut_failchk` |

### `src/mutex/mut_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 22, 44, 71, 91, 109, 126, 163, 179, 196, 212, 229, 245, 263 | `__mutex_alloc_pp` |

### `src/mutex/mut_pthread.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 142, 476 | `__db_pthread_mutex_prep` |

### `src/mutex/mut_region.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 34, 119, 277, 290, 308 | `__mutex_open` |
| P | `mtxregion` | `DB_MUTEXREGION *` | `mtxmgr->reginfo.primary` | 128, 245 | `__mutex_region_init` |
| P | `mtxmgr` | `DB_MUTEXMGR *` | `env->env_mutex_handle` | 243 | `__mutex_env_refresh` |
| P | `reginfo` | `REGINFO *` | `&mtxmgr->reginfo` | 244 | `__mutex_env_refresh` |

### `src/mutex/mut_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 31, 90 | `__mutex_stat_pp` |
| P | `mtxmgr` | `DB_MUTEXMGR *` | `env->env_mutex_handle` | 55, 138, 241 | `__mutex_stat` |
| P | `mtxregion` | `DB_MUTEXREGION *` | `mtxmgr->reginfo.primary` | 56, 139, 242 | `__mutex_stat` |
| P | `dbenv` 331 | `__mutex_print_debug_stats` |

### `src/mutex/mut_tas.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 80, 122, 307, 446 | `__db_tas_mutex_init` |
| P1 | `mtxmgr` | `DB_MUTEXMGR *` | `env->env_mutex_handle` | 127, 312 | `__db_tas_mutex_lock_int` |
| P | `mtxregion` | `DB_MUTEXREGION *` | `mtxmgr->reginfo.primary` | 128, 313 | `__db_tas_mutex_lock_int` |
| W | `nspins` | `uint32_t` | `mtxregion->stat.st_mutex_tas_spins` | 165, 339 | `__db_tas_mutex_lock_int` |

### `src/os/os_aio_pool.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `st` | `AIO_POOL_STATE *` | `ctx->priv` | 201, 229 | `__aio_pool_submit` |

### `src/os/os_aio_posix.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `st` | `AIO_POSIX_STATE *` | `ctx->priv` | 101, 168 | `__aio_posix_submit` |

### `src/os/os_fid.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `tmp` | `uint32_t` | `(uint32_t)sb.st_ino` | 70 | `__os_fileid` |
| W | `tmp` | `uint32_t` | `(uint32_t)sb.st_dev` | 74 | `__os_fileid` |

### `src/os/os_handle.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P1 | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 137 | `__os_closehandle` |

### `src/os/os_map.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 34, 223, 296, 320, 355 | `__os_attach` |
| W | `id` | `int` | `rp->segid` | 134 | `__os_attach` |
| P | `rp` | `REGION *` | `infop->rp` | 225 | `__os_detach` |
| V | `segid` | `int` | `rp->segid` | 238 | `__os_detach` |

### `src/os/os_tmpdir.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| Pᵐ | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 29 | `__os_tmpdir` |

### `src/qam/qam.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 46, 99, 208, 343, 473, 587, 1121, 1286, 1477, 1548 | `__qam_position` |
| P | `cp` | `QUEUE_CURSOR *` | `(QUEUE_CURSOR *)dbc->internal` | 47, 214, 345, 475, 590, 1123, 1288, 1439, 1595 | `__qam_position` |
| P | `env` | `ENV *` | `dbp->env` | 100, 209, 588 | `__qam_pitem` |
| P | `t` | `QUEUE *` | `(QUEUE *)dbp->q_internal` | 101, 619 | `__qam_pitem` |
| W | `p` | `uint8_t *` | `qp->data` | 108 | `__qam_pitem` |
| W | `dest` | `uint8_t *` | `datap->data` | 153 | `__qam_pitem` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 210, 344, 474, 589, 1122, 1287, 1556 | `__qamc_put` |
| W | `new_first` | `db_recno_t` | `cp->recno` | 279, 286 | `__qamc_put` |
| W | `new_cur` | `db_recno_t` | `cp->recno` | 280, 291 | `__qamc_put` |
| W | `recno` | `db_recno_t` | `meta->cur_recno` | 355 | `__qam_append` |
| P | `qp` | `QUEUE *` | `(QUEUE *)dbp->q_internal` | 436 | `__qam_append` |
| V | `first` | `db_recno_t` | `meta->first_recno` | 487 | `__qamc_del` |
| P | `pagep` | `PAGE *` | `cp->page` | 509 | `__qamc_del` |
| W | `metapno` | `db_pgno_t` | `t->q_meta` | 620 | `__qamc_get` |
| W | `first` | `db_recno_t` | `meta->first_recno` | 724 | `__qamc_get` |
| W | `pg` | `PAGE *` | `cp->page` | 856, 1034 | `__qamc_get` |
| V | `save_page` | `db_pgno_t` | `cp->pgno` | 1126 | `__qam_consume` |
| V | `save_indx` `cp->indx` | 1127 | `__qam_consume` |
| V | `save_recno` | `db_recno_t` | `cp->recno` | 1128 | `__qam_consume` |
| V | `save_lock` | `DB_LOCK` | `cp->lock` | 1129 | `__qam_consume` |
| V | `current` | `db_recno_t` | `meta->cur_recno` | 1173 | `__qam_consume` |
| V | `pagesize` | `uint32_t` | `dbp->pgsize` | 1292 | `__qam_bulk` |
| P | `dbuf` | `uint8_t *` | `data->data` | 1300 | `__qam_bulk` |
| W | `space` | `int` | `(int)data->ulen` | 1304 | `__qam_bulk` |
| W | `rlock` | `DB_LOCK` | `cp->lock` | 1312 | `__qam_bulk` |
| P | `pg` | `PAGE *` | `cp->page` | 1325 | `__qam_bulk` |
| W | `indx` | `db_indx_t` | `cp->indx` | 1326 | `__qam_bulk` |
| P | `orig` | `QUEUE_CURSOR *` | `(QUEUE_CURSOR *)orig_dbc->internal` | 1463 | `__qamc_dup` |
| P | `new` | `QUEUE_CURSOR *` | `(QUEUE_CURSOR *)new_dbc->internal` | 1464 | `__qamc_dup` |
| W | `cp` | `QUEUE_CURSOR *` | `(QUEUE_CURSOR *)dbc->internal` | 1480 | `__qamc_init` |

### `src/qam/qam_conv.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `pginfo` | `DB_PGINFO *` | `(DB_PGINFO *)cookie->data` | 50 | `__qam_pgin_out` |

### `src/qam/qam_files.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 40 | `__qam_fprobe` |
| P | `env` | `ENV *` | `dbp->env` | 41, 374, 447, 490, 578, 768 | `__qam_fprobe` |
| P | `qp` | `QUEUE *` | `(QUEUE *)dbp->q_internal` | 42, 375, 448, 489, 580, 769 | `__qam_fprobe` |
| W | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 46 | `__qam_fprobe` |
| W | `array` | `MPFARRAY *` | `&qp->array1` | 71, 453, 496 | `__qam_fprobe` |
| W | `array` | `MPFARRAY *` | `&qp->array2` | 92, 145, 455, 498 | `__qam_fprobe` |
| W | `oldext` | `uint32_t` | `array->n_extent` | 108 | `__qam_fprobe` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 579 | `__qam_gen_filelist` |
| V | `current` | `db_recno_t` | `meta->cur_recno` | 595 | `__qam_gen_filelist` |
| W | `first` | `db_recno_t` | `meta->first_recno` | 596 | `__qam_gen_filelist` |
| P | `qp` | `QUEUE *` | `dbp->q_internal` | 681, 914, 951 | `__qam_extent_names` |

### `src/qam/qam_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| W | `array` | `MPFARRAY *` | `&t->array1` | 59 | `__qam_db_close` |
| W | `mpfp` | `struct __qmpf *` | `array->mpfarray` | 61 | `__qam_db_close` |
| W | `i` | `uint32_t` | `array->low_extent` | 63 | `__qam_db_close` |
| P | `mpf` | `DB_MPOOLFILE *` | `mpfp->mpf` | 64 | `__qam_db_close` |
| W | `array` | `MPFARRAY *` | `&t->array2` | 74 | `__qam_db_close` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 127 | `__queue_pageinfo` |
| P | `env` | `ENV *` | `dbp->env` | 249 | `__qam_rr` |
| P | `qp` | `QUEUE *` | `(QUEUE *)tmpdbp->q_internal` | 277 | `__qam_rr` |

### `src/qam/qam_open.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 33, 152, 209, 286 | `__qam_open` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 34, 272 | `__qam_open` |
| P | `t` | `QUEUE *` | `dbp->q_internal` | 35, 127, 210 | `__qam_open` |
| V | `vers` | `uint32_t` | `qmeta->dbmeta.version` | 159 | `__qam_metachk` |

### `src/qam/qam_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `cp` | `QUEUE_CURSOR *` | `(QUEUE_CURSOR *)dbc->internal` | 47 | `__qam_adjust_first` |
| P | `file_dbp` | `DB *` | `rec.dbp` | 134, 224, 352, 467, 584 | `__qam_incfirst_recover` |
| P | `cp` | `QUEUE_CURSOR *` | `(QUEUE_CURSOR *)rec.dbc->internal` | 280 | `__qam_mvptr_recover` |

### `src/qam/qam_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `dbc->dbp` | 37, 188 | `__qam_stat` |
| P | `mpf` | `DB_MPOOLFILE *` | `dbp->mpf` | 40 | `__qam_stat` |
| P | `t` | `QUEUE *` | `dbp->q_internal` | 42 | `__qam_stat` |
| P | `env` | `ENV *` | `dbp->env` | 189 | `__qam_stat_print` |

###rify.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 31, 397 | `__qam_vrfy_meta` |
| P | `qp` | `QUEUE *` | `(QUEUE *)dbp->q_internal` | 32 | `__qam_vrfy_meta` |
| V | `pg_ext` | `db_pgno_t` | `vdp->page_ext` | 207 | `__qam_meta2pgset` |
| P | `qp` | `QUEUE *` | `dbp->q_internal` | 398 | `__qam_vrfy_walkqueue` |
| V | `pg_ext` | `db_pgno_t` | `qp->page_ext` | 400 | `__qam_vrfy_walkqueue` |
| W | `nextents` | `int` | `vdp->nextents` | 456 | `__qam_vrfy_walkqueue` |
| V | `pagesize` | `uint32_t` | `(uint32_t)dbp->mpf->mfp->pagesize` | 602 | `__qam_salvage` |

### `src/rep/rep_backup.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 105, 526, 600, 1115, 2804 | `__rep_update_req` |
| P | `rep` | `REP *` | `db_rep->region` | 106, 527, 601, 809, 1116, 1453, 2367, 2805 | `__rep_update_req` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 116, 599, 1262, 2642 | `__rep_update_req` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 217, 3092 | `__rep_find_dbs` |
| W | `ddir` | `char **` | `dbenv->db_data_dir` | 227, 3102 | `__rep_find_dbs` |
| W | `p` | `db_pgno_t` | `msgfp->pgno` | 656 | `__rep_page_sendpages` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 808, 1452, 1624, 1761, 1948, 2366, 2700 | `__rep_update_setup` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 810, 1762, 2078, 2325, 2368 | `__rep_update_setup` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 811, 1263, 1763, 2079, 2326, 2369, 2643 | `__rep_update_setup` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 812, 1625, 1764, 1949, 2055, 2131, 2185, 2470 | `__rep_update_setup` |
| P | `renv` | `REGENV *` | `infop->primary` | 813, 1950, 2186 | `__rep_update_setup` |
| W | `verify_lsn` | `DB_LSN` | `lp->verify_lsn` | 818 | `__rep_update_setup` |
| W | `count` | `uint32_t` | `rup->num_files` | 842 | `__rep_update_setup` |
| V | `lastfile` | `uint32_t` | `lp->lsn.file` | 1286 | `__rep_remove_logs` |
| P | `name` | `char *` | `rfp->info.data` | 1313 | `__rep_remove_file` |
| W | `p` | `uint8_t *` | `(uint8_t *)rec->data` | 1403 | `__rep_bulk_page` |
| P | `mpf` | `DB_MPOOLFILE *` | `db_rep->file_mpf` | 1722 | `__rep_write_page` |
| P | `pginfo` | `DB_PGINFO *` | `(DB_PGINFO *)pgcookie.data` | 1725 | `__rep_write_page` |
| P | `queue_dbp` | `DB *` | `db_rep->queue_dbc->dbp` | 1970 | `__rep_init_cleanup` |
| P | `namep` | `char *` | `rfp->info.data` | 2020 | `__rep_cleanup_nimdbs` |
| P | `rep` | `REP *` | `env->env_rep_handle->region` | 2054 | `__rep_clean_interrupted` |
| P1 | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 2644 | `__rep_log_setup` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 2645 | `__rep_log_setup` |
| W | `queue_dbp` | `DB *` | `db_rep->queue_dbc->dbp` | 2727 | `__rep_queue_filedone` |
| W | `dir` | `char *` | `env->env_db_home` | 2920 | `__rep_reset_init` |

### `src/rep/rep_elect.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 48 | `__rep_elect_pp` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 49 | `__rep_elect_pp` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 112, 635, 843, 1139, 1237, 1353 | `__rep_elect_int` |
| P | `rep` | `REP *` | `db_rep->region` | 113, 636, 844, 1140, 1238, 1354 | `__rep_elect_int` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 114, 637, 845 | `__rep_elect_int` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 115, 638, 846 | `__rep_elect_int` |
| V | `realpri` | `uint32_t` | `rep->priority` | 152 | `__rep_elect_int` |
| W | `lsn` | `DB_LSN` | `lp->lsn` | 176, 643, 852 | `__rep_elect_int` |
| W | `egen` | `uint32_t` | `rep->egen` | 193, 274, 776, 791 | `__rep_elect_int` |
| V | `repflags` | `uint32_t` | `rep->elect_flags` | 215 | `__rep_elect_int` |
| W | `timeout` | `db_timeout_t` | `rep->elect_timeout` | 297 | `__rep_elect_int` |
| W | `timeo_t` | `rep->full_elect_timeout` | 300 | `__rep_elect_int` |
| W | `send_vote` | `int` | `rep->winner` | 453 | `__rep_elect_int` |
| P | `ovi` | `REP_OLD_VOTE_INFO *` | `(REP_OLD_VOTE_INFO *)rec->data` | 654, 876 | `__rep_vote1` |
| V | `vote1` | `VOTE1_CONTENT` | `rep->vote1` | 775 | `__rep_vote1` |
| V | `master` | `int` | `rep->winner` | 785 | `__rep_vote1` |
| W | `lsn` | `DB_LSN` | `rep->w_lsn` | 786 | `__rep_vote1` |
| V | `egen` | `uint32_t` | `rep->egen` | 861 | `__rep_vote2` |
| P | `rep` | `REP *` | `env->env_rep_handle->region` | 1289 | `__rep_grow_sites` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 1299 | `__rep_grow_sites` |
| P | `renv` | `REGENV *` | `infop->primary` | 1300 | `__rep_grow_sites` |

### `src/rep/rep_lease.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 36, 94, 164, 263, 415, 446 | `__rep_update_grant` |
| P | `rep` | `REP *` | `db_rep->region` | 37, 95, 165, 264, 416, 447 | `__rep_update_grant` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 38, 265 | `__rep_update_grant` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 39, 266 | `__rep_update_grant` |
| P | `rep` | `REP *` | `env->env_rep_handle->region` | 120 | `__rep_lease_table_alloc` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 122, 224, 261, 417 | `__rep_lease_table_alloc` |
| P | `renv` | `REGENV *` | `infop->primary` | 123 | `__rep_lease_table_alloc` |
| W | `lease_lsn` | `DB_LSN` | `lp->max_perm_lsn` | 268 | `__rep_lease_check` |
| W | `exptime` | `struct timespec` | `rep->grant_expire` | 448 | `__rep_lease_waittime` |
| W | `to` | `db_timeout_t` | `rep->lease_timeout` | 463 | `__rep_lease_waittime` |

### `src/rep/rep_log.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 38, 233, 335, 500 | `__rep_allreq` |
| P | `rep` | `REP *` | `db_rep->region` | 39, 234, 336, 501 | `__rep_allreq` |
| W | `oldfilelsn` | `DB_LSN` | `repth.lsn` | 185, 677 | `__rep_allreq` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 235, 726, 885 | `__rep_log` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 236, 727, 886 | `__rep_log` |
| V | `master` | `int` | `rep->master_id` | 270 | `__rep_log` |
| W | `lsn` | `DB_LSN` | `lp->ready_lsn` | 283 | `__rep_log` |
| W | `lsn` | `DB_LSN` | `rp->lsn` | 285, 530 | `__rep_log` |
| W | `p` | `uint8_t *` | `(uint8_t *)rec->data` | 393 | `__rep_log_split` |
| W | `next_lsn` | `DB_LSN` | `lp->ready_lsn` | 731 | `__rep_loggap_req` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 823 | `__rep_logready` |
| P | `renv` | `REGENV *` | `infop->primary` | 824 | `__rep_logready` |
| W | `endlsn` | `DB_LSN` | `lp->lsn` | 889 | `__rep_chk_newfile` |

### `src/rep/rep_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 38, 82, 103, 149, 334, 1455, 1491, 1524, 1568, 1592, 1616, 1637, 1747, 1802, 1843, 1889, 1948, 1977, 2045, 2096 | `__rep_env_create` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 114, 150, 335, 921, 1069, 1456, 1492, 1525, 1546, 1569, 1593, 1617, 1638, 1748, 1803, 1844, 1890, 1931, 1949, 1978, 2046, 2097, 2579 | `__rep_get_config` |
| P | `rep` | `REP *` | `db_rep->region` | 120, 185, 412, 922, 989, 1070, 1237, 1461, 1502, 1550, 1576, 1599, 1622, 1639, 1749, 1808, 1853, 1934, 1954, 2011, 2111, 2371, 2580 | `__rep_get_config` |
| V | `orig`rep->config` | 223 | `__rep_set_config` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 233, 1864 | `__rep_set_config` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 234, 501, 1190, 2110, 2373 | `__rep_set_config` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 411, 988, 1236, 2370 | `__rep_start_int` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 413, 2310 | `__rep_start_int` |
| P | `renv` | `REGENV *` | `infop->primary` | 414, 2311 | `__rep_start_int` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 500, 1189, 2109, 2372 | `__rep_start_int` |
| W | `new_gen` | `uint32_t` | `rep->egen` | 540 | `__rep_start_int` |
| W | `oldvers` | `uint32_t` | `lp->persist.version` | 666 | `__rep_start_int` |
| W | `lsn` | `DB_LSN` | `lp->lsn` | 689, 2380 | `__rep_start_int` |
| P | `region` | `DB_TXNREGION *` | `env->env_tx_handle->reginfo.primary` | 707 | `__rep_start_int` |
| P | `renv` | `REGENV *` | `env->env_reginfo->primary` | 923 | `__rep_save_lsn_hist` |
| W | `rdbpp` | `DB **` | `&db_rep->rep_db` | 1075 | `__rep_client_dbinit` |
| W | `rdbpp` | `DB **` | `&db_rep->file_dbp` | 1078 | `__rep_client_dbinit` |
| P | `p1` | `const uint8_t *` | `dbt1->data` | 1147 | `__rep_bt_cmp` |
| P | `p2` | `const uint8_t *` | `dbt2->data` | 1148 | `__rep_bt_cmp` |
| P1 | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 1187 | `__rep_abort_prepared` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 1188 | `__rep_abort_prepared` |
| W | `ckp_lsn` | `DB_LSN` | `ckp_args->ckp_lsn` | 1291 | `__rep_restore_prepared` |
| V | `txnid` | `uint32_t` | `regop_args->txnp->txnid` | 1385 | `__rep_restore_prepared` |
| V | `txnop` | `uint32_t` | `regop_args->opcode` | 1386 | `__rep_restore_prepared` |
| V | `prev` | `uint32_t` | `rep->priority` | 1600 | `__rep_set_priority` |
| W | `lsn` | `DB_LSN` | `lp->verify_lsn` | 2121 | `__rep_sync` |
| V | `master` | `int` | `rep->master_id` | 2124 | `__rep_sync` |
| P | `rep` | `REP *` | `env->env_rep_handle->region` | 2192, 2309 | `__rep_txn_applied` |
| V | `gen` | `uint32_t` | `rep->gen` | 2374 | `__rep_check_applied` |
| W | `lsn` | `DB_LSN` | `lp->max_perm_lsn` | 2384 | `__rep_check_applied` |

### `src/rep/rep_record.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 145 | `__rep_process_message_pp` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 214, 1420, 1647, 1762, 1795, 2073, 2219, 2311, 2332 | `__rep_process_message_int` |
| P | `rep` | `REP *` | `db_rep->region` | 215, 1019, 1421, 1648, 1861, 2074, 2220, 2312, 2333 | `__rep_process_message_int` |
| W | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 216, 664 | `__rep_process_message_int` |
| W | `lp` | `LOG *` | `dblp->reginfo.primary` | 217, 665 | `__rep_process_message_int` |
| W | `infop` | `REGINFO *` | `env->env_reginfo` | 218, 906 | `__rep_process_message_int` |
| W | `renv` | `REGENV *` | `infop->primary` | 219, 907 | `__rep_process_message_int` |
| P | `orp` | `REP_OLD_CONTROL *` | `(REP_OLD_CONTROL *)control->data` | 235 | `__rep_process_message_int` |
| P | `rp46` | `REP_46_CONTROL *` | `(REP_46_CONTROL *)control->data` | 249 | `__rep_process_message_int` |
| W | `gen` | `uint32_t` | `rep->gen` | 366 | `__rep_process_message_int` |
| V | `master_id` | `int` | `rep->master_id` | 367 | `__rep_process_message_int` |
| V | `savetime` | `time_t` | `renv->rep_timestamp` | 369 | `__rep_process_message_int` |
| W | `gen` | `uint32_t` | `rp->gen` | 437 | `__rep_process_message_int` |
| W | `lsn` | `DB_LSN` | `lp->lsn` | 515, 667, 766 | `__rep_process_message_int` |
| W | `lsn` | `DB_LSN` | `rp->lsn` | 973 | `__rep_process_message_int` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 1018, 1860 | `__rep_apply` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 1028, 1645, 2221 | `__rep_apply` |
| P | `dbp` | `DB *` | `db_rep->rep_db` | 1038, 1763, 1796, 1864 | `__rep_apply` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 1039, 1646, 1793, 1863, 2076, 2141, 2267 | `__rep_apply` |
| W | `max_lsn` | `Dn` | 1226 | `__rep_apply` |
| W | `max_lsn` | `DB_LSN` | `lp->max_perm_lsn` | 1244 | `__rep_apply` |
| W | `max_ts` | `struct timespec` | `lp->max_lease_ts` | 1255 | `__rep_apply` |
| V | `gen` | `uint32_t` | `rep->gen` | 1311 | `__rep_apply` |
| V | `master` | `int` | `rep->master_id` | 1312, 2116 | `__rep_apply` |
| W | `save_lsn` | `DB_LSN` | `rep->ckp_lsn` | 1323 | `__rep_apply` |
| W | `prev_lsn` | `DB_LSN` | `txn_args->prev_lsn` | 1456 | `__rep_process_txn` |
| W | `lock_dbt` | `DBT *` | `&txn_args->locks` | 1457 | `__rep_process_txn` |
| W | `prev_lsn` | `DB_LSN` | `txn42_args->prev_lsn` | 1465 | `__rep_process_txn` |
| W | `lock_dbt` | `DBT *` | `&txn42_args->locks` | 1466 | `__rep_process_txn` |
| W | `prev_lsn` | `DB_LSN` | `prep_args->prev_lsn` | 1474 | `__rep_process_txn` |
| W | `lock_dbt` | `DBT *` | `&prep_args->locks` | 1475 | `__rep_process_txn` |
| W | `c_lsn` | `DB_LSN` | `argp->c_lsn` | 1583 | `__rep_collect_txn` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 1709 | `__rep_do_ckp` |
| W | `ckp_lsn` | `DB_LSN` | `ckp_args->ckp_lsn` | 1714 | `__rep_do_ckp` |
| P | `rep` | `REP *` | `env->env_rep_handle->region` | 1717 | `__rep_do_ckp` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 1792, 1862, 2075, 2140 | `__rep_getnext` |
| P | `rp` | `__rep_control_args *` | `(__rep_control_args *)lsn_dbt.data` | 1830 | `__rep_getnext` |
| V | `repflags` | `uint32_t` | `rep->flags` | 2082 | `__rep_resend_req` |
| V | `sync_state` | `repsync_t` | `rep->sync_state` | 2083 | `__rep_resend_req` |
| W | `lsn` | `DB_LSN` | `lp->verify_lsn` | 2093 | `__rep_resend_req` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 2222 | `__rep_check_missing` |
| W | `end_lsn` | `DB_LSN *` | `&rep->last_lsn` | 2275 | `__rep_check_missing` |

### `src/rep/rep_region.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 31, 187, 308, 374 | `__rep_open` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 32, 213 | `__rep_open` |
| P | `renv` | `REGENV *` | `infop->primary` | 33, 214 | `__rep_open` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 211 | `__rep_env_refresh` |
| P | `rep` | `REP *` | `db_rep->region` | 212 | `__rep_env_refresh` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 309, 375 | `__rep_preclose` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 336 | `__rep_preclose` |

### `src/rep/rep_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 86, 305 | `__rep_stat_pp` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 218, 626 | `__rep_stat` |
| P | `rep` | `REP *` | `db_rep->region` | 219, 520, 627 | `__rep_stat` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 220, 580 | `__rep_stat` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 221 | `__rep_stat` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 519 | `__rep_print_all` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 521 | `__rep_print_all` |
| P | `renv` | `REGENV *` | `infop->primary` | 522 | `__rep_print_all` |
| P | `lp` | `LOG *` | `(LOG *)dblp->reginfo.primary` | 581 | `__rep_print_all` |

### `src/rep/rep_util.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 65, 204, 818, 901, 1015, 1054, 1147, 1191, 1238, 1260, 1427, 2377 | `__rep_bulk_message` |
| P | `rep` | `REP *` | `db_rep->region` | 66, 205, 301, 518, 819, 902, 1016, 1055, 1148, 1192, 1239, 1261, 1428, 2200, 2378 | `__rep_bulk_message` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 268, 300, 517, 2199, 2416 | `__rep_bulk_free` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 299 | `__rep_send_message` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 302, 519, 2379 | `__rep_send_message` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 303, 520, 2380 | `__rep_send_message` |
| W | `vers` | `uint32_t` | `lp->persist.` |
| W | `vers` | `uint32_t` | `cntrl->log_version` | 581 | `__rep_new_master` |
| W | `lsn` | `DB_LSN` | `lp->ready_lsn` | 674 | `__rep_new_master` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 794, 904, 1056, 1216 | `__rep_new_master` |
| P | `renv` | `REGENV *` | `infop->primary` | 795, 905, 1057, 1217 | `__rep_new_master` |
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 820, 2291 | `__rep_newmaster_empty` |
| P | `rep` | `REP *` | `env->env_rep_handle->region` | 950, 1118, 1310, 1321, 2240, 2290 | `__rep_show_progress` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 951 | `__rep_show_progress` |
| V | `ready_lsn` | `DB_LSN` | `lp->ready_lsn` | 965 | `__rep_show_progress` |
| P | `env` | `ENV *` | `dbp->env` | 1049 | `__db_rep_enter` |
| W | `tmp_verbose` | `uint32_t` | `env->env_dbenv->verbose` | 1914 | `__rep_print_int` |
| W | `rep` | `REP *` | `env->env_rep_handle->region` | 1921 | `__rep_print_int` |
| W | `s` | `const char *` | `env->env_dbenv->db_errpfx` | 1947 | `__rep_print_int` |
| W | `rectype` | `uint32_t` | `rp->rectype` | 1987 | `__rep_print_message` |
| V | `ctlflags` | `uint32_t` | `rp->flags` | 1988 | `__rep_print_message` |
| W | `i` | `int` | `rep->diag_index` | 2206 | `__rep_msg` |
| P | `goal` | `struct rep_waitgoal *` | `&waiter->goal` | 2244 | `__rep_notify_threads` |

### `src/rep/rep_verify.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 35, 237, 365 | `__rep_verify` |
| P | `rep` | `REP *` | `db_rep->region` | 36, 238, 366, 417, 555 | `__rep_verify` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 37, 239 | `__rep_verify` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 38, 240, 556 | `__rep_verify` |
| W | `prev_ckp` | `DB_LSN` | `lp->prev_ckp` | 61 | `__rep_verify` |
| V | `master` | `int` | `rep->master_id` | 73, 217, 332, 665 | `__rep_verify` |
| W | `lsn` | `DB_LSN` | `ckp_args->last_ckp` | 85 | `__rep_verify` |
| P | `rep` | `REP *` | `env->env_rep_handle->region` | 191 | `__rep_internal_init` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 416, 554 | `__rep_dorecovery` |
| W | `opcode` | `uint32_t` | `txnrec->opcode` | 468 | `__rep_dorecovery` |
| W | `opcode` | `uint32_t` | `txn42rec->opcode` | 473 | `__rep_dorecovery` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 553 | `__rep_verify_match` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 559 | `__rep_verify_match` |
| P | `renv` | `REGENV *` | `infop->primary` | 560 | `__rep_verify_match` |

### `src/repmgr/repmgr_elect.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 34, 113, 362, 451, 492 | `__repmgr_init_election` |
| P | `env` | `ENV *` | `th->env` | 86 | `__repmgr_elect_thread` |
| P | `rep` | `REP *` | `db_rep->region` | 114, 332, 385, 493 | `__repmgr_elect_main` |
| V | `flags` | `uint32_t` | `th->args.flags` | 115 | `__repmgr_elect_main` |
| V | `repstart_time` | `struct timespec` | `db_rep->repstart_time` | 240 | `__repmgr_elect_main` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 331 | `__repmgr_compute_response_time` |
| V | `ato` | `db_timeout_t` | `rep->ack_timeout` | 347 | `__repmgr_compute_response_time` |
| V | `eto` | `db_timeout_t` | `rep->elect_timeout` | 348 | `__repmgr_compute_response_time` |
| W | `nsites` | `uint32_t` | `db_rep->region->config_nsites` | 363 | `__repmgr_elect` |
| V | `invitation` | `uint32_t` | `rep->nsites` | 386 | `__repmgr_elect` |

### `src/repmgr/repmgr_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 62, 692, 735, 893, 929, 1176, 2344 | `__repmgr_start` |
| Pᵐ | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 63, 829, 932, 2019, 2079, 2299, 2346, 2419, 2456, 2539, 2595, 2637 | `__repmgr_start` |
| P | `rep` | `REP *` | `db_rep->region` | 64, 455, 548, 694, 737, 933, 1038, 1327, 2427, ` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 380, 408, 453, 547, 588, 620, 650, 693, 736, 786, 894, 1070, 1224, 1326, 1413, 1574, 1666, 1926 | `__repmgr_valid_config` |
| W | `th` | `REPMGR_RUNNABLE *` | `site->connector` | 875 | `__repmgr_await_threads` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 1037, 1182 | `get_shared_netaddr` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 1048, 2428, 2493 | `get_shared_netaddr` |
| P | `channel` | `CHANNEL *` | `db_channel->channel` | 1200, 1411, 1664 | `__repmgr_send_msg` |
| P | `env` | `ENV *` | `channel->env` | 1201, 1325, 1412, 1665, 1924 | `__repmgr_send_msg` |
| P | `db_channel` | `DB_CHANNEL *` | `channel->db_channel` | 1328 | `get_channel_connection` |
| V | `eid` | `int` | `rep->master_id` | 1346 | `get_channel_connection` |
| P | `conn` | `REPMGR_CONNECTION *` | `rw->conn` | 1558 | `response_complete` |
| P | `conn` | `REPMGR_CONNECTION *` | `channel->c.conn` | 1667 | `__repmgr_send_response` |
| P | `dbt` | `DBT *` | `&channel->response.dbt` | 1727 | `__repmgr_send_response` |
| P | `channel` | `CHANNEL *` | `dbchan->channel` | 1923 | `__repmgr_channel_close` |
| W | `conn` | `REPMGR_CONNECTION *` | `channel->c.conn` | 1934 | `__repmgr_channel_close` |
| W | `addr` | `repmgr_netaddr_t` | `site->net_addr` | 2045 | `__repmgr_join_group` |
| P | `host` | `char *` | `fwd.host.data` | 2131 | `join_group_at_site` |
| W | `gen` | `uint32_t` | `fwd.gen` | 2137 | `join_group_at_site` |
| P | `env` | `ENV *` | `dbsite->env` | 2418, 2455, 2538, 2592, 2636 | `__repmgr_get_config` |

### `src/repmgr/repmgr_msg.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `th->env` | 51 | `__repmgr_msg_thread` |
| Pᵐ | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 71, 425, 606, 679, 802, 925, 1086, 1393 | `message_loop` |
| P | `rep` | `REP *` | `db_rep->region` | 72, 282, 426, 1338, 1394 | `message_loop` |
| V | `membership` | `uint32_t` | `site->membership` | 89 | `message_loop` |
| P | `conn` | `REPMGR_CONNECTION *` | `msg->v.appmsg.conn` | 103 | `message_loop` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 172, 252, 281, 383, 1126, 1144, 1177, 1219, 1299, 1337, 1368, 1457 | `dispatch_app_message` |
| P | `dbt` | `DBT *` | `&msg->v.appmsg.buf` | 202 | `dispatch_app_message` |
| P | `data` | `uint8_t *` | `dbt->data` | 203 | `dispatch_app_message` |
| P | `conn` | `REPMGR_CONNECTION *` | `channel->c.conn` | 265 | `__repmgr_send_err_resp` |
| V | `generation` | `uint32_t` | `rep->gen` | 288 | `process_message` |
| V | `dirty` | `int` | `db_rep->gmdb_dirty` | 356 | `process_message` |
| V | `master` | `int` | `rep->master_id` | 428 | `send_permlsn` |
| P | `dbt` | `DBT *` | `&msg->v.gmdb_msg.request` | 572, 609, 682 | `serve_repmgr_request` |
| P | `conn` | `REPMGR_CONNECTION *` | `msg->v.gmdb_msg.conn` | 608, 681 | `serve_join_request` |
| P | `host` | `char *` | `site_info.host.data` | 612, 685 | `serve_join_request` |
| V | `status` | `uint32_t` | `site->membership` | 700 | `serve_remove_request` |
| V | `eid` | `int` | `db_rep->limbo_victim` | 812 | `resolve_limbo_int` |
| W | `addr` | `repmgr_netaddr_t` | `site->net_addr` | 816, 972, 1095 | `resolve_limbo_int` |
| V | `orig_status` | `uint32_t` | `site->membership` | 818 | `resolve_limbo_int` |
| W | `orig_lsn` | `DB_LSN` | `db_rep->limbo_failure` | 843, 993 | `resolve_limbo_int` |

### `src/repmgr/repmgr_net.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| V | `port` | `u_int` | `netaddr->port` | 99 | `__repmgr_connect` |
| Pᵐ | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 180, 241, 584, 642, 728, 997, 1078, 1207, 1466, 1544, 1618, 1646 | `__repmgr_propose_version` |
| P | `env` | `ENV *` | `dbenv->env` | 240 | `__repmgr_send` |
| P | `rep` | `REP *` | `db_rep->region` | 242, 604, 643, 1079, 1467, 1619 | `__repmgr_send` |
| W | `policy` | `int` | `rep->perm_policy` | 366 | `__repmgr_send` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 603, 860, 1248 | `__repmgr_sync_siteaddr` |
| V | `added` | `u_int` | `db_rep->site_cnt` | 613 | `__repmgr_sync_siteaddr` |
| V | `policy` | `int` | `perm->policy` | 999 | `got_acks` |
| V | `eid` | `int` | `conn->eid` | 1083, 1212 | `__repmgr_bust_connection` |
| W | `dbt` | `DBT *` | `&conn->input.repmgr_msg.cntrl` | 1334 | `__repmgr_destroy_conn` |
| W | `dbt` | `DBT *` | `&conn->input.repmgr_msg.rec` | 1337 | `__repmgr_destroy_conn` |
| P | `msg` | `REPMGR_FLAT *` | `out->msg` | 1361 | `__repmgr_destroy_conn` |
| V | `msg_size` | `size_t` | `msg->iovecs->total_bytes` | 1436 | `flatten` |

### `src/repmgr/repmgr_posix.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 114, 144, 200, 275, 343, 423, 480 | `__repmgr_await_cond` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 411 | `__repmgr_wake_msngers` |
| V | `fd` | `u_int` | `(u_int)conn->fd` | 619 | `__repmgr_conn_work` |

### `src/repmgr/repmgr_queue.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 25, 55, 87, 114 | `__repmgr_queue_destroy` |

### `src/repmgr/repmgr_sel.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `args->env` | 51 | `__repmgr_select_thread` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 65, 82, 157, 206, 1385 | `__repmgr_bow_out` |
| W | `t` | `struct timespec` | `retry->time` | 172 | `__repmgr_compute_timeout` |
| P | `rep` | `REP *` | `db_rep->region` | 207, 262, 548, 1299, 1776 | `__repmgr_next_timeout` |
| W | `t` | `struct timespec` | `db_rep->last_bcast` | 210 | `__repmgr_next_timeout` |
| W | `version` | `uint32_t` | `conn->version` | 217, 220 | `__repmgr_next_timeout` |
| W | `t` | `struct timespec` | `master->last_rcvd_timestamp` | 227 | `__repmgr_next_timeout` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 261 | `__repmgr_send_heartbeat` |
| Pᵐ | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 282, 346, 381, 410, 468, 547, 586, 941, 1186, 1232, 1298, 1533, 1705, 1775 | `__repmgr_connected_master` |
| V | `master_id` | `int` | `db_rep->region->master_id` | 283 | `__repmgr_connected_master` |
| V | `eid` | `int` | `retry->eid` | 356 | `__repmgr_retry_connections` |
| W | `th` | `REPMGR_RUNNABLE *` | `site->connector` | 413 | `__repmgr_try_one` |
| P | `env` | `ENV *` | `th->env` | 445 | `__repmgr_connector_thread` |
| W | `netaddr` | `repmgr_netaddr_t` | `site->net_addr` | 487 | `__repmgr_connector_main` |
| P | `dbt` | `DBT *` | `&resp->dbt` | 812 | `prepare_input` |
| W | `dbt` | `DBT *` | `&conn->input.repmgr_msg.cntrl` | 905, 915, 1109 | `__repmgr_prepare_simple_input` |
| W | `dbt` | `DBT *` | `&conn->input.repmgr_msg.rec` | 912, 993, 1112 | `__repmgr_prepare_simple_input` |
| V | `eid` | `int` | `conn->eid` | 958 | `dispatch_msgin` |
| P | `th` | `REPMGR_RUNNABLE *` | `site->connector` | 961 | `dispatch_msgin` |
| P | `hostname` | `char *` | `dbt->data` | 994, 1436 | `dispatch_msgin` |
| W | `dbt` | `DBT *` | `&msg->v.gmdb_msg.request` | 1150 | `process_own_msg` |
| W | `dbt` | `DBT *` | `&conn->input.rep_message->v.gmdb_msg.request` | 1183 | `process_own_msg` |
| P | `hostname` | `char *` | `conn->input.repmgr_msg.rec.data` | 1239, 1389 | `send_version_response` |
| P | `dbt` | `DBT *` | `&conn->input.repmgr_msg.rec` | 1431 | `__repmgr_find_version_info` |
| W | `port` | `u_int` | `hs2.por | 1473 | `accept_handshake` |
| W | `port` | `u_int` | `hs3.port` | 1481 | `accept_handshake` |
| W | `flags` | `uint32_t` | `hs3.flags` | 1483 | `accept_handshake` |
| W | `port` | `u_int` | `hs.port` | 1490 | `accept_handshake` |
| W | `flags` | `uint32_t` | `hs.flags` | 1492 | `accept_handshake` |
| W | `ack` | `uint32_t` | `hs.ack_policy` | 1493 | `accept_handshake` |
| P | `handshake` | `DB_REPMGR_V1_HANDSHAKE *` | `conn->input.repmgr_msg.cntrl.data` | 1510 | `accept_v1_handshake` |
| P | `retry` | `REPMGR_RETRY *` | `site->ref.retry` | 1585 | `process_parameters` |
| W | `ackp` | `__repmgr_permlsn_args *` | `conn->input.repmgr_msg.cntrl.data` | 1719 | `record_permlsn` |
| V | `gen` | `uint32_t` | `db_rep->region->gen` | 1733 | `record_permlsn` |
| W | `min_log` | `uint32_t` | `site->max_ack.file` | 1795 | `check_min_log_file` |
| P | `msg` | `REPMGR_FLAT *` | `output->msg` | 1814 | `__repmgr_write_some` |

### `src/repmgr/repmgr_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 27, 77, 202 | `__repmgr_stat_pp` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 47 | `__repmgr_stat` |
| P | `stats` | `DB_REPMGR_STAT *` | `&db_rep->region->mstat` | 48 | `__repmgr_stat` |
| V | `tmp` | `uintmax_t` | `stats->st_max_elect_threads` | 60 | `__repmgr_stat` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 203 | `__repmgr_site_list` |
| W | `rep` | `REP *` | `db_rep->region` | 209 | `__repmgr_site_list` |

### `src/repmgr/repmgr_util.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| Pᵐ | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 44, 93, 387, 520, 638, 945, 998, 1131, 1302, 1460, 1534, 1565, 1615, 1734 | `__repmgr_schedule_connection_attempt` |
| P | `rep` | `REP *` | `db_rep->region` | 45, 832, 946, 1023, 1076, 1132, 1537, 1566, 1616, 1703 | `__repmgr_schedule_connection_attempt` |
| P | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 199, 423, 448, 688, 730, 831, 873, 1047, 1387, 1403, 1422, 1492, 1510, 1702 | `__repmgr_new_site` |
| W | `i` | `int` | `v->offset` | 333 | `__repmgr_update_consumed` |
| W | `dbp` | `DB *` | `db_rep->gmdb` | 570 | `__repmgr_become_master` |
| V | `addr` | `repmgr_netaddr_t` | `site->net_addr` | 581 | `__repmgr_become_master` |
| V | `status` | `uint32_t` | `site->membership` | 582 | `__repmgr_become_master` |
| P | `infop` | `REGINFO *` | `env->env_reginfo` | 731, 833, 874, 951, 1617 | `__repmgr_join` |
| P | `addrp` | `repmgr_netaddr_t *` | `&site->net_addr` | 766 | `__repmgr_join` |
| P | `renv` | `REGENV *` | `infop->primary` | 875 | `__repmgr_share_netaddrs` |
| W | `i` | `u_int` | `db_rep->site_cnt` | 955 | `__repmgr_copy_in_added_sites` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 1021 | `__repmgr_failchk` |
| P1 | `db_rep` | `DB_REP *` | `env->env_rep_handle` | 1022, 1075 | `__repmgr_failchk` |
| P | `host` | `char *` | `(char *)key.host.data` | 1244 | `read_gmdb` |
| W | `host` | `char *` | `site_info.host.data` | 1329 | `__repmgr_refresh_membership` |
| W | `port` | `u_int16_t` | `site_info.port` | 1332 | `__repmgr_refresh_membership` |
| W | `host` | `char *` | `site->net_addr.host` | 1350 | `__repmgr_refresh_membership` |
| W | `port` | `u_int16_t` | `site->net_addr.port` | 1351 | `__repmgr_refresh_membership` |
| V | `g` | `uint32_t` | `db_rep->member_version_gen` | 1388 | `__repmgr_gmdb_version_cmp` |
| V | `v` | `uint32_t` | `db_rep->membership_version` | 1389 | `__repmgr_gmdb_version_cmorig` | `uint32_t` | `site->membership` | 1625 | `__repmgr_set_membership` |

### `src/sequence/seq_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbp` | `DB *` | `seq->seq_dbp` | 34, 115 | `__seq_stat` |
| P | `env` | `ENV *` | `dbp->env` | 35, 116 | `__seq_stat` |
| P | `env` | `ENV *` | `seq->seq_dbp->env` | 167 | `__seq_print_stats` |

### `src/sequence/sequence.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbp->env` | 81, 140, 493, 651, 802 | `db_sequence_create` |
| P | `dbp` | `DB *` | `seq->seq_dbp` | 139, 492, 650, 801 | `__seq_open_pp` |
| W | `rp` | `DB_SEQ_RECORD *` | `&seq->seq_record` | 226 | `__seq_open_pp` |
| W | `rp` | `DB_SEQ_RECORD *` | `seq->seq_data.data` | 272 | `__seq_open_pp` |
| W | `rp` | `DB_SEQ_RECORD *` | `seq->seq_rp` | 293, 546, 563, 652, 695, 704 | `__seq_open_pp` |
| P | `env` | `ENV *` | `seq->seq_dbp->env` | 367, 406, 431, 465, 771 | `__seq_set_cachesize` |
| P | `rp` | `DB_SEQ_RECORD *` | `seq->seq_rp` | 407, 434, 468 | `__seq_set_flags` |
| W | `data` | `DBT *` | `&seq->seq_data` | 495 | `__seq_update` |

### `src/txn/txn.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 133, 2190 | `__txn_begin_pp` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 207, 462 | `__txn_begin` |
| P | `lkreg` | `DB_LOCKREGION *` | `env->env_lk_handle->reginfo.primary` | 299 | `__txn_begin` |
| V | `nobj` | `uint32_t` | `lkreg->stat.st_objects` | 319 | `__txn_begin` |
| P | `td` | `TXN_DETAIL *` | `txn->td` | 340, 779, 1184, 1378, 1486, 1599 | `__txn_begin` |
| P | `ptd` | `TXN_DETAIL *` | `parent->td` | 343 | `__txn_begin` |
| P | `region` | `DB_LOCKREGION *` | `env->env_lk_handle->reginfo.primary` | 349, 731 | `__txn_begin` |
| P1 | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 391 | `__txn_recycle_id` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 392, 463, 1584, 1691, 2124 | `__txn_recycle_id` |
| P | `mgr` | `DB_TXNMGR *` | `txn->mgrp` | 460, 1337, 1484, 1582, 1689, 1953 | `__txn_begin_int` |
| P | `env` | `ENV *` | `mgr->env` | 461, 1338, 1485, 1583, 1690, 1954 | `__txn_begin_int` |
| P | `env` | `ENV *` | `txn->mgrp->env` | 751, 778, 1097, 1136, 1158, 1183, 1316, 1377, 1561 | `__txn_commit_pp` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 861, 1223 | `__txn_commit` |
| P | `renv` | `REGENV *` | `infop->primary` | 862, 1224 | `__txn_commit` |
| V | `id` | `uint32_t` | `renv->envid` | 866, 1228 | `__txn_commit` |
| P | `bp` | `uint8_t *` | `txn->token_buffer->buf` | 1135 | `__txn_build_token` |
| P | `renv` | `REGENV *` | `env->env_reginfo->primary` | 1137, 2248 | `__txn_build_token` |
| W | `td` | `TXN_DETAIL *` | `txn->td` | 1699, 2171, 2177 | `__txn_end` |
| P | `ptd` | `TXN_DETAIL *` | `txn->parent->td` | 1776 | `__txn_end` |
| W | `ptxn` | `DB_TXN *` | `txn->parent` | 1975 | `__txn_undo` |
| W | `ptxn` | `DB_TXN *` | `ptxn->parent` | 1976 | `__txn_undo` |
| W | `txnlist` | `DB_TXNHEAD *` | `ptxn->txn_list` | 1979 | `__txn_undo` |
| W | `txnlist` | `DB_TXNHEAD *` | `txn->txn_list` | 1981 | `__txn_undo` |
| P | `db_cipher` | `DB_CIPHER *` | `env->env_crypto_handle` | 2066 | `__txn_force_abort` |
| W | `key` | `uint8_t *` | `db_cipher->mac_key` | 2085 | `__txn_force_abort` |
| P | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 2123 | `__txn_preclose` |
| P | `region` | `DB_TXNREGION *` | `env->env_tx_handle->ret` |
| P | `bp` | `uint8_t *` | `token->buf` | 2196 | `__txn_applied_pp` |
| P | `lp` | `LOG *` | `env->env_lg_handle->reginfo.primary` | 2243 | `__txn_applied` |
| W | `lsn` | `DB_LSN` | `lp->lsn` | 2245 | `__txn_applied` |

### `src/txn/txn_chkpt.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 62 | `__txn_checkpoint_pp` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 122 | `__txn_checkpoint` |
| P | `lp` | `LOG *` | `dblp->reginfo.primary` | 123 | `__txn_checkpoint` |
| P1 | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 124, 383, 423, 447 | `__txn_checkpoint` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 125, 384, 424, 448 | `__txn_checkpoint` |
| P1 | `infop` | `REGINFO *` | `env->env_reginfo` | 126 | `__txn_checkpoint` |
| P | `renv` | `REGENV *` | `infop->primary` | 127 | `__txn_checkpoint` |
| V | `id` | `uint32_t` | `renv->envid` | 131 | `__txn_checkpoint` |
| V | `last_ckp_time` | `time_t` | `region->time_ckp` | 188 | `__txn_checkpoint` |
| W | `last_ckp` | `DB_LSN` | `region->last_ckp` | 303 | `__txn_checkpoint` |
| V | `lsn` | `DB_LSN` | `region->last_ckp` | 427 | `__txn_getckp` |

### `src/txn/txn_failchk.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 29 | `__txn_failchk` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 30 | `__txn_failchk` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 31 | `__txn_failchk` |
| V | `pid` | `pid_t` | `td->pid` | 80 | `__txn_failchk` |
| V | `tid` | `db_threadid_t` | `td->tid` | 81 | `__txn_failchk` |

### `src/txn/txn_method.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 41, 60, 81 | `__txn_get_tx_max` |

### `src/txn/txn_rec.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `lock_dbt` | `DBT *` | `&argp->locks` | 195 | `__txn_prepare_recover` |
| P | `lt` | `DB_LOCKTAB *` | `env->env_lk_handle` | 197 | `__txn_prepare_recover` |
| P | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 359 | `__txn_restore_txn` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 360 | `__txn_restore_txn` |

### `src/txn/txn_recover.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 28 | `__txn_recover_pp` |
| P | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 100 | `__txn_get_prepared` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 101 | `__txn_get_prepared` |
| W | `min` | `DB_LSN` | `td->begin_lsn` | 146 | `__txn_get_prepared` |

### `src/txn/txn_region.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 73, 362, 378, 401 | `__txn_init` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 100, 424, 456, 497, 613 | `__txn_init` |
| P | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 254, 575, 612 | `__txn_env_refresh` |
| P | `reginfo` | `REGINFO *` | `&mgr->reginfo` | 255 | `__txn_env_refresh` |
| V | `txnid` | `uint32_t` | `txn->txnid` | 272 | `__txn_env_refresh` |
| P | `fregion` | `DB_TXNREGION *` | `reginfo->primary` | 323 | `__txn_env_refresh` |
| P1 | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 423 | `__txn_id_set` |
| W | `old_lsn` | `DB_LSN` | `td->read_lsn` | 464 | `__txn_oldest_reader` |
| V | `mvcc_mtx` | `db_mutex_t` | `td->mvcc_mtx` | 513 | `__txn_reap_si_details` |

### `src/txn/txn_stat.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `env` | `ENV *` | `dbenv->env` | 34, 133 | `__txn_stat_pp` |
| P | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 61, 279 | `__txn_stat` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 62, 280 | `__txn_stat` egion->curtxns` | 65 | `__txn_stat` |
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 182 | `__txn_print_stats` |

### `src/txn/txn_util.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 363, 385, 438 | `__txn_fname_recorded` |
| P1 | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 364, 386 | `__txn_fname_recorded` |
| P | `td` | `TXN_DETAIL *` | `txn->td` | 433 | `__txn_dref_fname` |
| P | `dblp` | `DB_LOG *` | `env->env_lg_handle` | 439 | `__txn_dref_fname` |
| P | `mpf` | `MPOOLFILE *` | `db->mpf->mfp` | 491 | `__clear_fe_watermark` |
| P | `mfp` | `MPOOLFILE *` | `db->mpf->mfp` | 545 | `__txn_add_fe_watermark` |
| P | `env` | `ENV *` | `txn->mgrp->env` | 571, 605 | `__txn_flush_fe_files` |

### `src/xa/xa.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 83, 451, 502, 579, 913 | `__xa_get_txn` |
| P | `ip` | `DB_THREAD_INFO *` | `txnp->thread_info` | 197 | `__xa_put_txn` |
| P | `td` | `TXN_DETAIL *` | `txnp->td` | 201 | `__xa_put_txn` |
| W | `env` | `ENV *` | `dbenv->env` | 298 | `__db_xa_open` |
| W | `dbenv` | `DB_ENV *` | `env->env_dbenv` | 643, 654, 720, 731, 835, 846 | `__db_xa_prepare` |

### `src/xa/xa_map.c`

| Class | Local | Type | Source expression | Assignment lines | First function |
|---|---|---|---|---|---|
| P1 | `mgr` | `DB_TXNMGR *` | `env->env_tx_handle` | 58 | `__db_xid_to_txn` |
| P | `region` | `DB_TXNREGION *` | `mgr->reginfo.primary` | 59 | `__db_xid_to_txn` |
| P | `gid` | `uint8_t *` | `(uint8_t *)(xid->data)` | 67 | `__db_xid_to_txn` |

