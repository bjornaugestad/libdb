# Function-like macros and typed replacements

[bjornaugestad/libdb · lts · 9283dc440a5b](https://github.com/bjornaugestad/libdb/tree/9283dc440a5b03092a49210a54c54885d31f6c00)
Revision `9283dc440a5b03092a49210a54c54885d31f6c00` · paths and one-based lines relative to the repository root.

## Findings

The tracked C corpus contains **1,063 function-like definitions**, **893 different names** and **978 file/name pairs**. Under `src/` alone there are **884 definitions**, **801 names** and **804 pairs**. The distinction matters for private names such as `ACQUIRE`, the fallback definitions in `mutex.h` and copies in standalone tests.

There are **18,831 direct lexical sites** in the full corpus, plus **741** calls written in replacement lists and **15** in other directives. Calls in macro bodies are counted once per occurrence. Counts do not estimate dynamic executions. The first small changes worth considering are `ELECTION_MAJORITY`, `IS_WRITELOCK` and `IS_VALID_PAGESIZE`. The largest families include page lvalues and diagnostic macros with very different constraints.

- [Typed candidates](#typed-candidates) gives signatures, use counts and tests.
- [Macros with control flow or special syntax](#macros-with-control-flow-or-special-syntax) includes the recovery migration and the two list families.
- [Counting rules](#counting-rules) explains lexical counts and the separate debug and release checks.
- [Inventory by owner](#inventory-by-owner) gives every definition, purpose and caller count. See also [STRUCTS.md](STRUCTS.md) and the [change sequence](DEPENDENCIES.md#ordered-modernization-plan).

## Typed candidates

The table uses **direct + body** counts across the repository, attributed to the named library definition. The proposed signatures specify internal argument and result types. Use one internal `static inline` in the owning header when the complete type is visible there. Move callers and remove the old spelling in the same small change when possible. Check arguments for side effects, integer promotions, null handling, implicit lvalues, atomic reads and evaluation timing first.

| Macro and definition | Sites | C types to consider | Behavior to retain and check |
|---|---|---|---|
| `ELECTION_MAJORITY` `src/dbinc/rep.h:619` | 2 + 0 | `uint32_t (uint32_t n)` | Integer division by two plus one. Both local counts are uint32_t. Check 0, 1, even, odd and maximum values. Keep the two-site override outside the helper at `src/repmgr/repmgr_elect.c:371-374`. The other site is `src/rep/rep_elect.c:126`. |
| `IS_WRITELOCK` `src/dbinc/lock.h:76` | 12 + 0 | `int (db_lockmode_t mode)` | Match WRITE, WWRITE, IWRITE and IWR exactly. Check each enum value, including read and intent modes, and counting at `src/lock/lock.c:1478` and `src/txn/txn_util.c:234`. |
| `IS_VALID_PAGESIZE` `src/db_int.h:110` | 3 + 0 | `int (uint32_t size)` | Check powers of two from 512 through 65536 inclusive. Test adjacent invalid values and zero. See `src/db/db_vrfy.c:547,559` and `src/fileops/fop_util.c:724`. |
| `POWER_OF_TWO` `src/db_int.h:105` | 3 + 1 | `int (uint32_t value)` | The existing expression accepts zero. Preserve that distinction from the valid-page predicate. Verify widths in `src/db/db_method.c:842`, `src/mp/mp_fopen.c:45` and `src/mutex/mut_method.c:130`. |
| `IS_READY_STATE` `src/dbinc/repmgr.h:398` | 8 + 1 | `int (int state)` | READY and CONGESTED both qualify. Capture one state value under the existing protection. Include the call inside SEND_ONE_CONNECTION at `src/repmgr/repmgr_net.c:322`. |
| `IS_VALID_EID` `src/dbinc/repmgr.h:435` | 31 + 0 | `int (int eid)` | Checks non-negativity only. Preserve the separate membership and array-bound checks. See `src/repmgr/repmgr_method.c:87,896`. |
| `H_NUMPAIRS` `src/dbinc/db_page.h:630` | 3 + 0 | `int (const PAGE *page)` | Preserve NUM_ENT integer promotion and division by two. Check empty and odd counts, including `src/hash/hash_page.c:2205,2368`. |
| `B_DISSET` `src/dbinc/db_page.h:694` | 35 + 1 | `int (int type)` | Returns the matching 0x80 bit. A Boolean result changes the mask. Check 0, 0x80 and mixed bits. |
| `B_TYPE` `src/dbinc/db_page.h:696` | 94 + 3 | `int (int type)` | Clear only B_DELETE with the same promoted type. Keep the assigning B_TSET and B_DSET cases separate. Check the independent CBMC copy. |
| `SEQ_IS_OPEN` `src/dbinc/db_am.h:280` | 1 + 2 | `int (const DB_SEQUENCE *seq)` | Test seq_key.data against NULL. Keep early returns at the two illegal-state checks in `src/dbinc/db_am.h:282-288`. |
| `LOCK_ISSET` `src/dbinc/lock.h:69` | 19 + 5 | `int (const DB_LOCK *lock)` | Only inspect off. Avoid copying an incompletely initialized lock. Convert addressable callers including the release macros at `src/dbinc/db_am.h:174,186`. |
| `IS_INIT_LSN` `src/db_int.h:865` | 4 + 0 | `int (const DB_LSN *lsn)` | Start with the (1,0) sentinel. Check `src/db/db_rec.c:1918` and `src/log/log.c:99`. Keep the file and offset test order. |
| `IS_ZERO_LSN` `src/db_int.h:863` | 128 + 3 | `int (const DB_LSN *lsn)` | Check (0,0), separately from (0,1) for unlogged data and the maximum sentinel. Audit addressability and packed or shared sources. |
| `IS_MAX_LSN` `src/db_int.h:875` | 8 + 0 | `int (const DB_LSN *lsn)` | Both fields equal UINT32_MAX. Try single-field mismatches. |
| `IS_NOT_LOGGED_LSN` `src/db_int.h:883` | 3 + 2 | `int (const DB_LSN *lsn)` | Only (0,1) qualifies. Include indirect log checks. |
| `LOG_COMPARE` `src/db_int.h:890` | 287 + 3 | `int (const DB_LSN *a, const DB_LSN *b)` | Compare file then offset, with exactly −1, 0 and 1. Keep the exported log_compare symbol at `src/log/log_compare.c:19-22`. Its body calls this macro, so redirecting the macro to that public function would recurse. |
| `BH_REFCOUNT` `src/dbinc/mp.h:628` | 27 + 0 | `int (const BH *bh)` | Keep the acquire load in `atomic_read` at `src/dbinc/atomic.h:24-27`. Test refcount transitions under the original locks. |
| `IS_DIRTY` `src/dbinc/mp.h:809` | 16 + 0 | `int (const void *page)` | Pass the page address and derive the BH pointer from it. Preserve PAGE_TO_BH arithmetic and the requirement that **both** BH_DIRTY and BH_EXCLUSIVE match. Check all four combinations. |
| `LOGGING_ON` `src/db_int.h:547` | 42 + 3 | `int (const ENV *env)` | A pure handle test. Only pursue this if it makes the dependency clearer after the owning header is available. Do not add a second accessor layer. |
| `REP_ON` `src/db_int.h:550` | 65 + 9 | `int (const ENV *env)` | Requires the handle and its region. The DB_REP definition must be complete. Keep short-circuiting and check handle lifetime before moving any evaluation. |

**Return codes.** Each `DB_RETOK_*` predicate accepts an `int`. Retain the distinct allowed outcomes per operation in `src/db_int.h:460-484`. `DB_RETOK_DBCDEL` has six direct callers and one forwarding macro. `DB_RETOK_STD` has **347** direct sites, all in Tcl, including `lang/tcl/tcl_db.c:381`. A C-only run misses them. For a trivial single comparison prefer plain C where appropriate. Check zero-use `DB_RETOK_EXISTS` separately.

**LSN assignments.** The four assignment macros at `src/db_int.h:859-884` need a writable destination. Use the address only where the caller really supplies a suitable DB_LSN lvalue. Preserve the individual stores and access protection. Do not combine the predicate migration with log layout, byte-order or synchronization changes.

## Macros with control flow or special syntax

### Recovery

`src/dbinc/db_am.h:134-146` still captures `ret`, `file_dbp` and the `out` label. `REC_FGET` also accepts a caller label. The helpers `rec_read`, `rec_open_cursor` and `rec_close` already exist at lines 323–357. There is no remaining function-like definition of `REC_INTRO`.

| Caller file | REC_FGET | REC_DIRTY | QAM_DIRTY | First occurrence for each nonempty column |
|---|---|---|---|---|
| `src/btree/bt_rec.c` | 11 | 52 | 0 | REC_FGET 202, REC_DIRTY 270 |
| `src/db/crdel_rec.c` | 0 | 2 | 0 | REC_DIRTY 85 |
| `src/db/db_rec.c` | 14 | 70 | 0 | REC_FGET 239, REC_DIRTY 250 |
| `src/hash/hash_rec.c` | 8 | 51 | 0 | REC_FGET 421, REC_DIRTY 259 |
| `src/heap/heap_rec.c` | 3 | 10 | 0 | REC_FGET 82, REC_DIRTY 90 |
| `src/qam/qam_rec.c` | 0 | 10 | 10 | REC_DIRTY 61, QAM_DIRTY 374 |
| Total | 36 | 195 | 10 |  |

1. Migrate a single fetch first. Pass the file, thread, page number and output explicitly. Check the existing prototypes at `src/dbinc_auto/mp_ext.h:27,58`. Keep the difference between the page number value and its address. A missing page goes to that caller’s continuation with the original return state. Other failures use `__db_pgerr` and reach `out`. Compare the three different continuations at `src/btree/bt_rec.c:202-206`.
2. Migrate dirty calls separately. Preserve the null transaction, priority, DB_MPOOL_EDIT and possible page-pointer replacement. On error use the correct page number at the same point in time. A typed helper may return the status. The caller should retain the branch. Do not manufacture a generic pointer-to-pointer cast to erase the distinction between PAGE, metadata and other page types.
3. `QAM_DIRTY` at `src/qam/qam_rec.c:30` probes the queue file through `__qam_dirty`. Keep it separate. `__qam_adjust_first` at lines 36–61 has a real `file_dbp` parameter. Preserve it when auditing aliases.
4. Exercise redo, undo, missing pages, other errors, close failures and the actual first-error behavior. Check `test/db/recd_handlers.c`, `test/db/recd_compact.c`, `test/fuzz/fuzz_recover.c` and the relevant Tcl cases. Only after hidden inputs are gone should a session remove redundant aliases.

### Preserve these contracts

| Group | Reason and next action |
|---|---|
| Page access and bulk buffers | `LSN`, `PGNO`, `NUM_ENT`, `HOFFSET`, `LEVEL` and `TYPE` at `src/dbinc/db_page.h:310-317` can be lvalues. `P_INIT` assigns through them and deliberately leaves the LSN alone at lines 505–519. Separate reads, writes, address-taking and alternate page layouts. Keep the public `DB_MULTIPLE_*` iteration and output semantics. |
| Constant expressions and tokens | `SSZ` and `SSZA` use a type and field token with a 16-bit result at `src/db_int.h:174-178`. `DB_ALIGN` is used in size expressions such as `src/dbinc/db_page.h:741,802`. `DB_GLOBAL` selects a member. `DB_STR` and `DB_STR_A` assemble literals and message identifiers at `src/db_int.h:424-435`. Keep required preprocessor operations. |
| Assertions | The current `DB_ASSERT` stringifies the condition and captures file and line. Diagnostic-off expansion is NOP_STATEMENT. Keep a narrow macro boundary. The returnable callback is **`DB_GLOBAL(gl_j_assert)`** at `src/common/db_err.c:91-101`, set in `src/common/os_method.c:17-19` and used in `test/c/cutest/Runner.c:62,112`. An ENV removal must handle the default error and abort path, declaration at `src/dbinc_auto/common_ext.h:26`, nested wrappers and disabled evaluation. |
| Mutex and thread control | `DB_LO_LOCK` checks before acquisition and records only success, with file and line at `src/dbinc/mutex.h:198-219`. The backend macros are also passed as bare arguments. Keep trylock results, invalid/private handle rules, hybrid/non-hybrid selection, fences, error flow and the pause in TAS_BACKOFF. `ENV_ENTER` can return from its caller at `src/db_int.h:590-608`. |
| Reporting and statistics | `DB_REAL_ERR` and `DB_REAL_MSG` use va_start in variadic callers (`src/dbinc/debug.h:61-104`). Keep setup in the caller, and consider typed va_list code only with independent copies for each consumer. `STAT_*` and test hooks may suppress arguments entirely. Preserve optional compilation, logging and implicit names. |
| Shared state | `MP_GET_BUCKET` at `src/dbinc/mp.h:360`, `BH_SAMPLE_VALID` at line 803 and replication role checks at `src/dbinc/rep.h:623-646` depend on lifetime, ordering or multiple reads. Do not cache a value or remove a fence as part of syntax cleanup. |
| Explicit local inputs | `SITE_FROM_EID` and `EID_FROM_SITE` at `src/dbinc/repmgr.h:433-434` depend on a local `db_rep`. An explicit DB_REP pointer could clarify ownership if the caller preserves site-array validity. Leave the iteration macro and loop exits separate. |

### Pointer and offset queues

| Defining header | Definitions | Names | Direct | In bodies | Debug / release |
|---|---|---|---|---|---|
| `src/dbinc/queue.h` | 64 | 61 | 309 | 124 | 270 / 265 |
| `src/dbinc/shqueue.h` | 52 | 52 | 548 | 106 | 468 / 443 |

Pointer macros require concrete tag or field tokens and often yield lvalues. Offset macros also carry the relative base, signed offset, sentinel and sometimes a type token. Keep the two families separate. `SH_CHAIN_ENTRY`, `SH_LIST_ENTRY` and `SH_TAILQ_ENTRY` are **object-like** and are counted as declaration generators in STRUCTS.md. `R_ADDR` and `R_OFFSET` at `src/dbinc/region.h:298-304` are a third mechanism. They branch on ENV_PRIVATE. Keep representation and arithmetic unchanged.

### Hidden callers and apparent dead code

There are 67 file/name pairs with zero explicit uses in code, replacement lists and directives, including 38 in `src/`. Zero means “investigate”. It does not establish that a public, optional, token-forwarded or externally included macro is removable.

- `REPMGR_HDR1` and `REPMGR_HDR2` have no direct calls under those spellings. Ten object-like aliases at `src/dbinc/repmgr.h:620-637` provide **22 and 21** calls respectively. They expose header-word lvalues. These calls are outside the direct totals.
  - `REPMGR_HDR1` via `APP_MSG_BUFFER_SIZE` 4 (`src/repmgr/repmgr_method.c:1271`), `REP_MSG_CONTROL_SIZE` 3 (`src/repmgr/repmgr_net.c:1413`), `APP_RESP_BUFFER_SIZE` 6 (`src/repmgr/repmgr_method.c:1697`), `RESP_ERROR_CODE` 2 (`src/repmgr/repmgr_msg.c:257`), `REPMGR_OWN_BUF_SIZE` 7 (`src/repmgr/repmgr_method.c:2190`).
  - `REPMGR_HDR2` via `APP_MSG_SEGMENT_COUNT` 5 (`src/repmgr/repmgr_method.c:1272`), `REP_MSG_REC_SIZE` 3 (`src/repmgr/repmgr_net.c:1416`), `APP_RESP_TAG` 3 (`src/repmgr/repmgr_method.c:1696`), `RESP_ERROR_TAG` 3 (`src/repmgr/repmgr_msg.c:259`), `REPMGR_OWN_MSG_TYPE` 7 (`src/repmgr/repmgr_method.c:2189`).

- `DB_SET_TXN_LSNP` has a public definition at `src/db.h:544`. The internal `#undef` and replacement at `src/dbinc/log.h:444-445` govern the call in `src/log/log_put.c:1848`.
- `__lock_alloc()` at `src/lock/lock_alloc.incl:20` is a ctags marker. The actual fragment is included twice at `src/lock/lock.c:846,2205`. `DB_LO_ACQUIRED`, `DB_LO_RELEASED`, `LOCK_CHECK`, `MUTEX_REQUIRED_READ` and `NAMLEN` are local zero-use review targets. Check bare tokens, optional modes, external consumers and tools first.
- `CTRACE` still exists locally at `src/btree/bt_compact.c:1586,1599`. There are three direct calls plus a call from `PTRACE`. The earlier cleanup note does not describe this local definition. The old F_*, LF_*, FLD_* and F2_* flag families are absent from the current function-like inventory. The `f_isset` family is already ordinary inline C.
- `test/cbmc/harness_getlong.c:47-48,93-98` textually includes `src/common/db_getlong.c`. In that harness the included file supplies 8 fprintf, 2 strerror, 2 __os_get_errno, 2 __os_set_errno and 12 DB_STR_A spellings to the local stubs. These are contextual uses. The ledger counts the physical source once under its normal owner and excludes unrelated library calls from local test macros. Some arguments may disappear during expansion.

## Counting rules

Use the same 690 tracked files as STRUCTS.md. The 11 `.in` files are outside this corpus. Among `src/` templates there are separately 143 definitions in `db_int.in`, 35 in `db.in`, two in `db_185.in` and two in `db_cxx.in`. No expansion of template text was used.

1. Strip comments, character and string literals, retain physical lines and join continued directives. A definition needs an immediate opening parenthesis after its identifier. Group repeated definitions by path and name. All definition lines appear below. There are 76 pairs with multiple definitions and 47 spellings with multiple defining paths.
2. Count identifier tokens followed by an opening parenthesis, allowing whitespace and line continuations, including multiple calls on one line and nested arguments. Exclude definition signatures. Keep calls in replacement lists and other directives separate. Include inactive arms in the lexical inventory. No counting of expanded output, bare macro arguments, aliases or comment examples as direct calls.
3. Resolve duplicate names by preprocessing location where available, then local definition and include context. Private .c definitions are file-local for the lexical totals. Exclude same-named libc calls, unrelated methods and procedure declarations. Examples include `mutex_lock`, `random`, `fsync` and the CBMC overrides. Off-profile lexical counts can include disabled or stale code.
4. Cross-check all 269 library translation units (268 from `mk/sources.mk` plus `src/mutex/mut_tas.c` from `Makefile:117-120`) with libclang 18 detailed preprocessing records, GNU17, pthread, `-Isrc -Isrc/dbinc -D_DEFAULT_SOURCE -D_GNU_SOURCE`, and either `-DDEBUG=1 -DDIAGNOSTIC=1` or `-DNDEBUG`. Match invocation and definition locations and deduplicate header/fragment sites by file, line and column. The two mode columns count matched direct sites only. A disabled assertion can still have a macro expansion to a no-op, and its nested arguments may have no expansion. No builds, runtime tests or inactive-mode validation are implied.

A raw independent check of definition lines returns 1,063 on this revision.

```sh
git grep -hE '^[[:space:]]*#[[:space:]]*define[[:space:]]+[A-Za-z_][A-Za-z_0-9]*\(' -- '*.c' '*.h' '*.incl' | wc -l
git grep -n -w 'REC_FGET' -- '*.c' '*.h' '*.incl'
```

| Definition scope | Definitions | Pairs | Names | Direct | Body | Directive | Debug | Release | Zero |
|---|---|---|---|---|---|---|---|---|---|
| All files | 1063 | 978 | 893 | 18831 | 741 | 15 | 14945 | 14640 | 67 |
| All src | 884 | 804 | 801 | 16546 | 708 | 0 | 14945 | 14640 | 38 |
| headers | 736 | 661 | 660 | 15510 | 669 | 0 | 13934 | 13634 | 35 |
| library | 144 | 139 | 137 | 1030 | 39 | 0 | 1011 | 1006 | 2 |
| incl | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 1 |
| other src | 3 | 3 | 3 | 6 | 0 | 0 | 0 | 0 | 0 |
| test | 136 | 131 | 99 | 2136 | 18 | 15 | 0 | 0 | 20 |
| examples | 25 | 25 | 10 | 67 | 0 | 0 | 0 | 0 | 1 |
| util | 6 | 6 | 6 | 61 | 15 | 0 | 0 | 0 | 0 |
| lang | 3 | 3 | 3 | 14 | 0 | 0 | 0 | 0 | 0 |
| rfc | 1 | 1 | 1 | 7 | 0 | 0 | 0 | 0 | 0 |
| tools | 8 | 8 | 8 | 0 | 0 | 0 | 0 | 0 | 8 |

## Inventory by owner

Ownership means the subsystem maintaining the definition. Tcl includes the binding header under `src/dbinc`. The public header and the shared internal header have their own groups. Each detail excerpt gives the defining file, every line defining that name and the first direct use (or the first body/directive use if there are no direct calls). The ledger is organized by purpose within each file, with the most-used entries first.

- **L/H/O/X** splits direct calls into library .c and .incl, src headers, other src .c, and everything outside src. L includes 20 calls in the twice-included fragment, counted once. **Direct** is their sum.
- **B/P** counts calls in other macro bodies and in other preprocessor directives. **D/R** counts distinct matched library preprocessing sites in debug and release. Never add D/R to the lexical totals.
- **Zero** means zero in Direct, B and P together. A dash means no explicit use found. Use a whole-token search on the name before drawing conclusions.

| Owner | Definitions | Pairs | Direct | B / P | D / R | Zero |
|---|---|---|---|---|---|---|
| Access methods | 54 | 50 | 923 | 12 / 0 | 920 / 918 | 0 |
| B-tree | 44 | 41 | 280 | 17 / 0 | 277 / 274 | 0 |
| Byte order | 24 | 24 | 459 | 33 / 0 | 421 / 420 | 0 |
| C++ compatibility | 4 | 4 | 7 | 0 / 0 | 0 / 0 | 3 |
| Common internals | 125 | 108 | 5022 | 102 / 0 | 4407 / 4339 | 2 |
| Crypto | 15 | 15 | 124 | 18 / 0 | 108 / 108 | 1 |
| Diagnostics | 21 | 12 | 814 | 18 / 0 | 778 / 758 | 0 |
| Environment | 17 | 16 | 193 | 2 / 0 | 193 / 193 | 0 |
| Examples | 25 | 25 | 67 | 0 / 0 | 0 / 0 | 1 |
| File operations | 6 | 5 | 30 | 0 / 0 | 30 / 30 | 0 |
| Hash | 10 | 10 | 69 | 1 / 0 | 69 / 69 | 0 |
| Heap | 3 | 3 | 35 | 1 / 0 | 35 / 35 | 0 |
| Locking | 66 | 64 | 447 | 33 / 0 | 443 / 439 | 3 |
| Logging | 42 | 35 | 536 | 5 / 0 | 535 / 531 | 0 |
| Memory pool | 35 | 31 | 226 | 13 / 0 | 222 / 176 | 0 |
| Mutexes | 59 | 35 | 713 | 63 / 0 | 679 / 669 | 1 |
| OS services | 6 | 6 | 34 | 0 / 0 | 30 / 30 | 1 |
| Offset lists | 52 | 52 | 548 | 106 / 0 | 468 / 443 | 2 |
| Page layout | 76 | 76 | 3089 | 101 / 0 | 3045 / 2987 | 0 |
| Pointer lists | 64 | 61 | 309 | 124 / 0 | 270 / 265 | 21 |
| Public C API | 35 | 35 | 491 | 4 / 0 | 388 / 376 | 1 |
| Queue access method | 20 | 20 | 151 | 9 / 0 | 151 / 151 | 0 |
| RFC experiments | 1 | 1 | 7 | 0 / 0 | 0 / 0 | 0 |
| Regions | 6 | 6 | 329 | 16 / 0 | 324 / 320 | 0 |
| Replication | 51 | 47 | 751 | 26 / 0 | 741 / 723 | 0 |
| Replication manager | 22 | 22 | 332 | 1 / 0 | 327 / 302 | 2 |
| Sequences | 3 | 3 | 6 | 2 / 0 | 6 / 6 | 0 |
| Tcl | 19 | 19 | 564 | 1 / 0 | 0 / 0 | 1 |
| Tests and benchmarks | 136 | 131 | 2136 | 18 / 15 | 0 / 0 | 20 |
| Tooling | 8 | 8 | 0 | 0 / 0 | 0 / 0 | 8 |
| Transactions | 8 | 7 | 78 | 0 / 0 | 78 / 78 | 0 |
| Utilities | 6 | 6 | 61 | 15 / 0 | 0 / 0 | 0 |

### Access methods

#### `src/db/db_cam.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Cursor lock flags | `CDB_LOCKING_DONE` | 51 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/db_cam.c:427` |
| Cursor lock flags | `CDB_LOCKING_INIT` | 35 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/db_cam.c:388` |
| Cursor lock flags | `SET_READ_LOCKING_FLAGS` | 56 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db_cam.c:743` |

#### `src/db/db_dispatch.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Transaction generation | `FIND_GENERATION` 435 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db_dispatch.c:464` |

#### `src/db/db_join.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Join ordering | `SORTED_SET` | 31 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_join.c:498` |

#### `src/db/db_pr.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Page output | `PR_ENTRY` | 542 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_pr.c:691` |

#### `src/db/db_sort_multiple.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Bulk sort | `DB_SORT_SWAP` | 45 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/db/db_sort_multiple.c:131` |
| Bulk sort | `DB_SORT_COMPARE` | 73 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/db/db_sort_multiple.c:130` |
| Bulk sort | `DB_SORT_LOAD_DBT` | 63 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/db/db_sort_multiple.c:125` |

#### `src/db/db_upg_opd.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Upgrade page I/O | `PUT_PAGE` | 26 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/db_upg_opd.c:80` |
| Upgrade page I/O | `GET_PAGE` | 19 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_upg_opd.c:71` |

#### `src/db/db_vrfy.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Page verification | `INP_OFFSET` | 2042 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db_vrfy.c:2084` |

#### `src/db/partition.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Partition cursors | `GET_PART_CURSOR` | 44 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/partition.c:930` |

#### `src/dbinc/db_am.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Auto-commit | `IS_DB_AUTO_COMMIT` | 93 | 14 | 14/0/0/0 | 0/0 | 14/14 | `src/btree/bt_compact.c:454` |
| Auto-commit | `STRIP_AUTO_COMMIT` | 101 | 10 | 10/0/0/0 | 0/0 | 10/10 | `src/db/db_iface.c:77` |
| Auto-commit | `IS_ENV_AUTO_COMMIT` | 84 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_iface.c:1215` |
| Cursor partitioning | `CQ_LOCK` | 52 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/btree/bt_curadj.c:291` |
| Cursor partitioning | `CQ_UNLOCK` | 53 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/btree/bt_curadj.c:288` |
| Cursor partitioning | `DB_CURSOR_PART` | 50 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/btree/bt_curadj.c:287` |
| Cursor partitioning | `DB_CURSOR_PART_HASH` | 45 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db_am.c:69` |
| Cursor partitioning | `DB_CURSOR_PART_PICK` | 48 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db_am.c:107` |
| DB properties and key handling | `DB_IS_COMPRESSED` | 205 | 24 | 24/0/0/0 | 0/0 | 24/23 | `src/btree/bt_method.c:377` |
| DB properties and key handling | `DB_IS_PRIMARY` | 191 | 11 | 11/0/0/0 | 0/0 | 11/10 | `src/btree/bt_put.c:491` |
| DB properties and key handling | `SWAP_IF_NEEDED` | 240 | 11 | 11/0/0/0 | 0/0 | 11/11 | `src/db/db_am.c:965` |
| DB properties and key handling | `DB_IS_READONLY` | 197 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/db/db_iface.c:400` |
| DB properties and key handling | `DB_RETURNS_A_KEY` | 225 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_cam.c:768` |
| DB properties and key handling | `DB_RETURNS_A_KEY_HASH` | 221, 223 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/db_am.h:228` B |
| Lock release | `__LPUT` | 172 | 80 | 80/0/0/0 | 2/0 | 80/80 | `src/btree/bt_compact.c:566` |
| Lock release | `__TLPUT` | 186 | 73 | 73/0/0/0 | 3/0 | 73/73 | `src/btree/bt_compact.c:1486` |
| Lock release | `__ENV_LPUT` | 174 | 18 | 18/0/0/0 | 1/0 | 18/18 | `src/fileops/fop_util.c:109` |
| Recovery and opcodes | `REC_DIRTY` | 142 | 195 | 195/0/0/0 | 0/0 | 195/195 | `src/btree/bt_rec.c:270` |
| Recovery and opcodes | `REC_PRINT` | 152, 154 | 74 | 74/0/0/0 | 0/0 | 73/73 | `src/btree/bt_rec.c:154` |
| Recovery and opcodes | `REC_FGET` | 134 | 36 | 36/0/0/0 | 0/0 | 36/36 | `src/btree/bt_rec.c:202` |
| Recovery and opcodes | `OP_SET` | 117 | 19 | 19/0/0/0 | 0/0 | 19/19 | `src/btree/bt_split.c:266` |
| Recovery and opcodes | `OP_MODE_GET` | 118 | 11 | 11/0/0/0 | 0/0 | 11/11 | `src/btree/bt_rec.c:170` |
| Recovery and opcodes | `OP_PAGE_GET` | 119 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db_conv.c:746` |
| Search and traversal | `DB_BINARY_SEARCH_FOR` | 265 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/btree/bt_cursor.c:1405` |
| Search and traversal | `DB_BINARY_SEARCH_INCR` | 268 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/btree/bt_cursor.c:1407` |
| Search and traversal | `DB_BINARY_SEARCH_SHIFT_BASE` | 271 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/btree/bt_cursor.c:1414` |
| Search and traversal | `FIND_FIRST_DB_MATCH` | 252 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db.c:1262` |
| Sequence guards | `SEQ_ILLEGAL_BEFORE_OPEN` | 286 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/sequence/seq_stat.c:37` |
| Sequence guards | `SEQ_ILLEGAL_AFTER_OPEN` | 282 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/sequence/sequence.c:144` |
| Sequence guards | `SEQ_IS_OPEN` | 280 | 1 | 1/0/0/0 | 2/0 | 1/1 | `src/sequence/sequence.c:377` |

#### `src/dbinc/db_dispatch.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Transaction lookup | `DB_TXNLIST_MASK` | 51 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db_dispatch.c:461` |

#### `src/dbinc/db_verify.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Page validation | `EPRINT` | 25 | 168 | 168/0/0/0 | 2/0 | 167/167 | `src/btree/bt_verify.c:60` |
| Page validation | `IS_VALID_PGNO` | 45 | 21 | 21/0/0/0 | 0/0 | 21/21 | `src/btree/bt_verify.c:77` |
| Page validation | `ZEROPG_ERR_PRINT` | 32 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_verify.c:1567` |

#### `src/dbinc/partition.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Partition state | `DB_IS_PARTITIONED` | 43, 49 | 13 | 13/0/0/0 | 1/0 | 12/12 | `src/btree/bt_stat.c:219` |
| Partition state | `DBC_PART_REFRESH` | 46, 48 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db_am.c:413` |
| Partition state | `IS_PARTITION_DB_FILE` | 41 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db_backup.c:353` |

### B-tree

#### `src/btree/bt_compact.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Compact tracing | `PTRACE` | 1592, 1600 | 10 | 10/0/0/0 | 0/0 | 10/10 | `src/btree/bt_compact.c:1665` |
| Compact tracing | `CTRACE` | 1586, 1599 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/btree/bt_compact.c:1808` |

#### `src/btree/bt_compress.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Compression buffers | `CMP_FREE_DBT` | 71 | 16 | 16/0/0/0 | 0/0 | 16/16 | `src/btree/bt_compress.c:1017` |
| Compression buffers | `CMP_INIT_DBT` | 60 | 16 | 16/0/0/0 | 0/0 | 16/16 | `src/btree/bt_compress.c:838` |
| Compression buffers | `CMP_IGET_RETRY` | 47 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/btree/bt_compress.c:674` |
| Compression buffers | `CMP_RESIZE_DBT` | 77 | 6 | 6/0/0/0 | 2/0 | 6/6 | `src/btree/bt_compress.c:92` |
| Compression buffers | `CMP_UNMARSHAL_DATA` | 266 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/btree/bt_compress.c:282` |
| Compression buffers | `CMP_STORE` | 803 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/btree/bt_compress.c:917` |

#### `src/btree/bt_cursor.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Cursor locking and state | `IS_CUR_DELETED` | 135 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/btree/bt_cursor.c:212` |
| Cursor locking and state | `DISCARD_CUR` | 97 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/btree/btursor.c:892` |
| Cursor locking and state | `IS_DELETED` | 132 | 6 | 6/0/0/0 | 1/0 | 6/6 | `src/btree/bt_cursor.c:398` |
| Cursor locking and state | `IS_DUPLICATE` | 148 | 6 | 6/0/0/0 | 1/0 | 6/6 | `src/btree/bt_cursor.c:1528` |
| Cursor locking and state | `ACQUIRE_CUR` | 51 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/btree/bt_cursor.c:186` |
| Cursor locking and state | `IS_CUR_DUPLICATE` | 152 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/btree/bt_cursor.c:1776` |
| Cursor locking and state | `ACQUIRE_WRITE_LOCK` | 70 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_cursor.c:2167` |
| Cursor locking and state | `ACQUIRE` | 35 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/btree/bt_cursor.c:56` B |

#### `src/btree/bt_rec.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Recovery page type | `IS_BTREE_PAGE` | 135 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/btree/bt_rec.c:902` |

#### `src/btree/bt_recno.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Recno cursor adjustment | `CD_ISSET` | 52 | 11 | 11/0/0/0 | 7/0 | 11/9 | `src/btree/bt_recno.c:204` |
| Recno cursor adjustment | `CURADJ_LOG` | 78 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/btree/bt_recno.c:257` |
| Recno cursor adjustment | `CD_CLR` | 45 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/btree/bt_recno.c:375` |
| Recno cursor adjustment | `STACK_TO_CURSOR` | 84 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/btree/bt_recno.c:218` |
| Recno cursor adjustment | `C_EQUAL` | 71 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_recno.c:774` |
| Recno cursor adjustment | `CD_SET` | 40 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/btree/bt_recno.c:760` |
| Recno cursor adjustment | `C_LESSTHAN` | 61 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/btree/bt_recno.c:799` |

#### `src/btree/bt_search.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Search item access | `OPT_BI` | 190 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_search.c:215` |

#### `src/dbinc/btree.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Cursor stack | `BT_STK_CLR` | 180 | 11 | 11/0/0/0 | 0/0 | 11/11 | `src/btree/bt_compact.c:1752` |
| Cursor stack | `BT_STK_ENTER` | 187 | 10 | 10/0/0/0 | 1/0 | 10/10 | `src/btree/bt_compact.c:2239` |
| Cursor stack | `BT_STK_PUSH` | 198 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/btree/bt_compact.c:1896` |
| Cursor stack | `BT_STK_POP` | 221 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/btree/bt_cursor.c:2442` |
| Cursor stack | `BT_STK_NUM` | 204 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/btree/bt_search.c:1044` |
| Cursor stack | `BT_STK_NUMPUSH` | 215 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/btree/bt_search.c:1157` |
| Lock and root operations | `TRY_LOCK` | 235 | 11 | 11/0/0/0 | 0/0 | 11/11 | `src/btree/bt_compact.c:385` |
| Lock and root operations | `BAM_GET_ROOT` | 423 | 9 | 9/0/0/0 | 0/0 | 9/9 | `src/btree/bt_compact.c:480` |
| Lock and root operations | `TRY_LOCK2` | 244, 270 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/btree/bt_compact.c:1942` |
| Page predicates and sizing | `BAM_ROOT_PGNO` | 469 | 33 | 33/0/0/0 | 0/0 | 33/32 | `src/btree/bt_compact.c:513` |
| Page predicates and sizing | `ISINTERNAL` | 81 | 25 | 25/0/0/0 | 0/0 | 25/25 | `src/btree/bt_rec.c:254` |
| Page predicates and sizing | `B_MINKEY_TO_OVFLSIZE` | 394 | 8 | 5/0/0/3 | 0/0 | 5/5 | `src/btree/bt_cursor.c:2596` |
| Page predicates and sizing | `BAM_RSNAP_PAGE` | 67 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_search.c:427` |
| Page predicates and sizing | `ISLEAF` | 82 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_split.c:143` |
| Page predicates and sizing | `B_MAXSIZEONPAGE` | 403 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/btree/bt_split.c:132` |
| Page predicates and sizing | `B_MAX` | 402 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/btree.h:403` B |

### Byte order

#### `src/dbinc/db_swap.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Log encoding | `LOGCOPY_32` | 249 | 49 | 48/0/0/1 | 8/0 | 48/47 | `src/db/db_dispatch.c:80` |
| Log encoding | `LOG_SWAPPED` | 247 | 21 | 21/0/0/0 | 2/0 | 21/21 | `src/log/log.c:636` |
| Log encoding | `LOGCOPY_TOLSN` | 265 | 9 | 7/0/0/2 | 0/0 | 7/7 | `src/db/db_dispatch.c:116` |
| Log encoding | `LOGCOPY_FROMLSN` | 271 | 7 | 2/0/0/5 | 0/0 | 2/2 | `src/log/log_put.c:1891` |
| Log encoding | `LOGCOPY_16` | 257 | 0 | 0/0/0/0 | 4/0 | 0/0 | `src/lock/lock_list.c:63` B |
| Network byte order | `DB_HTONL_COPYOUT` | 215 | 96 | 96/0/0/0 | 0/0 | 96/96 | `src/rep/rep_automsg.c:19` |
| Network byte order | `DB_NTOHL_COPYIN` | 185 | 96 | 96/0/0/0 | 0/0 | 96/96 | `src/rep/rep_automsg.c:39` |
| Network byte order | `DB_HTONS_COPYOUT` | 230 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/repmgr/repmgr_automsg.c:10` |
| Network byte order | `DB_NTOHS_COPYIN` | 201 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/repmgr/repmgr_automsg.c:21` |
| Network byte order | `DB_NTOHL_SWAP` | 178 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/db/db.c:211` |
| Network byte order | `DB_HTONL_SWAP` | 172 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db.c:325` |
| Swap and copy | `M_32_SWAP` | 122 | 58 | 52/0/0/6 | 2/0 | 52/52 | `src/btree/bt_open.c:111` |
| Swap and copy | `SWAP32` | 154 | 45 | 44/0/0/1 | 0/0 | 44/44 | `src/btree/bt_conv.c:63` |
| Swap and copy | `M_16_SWAP` | 151 | 22 | 18/0/0/4 | 0/0 | 18/18 | `src/db/db_conv.c:468` |
| Swap and copy | `P_32_SWAP` | 115 | 8 | 6/0/0/2 | 5/0 | 6/6 | `src/db/db_conv.c:144` |
| Swap and copy | `SWAP16` | 160 | 5 | 4/0/0/1 | 0/0 | 4/4 | `src/db/db_conv.c:505` |
| Swap and copy | `M_64_SWAP` | 51 | 4 | 0/0/0/4 | 3/0 | 0/0 | `test/cbmc/harness_swap.c:81` |
| Swap and copy | `P_16_SWAP` | 144 | 4 | 2/0/0/2 | 2/0 | 2/2 | `src/db/db_conv.c:500` |
| Swap and copy | `P_64_SWAP` | 77 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/cbmc/harness_swap.c:62` |
| Swap and copy | `P_16_COPYSWAP` | 138 | 3 | 1/0/0/2 | 2/0 | 1/1 | `src/db/db_conv.c:693` |
| Swap and copy | `P_32_COPYSWAP` | 107 | 3 | 1/0/0/2 | 2/0 | 1/1 | `src/db/db_conv.c:692` |
| Swap and copy | `P_16_COPY` | 132 | 2 | 1/0/0/1 | 1/0 | 1/1 | `src/btree/bt_put.c:984` |
| Swap and copy | `P_32_COPY` | 99 | 1 | 0/0/0/1 | 1/0 | 0/0 | `test/cbmc/harness_swap.c:109` |
| Swap and copy | `P_64_COPY` | 65 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/db_swap.h:80` B |

### C++ compatibility

#### `src/dbinc/cxx_int.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| C++ wrappers | `WRAPPED_CLASS` | 28 | 7 | 0/7/0/0 | 0/0 | 0/0 | `src/dbinc/cxx_int.h:47` |
| C++ wrappers | `DB_ERROR` | 69 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| C++ wrappers | `DB_ERROR_DBT` | 71 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| C++ wrappers | `DB_OVERFLOWED_DBT` | 74 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

### Common internals

#### `src/common/db_shash.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Hash sizing | `HASH_SIZE` | 36 | 38 | 38/0/0/0 | 0/0 | 38/38 | `src/common/db_shash.c:41` |

#### `src/db_int.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Cursor and return storage | `FREE_IF_NEEDED` | 799 | 15 | 15/0/0/0 | 0/0 | 15/15 | `src/db/db_am.c:547` |
| Cursor and return storage | `IS_INITIALIZED` | 789, 795 | 8 | 8/0/0/0 | 0/0 | 8/7 | `src/db/db_iface.c:2109` |
| Cursor and return storage | `SET_RET_MEM` | 809 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/db/db_am.c:504` |
| Cursor and return storage | `COMPACT_TRUNCATE` | 832 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/btree/bt_compact.c:810` |
| Cursor and return storage | `COPY_RET_MEM` | 817 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/btree/bt_compress.c:2032` |
| Cursor and retu | `RESET_RET_MEM` | 825 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db_am.c:257` |
| DBT initialization | `DB_INIT_DBT` | 447 | 89 | 87/0/0/2 | 0/0 | 87/87 | `src/btree/bt_compress.c:2644` |
| DBT initialization | `DB_SET_DBT` | 443 | 30 | 30/0/0/0 | 2/0 | 30/30 | `src/btree/bt_split.c:581` |
| Environment entry and checks | `ENV_LEAVE` | 617, 626 | 168 | 165/0/0/3 | 2/0 | 165/165 | `src/db/db_backup.c:40` |
| Environment entry and checks | `ENV_ENTER` | 601 | 162 | 159/0/0/3 | 3/0 | 159/159 | `src/db/db_backup.c:38` |
| Environment entry and checks | `ENV_NOT_CONFIGURED` | 586 | 58 | 58/0/0/0 | 0/0 | 58/58 | `src/env/env_method.c:417` |
| Environment entry and checks | `ENV_REQUIRES_CONFIG` | 578 | 38 | 38/0/0/0 | 1/0 | 38/38 | `src/db/db_method.c:731` |
| Environment entry and checks | `ENV_ILLEGAL_AFTER_OPEN` | 569 | 32 | 32/0/0/0 | 0/0 | 32/32 | `src/env/env_method.c:471` |
| Environment entry and checks | `ENV_GET_THREAD_INFO` | 614 | 21 | 21/0/0/0 | 0/0 | 20/20 | `src/btree/bt_recno.c:1025` |
| Environment entry and checks | `ENV_ILLEGAL_BEFORE_OPEN` | 573 | 10 | 10/0/0/0 | 0/0 | 10/10 | `src/db/db_cds.c:196` |
| Environment entry and checks | `ENV_REQUIRES_CONFIG_XX` | 582 | 10 | 10/0/0/0 | 0/0 | 10/10 | `src/rep/rep_elect.c:52` |
| Environment entry and checks | `CHECK_MTX_THREAD` | 637, 644, 648 | 5 | 4/0/1/0 | 0/0 | 2/2 | `src/mutex/mut_pthread.c:260` |
| Environment entry and checks | `ENV_ENTER_RET` | 590 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/xa/xa.c:84` |
| Environment entry and checks | `FAILCHK_THREAD` | 609 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/env/env_failchk.c:47` |
| Environment entry and checks | `CHECK_THREAD` | 632, 647 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/db_int.h:641` B |
| Events and DB checks | `DB_ILLEGAL_METHOD` | 749 | 39 | 39/0/0/0 | 0/0 | 39/39 | `src/btree/bt_method.c:24` |
| Events and DB checks | `DB_ILLEGAL_AFTER_OPEN` | 739 | 27 | 27/0/0/0 | 0/0 | 27/27 | `src/btree/bt_method.c:23` |
| Events and DB checks | `DB_EVENT` | 716 | 21 | 21/0/0/0 | 0/0 | 21/21 | `src/common/db_err.c:123` |
| Events and DB checks | `DB_ILLEGAL_BEFORE_OPEN` | 742 | 20 | 20/0/0/0 | 0/0 | 20/20 | `src/db/db_iface.c:259` |
| Events and DB checks | `DB_IS_THREADED` | 735 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/db/db_am.c:172` |
| Events and DB checks | `DB_ILLEGAL_IN_ENV` | 746 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/db_method.c:479` |
| LSN values | `LOG_COMPARE` | 890 | 287 | 286/0/0/1 | 3/0 | 286/277 | `src/btree/bt_cursor.c:1373` |
| LSN values | `IS_ZERO_LSN` | 863 | 128 | 126/0/0/2 | 3/0 | 126/119 | `src/db/db_conv.c:121` |
| LSN values | `ZERO_LSN` | 859 | 104 | 99/0/0/5 | 1/0 | 97/97 | `src/btree/bt_split.c:262` |
| LSN values | `LSN_NOT_LOGGED` | 879 | 92 | 92/0/0/0 | 0/0 | 92/92 | `src/btree/bt_compact.c:649` |
| LSN values | `IS_MAX_LSN` | 875 | 8 | 8/0/0/0 | 0/0 | 8/6 | `src/lock/lock.c:167` |
| LSN values | `INIT_LSN` | 866 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/log/log.c:213` |
| LSN values | `MAX_LSN` | 871 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/mp/mp_alloc.c:167` |
| LSN values | `IS_INIT_LSN` | 865 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/db_rec.c:1918` |
| LSN values | `IS_NOT_LOGGED_LSN` | 883 | 3 | 3/0/0/0 | 2/0 | 3/2 | `src/db/db_open.c:462` |
| Lock checks | `LOCK_CHECK_ON` | 695, 704 | 16 | 16/0/0/0 | 0/0 | 16/16 | `src/btree/bt_compact.c:2452` |
| Lock checks | `LOCK_CHECK_OFF` | 692, 703 | 15 | 15/0/0/0 | 0/0 | 15/15 | `src/btree/bt_compact.c:2401` |
| Lock checks | `LOCK_CHECK` | 698, 705 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Logging predicates | `DBC_LOGGING` | 994, 996 | 91 | 91/0/0/0 | 2/0 | 87/87 | `src/btree/bt_compact.c:644` |
| L6/0/0/0 | 0/0 | 16/15 | `src/btree/bt_open.c:571` |
| Messages and translation | `DB_STR` | 431 | 604 | 551/0/10/43 | 0/0 | 533/525 | `src/btree/bt_compact.c:403` |
| Messages and translation | `DB_STR_A` | 433 | 601 | 535/0/0/66 | 8/0 | 528/513 | `src/btree/bt_compact.c:1090` |
| Messages and translation | `DB_STR_P` | 435 | 25 | 23/0/0/2 | 0/0 | 21/21 | `src/btree/bt_verify.c:1567` |
| Messages and translation | `DB_MSGID` | 429 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/db_int.h:431` B |
| Messages and translation | `DB_STR_C` | 424, 426 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/db_int.h:431` B |
| Messages and translation | `_` | 418, 420 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/db_int.h:426` B |
| Return codes | `DB_RETOK_STD` | 460 | 347 | 0/0/0/347 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:75` |
| Return codes | `DB_RETOK_DBGET` | 468 | 16 | 0/0/0/16 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:1897` |
| Return codes | `DB_RETOK_DBPUT` | 469 | 11 | 1/0/0/10 | 0/0 | 1/1 | `src/db/db_am.c:610` |
| Return codes | `DB_RETOK_DBCGET` | 463 | 8 | 0/0/0/8 | 2/0 | 0/0 | `lang/tcl/tcl_db.c:2188` |
| Return codes | `DB_RETOK_DBCPUT` | 465 | 7 | 2/0/0/5 | 0/0 | 2/2 | `src/btree/bt_recno.c:165` |
| Return codes | `DB_RETOK_DBCDEL` | 461 | 6 | 3/0/0/3 | 1/0 | 3/3 | `src/btree/bt_recno.c:311` |
| Return codes | `DB_RETOK_DBDEL` | 467 | 3 | 1/0/0/2 | 0/0 | 1/1 | `src/db/db_am.c:791` |
| Return codes | `DB_RETOK_REPPMSG` | 473 | 3 | 0/0/0/3 | 0/0 | 0/0 | `lang/tcl/tcl_rep.c:739` |
| Return codes | `DB_RETOK_LGGET` | 471 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_log.c:619` |
| Return codes | `DB_RETOK_MPGET` | 472 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_mp.c:734` |
| Return codes | `DB_RETOK_REPMGR_LOCALSITE` | 480 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_rep.c:262` |
| Return codes | `DB_RETOK_REPMGR_START` | 481 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_rep.c:1337` |
| Return codes | `DB_RETOK_TXNAPPLIED` | 482 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_rep.c:1578` |
| Return codes | `DB_RETOK_EXISTS` | 470 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Sizes, casts and alignment | `SSZ` | 175 | 538 | 537/0/0/1 | 3/0 | 535/535 | `src/btree/btree_auto.c:11` |
| Sizes, casts and alignment | `DB_ALIGN` | 124 | 63 | 52/0/0/11 | 10/0 | 52/49 | `src/btree/bt_cursor.c:448` |
| Sizes, casts and alignment | `SSZA` | 178 | 41 | 41/0/0/0 | 12/0 | 41/41 | `src/btree/bt_compact.c:1076` |
| Sizes, casts and alignment | `P_TO_ULONG` | 144 | 19 | 19/0/0/0 | 1/0 | 19/19 | `src/db/db_pr.c:161` |
| Sizes, casts and alignment | `ALIGNP_INC` | 129 | 14 | 14/0/0/0 | 1/0 | 14/14 | `src/env/env_alloc.c:569` |
| Sizes, casts and alignment | `POWER_OF_TWO` | 105 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/db/db_method.c:842` |
| Sizes, casts and alignment | `IS_VALID_PAGESIZE` | 110 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_vrfy.c:547` |
| Sizes, casts and alignment | `ROFF_TO_P` | 159 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/mutex/mut_stat.c:146` |
| Sizes, casts and alignment | `P_TO_UINT16` | 155 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/heap/heap.c:2499` |
| Sizes, casts and alignment | `P_TO_UINT32` | 154 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/os/os_uid.c:34` |
| Sizes, casts and alignment | `P_TO_ROFF` | 156 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/region.h:303` B |
| Statistics and output | `STAT_ULONG` | 396 | 134 | 134/0/0/0 | 0/0 | 134/134 | `src/btree/bt_stat.c:403` |
| Statistics and output | `STAT` | 317, 341 | 55 | 55/0/0/0 | 5/0 | 54/54 | `src/dbreg/dbreg.c:233` |
| Statistics and output | `STAT_LONG` | 387 | 50 | 50/0/0/0 | 0/0 | 50/50 | `src/dbreg/dbreg_stat.c:45` |
| Statistics and output | `STAT_ISSET` | 386 | 46 | 46/0/0/0 | 0/0 | 46/46 | `src/db/db_stati.c:283` |
| Statistics and output | `DB_MSGBUF_FLUSH` | 367 | 42 | 42/0/0/0 | 1/0 | 42/41 | `src/db/db_backup.c:392` |
| Statistics and output | `STAT_INC` | 322, 343 | 31 | 29/2/0/0 | 0/0 | 25/25 | `src/lock/lock.c:1696` |
| Statistics and output | `DB_MSGBUF_INIT` | 362 | 23 | 23/0/0/0 | 2/0 | 23/22 | `src/db/db_backup.c:369` |
| Statistics and output | `STAT_INC_VERB` | 324, 344 | 18 | 18/0/0/0 | 0/0 | 18/18 | `src/env/env_alloc.c:316` |
| Statistics and output | `DB_PCT` /0/0/0 | 0/0 | 16/16 | `src/lock/lock_stat.c:267` |
| Statistics and output | `STAT_STRING` | 391 | 15 | 15/0/0/0 | 0/0 | 15/15 | `src/db/db_stati.c:288` |
| Statistics and output | `STAT_LSN` | 388 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/log/log_stat.c:230` |
| Statistics and output | `STAT_POINTER` | 389 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/db/db_stati.c:401` |
| Statistics and output | `DB_PCT_PG` | 307 | 9 | 9/0/0/0 | 0/0 | 9/9 | `src/btree/bt_stat.c:267` |
| Statistics and output | `STAT_HEX` | 385 | 9 | 9/0/0/0 | 0/0 | 9/9 | `src/db/db_stati.c:294` |
| Statistics and output | `STAT_FMT` | 377 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/env/env_stat.c:295` |
| Statistics and output | `STAT_SET` | 336, 346 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/mp/mp_alloc.c:137` |
| Statistics and output | `STAT_DEC` | 330, 345 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/txn/txn.c:1868` |
| Statistics and output | `STAT_ADJUST` | 318, 342 | 2 | 2/0/0/0 | 2/0 | 2/2 | `src/mp/mp_alloc.c:139` |
| Subsystem predicates | `REP_ON` | 550 | 65 | 64/0/0/1 | 9/0 | 64/58 | `src/db/db_method.c:164` |
| Subsystem predicates | `LOCKING_ON` | 546 | 58 | 57/0/0/1 | 2/0 | 57/56 | `src/db/db.c:1028` |
| Subsystem predicates | `CRYPTO_ON` | 545 | 44 | 43/0/0/1 | 1/0 | 43/41 | `src/crypto/crypto.c:38` |
| Subsystem predicates | `LOGGING_ON` | 547 | 42 | 41/0/0/1 | 3/0 | 41/38 | `src/btree/bt_cursor.c:2427` |
| Subsystem predicates | `TXN_ON` | 552 | 38 | 33/0/0/5 | 0/0 | 33/33 | `src/common/db_err.c:574` |
| Subsystem predicates | `CDB_LOCKING` | 544 | 31 | 30/0/0/1 | 1/0 | 29/29 | `src/btree/bt_cursor.c:1068` |
| Subsystem predicates | `STD_LOCKING` | 559 | 26 | 26/0/0/0 | 5/0 | 26/26 | `src/btree/bt_cursor.c:882` |
| Subsystem predicates | `MUTEX_ON` | 549 | 26 | 22/2/2/0 | 2/0 | 20/19 | `src/env/env_open.c:828` |
| Subsystem predicates | `MPOOL_ON` | 548 | 22 | 21/0/0/1 | 0/0 | 21/21 | `src/db/db_iface.c:1362` |
| Subsystem predicates | `IS_RECOVERING` | 566 | 16 | 16/0/0/0 | 1/0 | 16/12 | `src/btree/bt_open.c:329` |
| Subsystem predicates | `ALIVE_ON` | 543 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/env/env_failchk.c:38` |
| Transaction checks | `IS_REAL_TXN` | 902 | 41 | 41/0/0/0 | 0/0 | 41/41 | `src/db/db.c:1009` |
| Transaction checks | `IS_SUBTRANSACTION` | 904 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/btree/bt_curadj.c:180` |
| Transaction checks | `XA_CHECK_TXN` | 908 | 10 | 10/0/0/0 | 0/0 | 10/10 | `src/db/db_iface.c:80` |
| Transaction checks | `NOWAIT_FLAG` | 900 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/db_rename.c:312` |
| Transaction checks | `XA_NO_TXN` | 916 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_method.c:112` |
| Transaction checks | `DB_NONBLOCK` | 899 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db_meta.c:1026` |

#### `src/dbinc/globals.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Global member access | `DB_GLOBAL` | 74 | 161 | 161/0/0/0 | 0/0 | 159/157 | `src/btree/bt_stat.c:228` |

### Crypto

#### `src/crypto/mersenne/mt19937db.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| PRNG tempering | `TEMPERING_SHIFT_L` | 49 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/crypto/mersenne/mt19937db.c:177` |
| PRNG tempering | `TEMPERING_SHIFT_S` | 47 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/crypto/mersenne/mt19937db.c:175` |
| PRNG tempering | `TEMPERING_SHIFT_T` | 48 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/crypto/mersenne/mt19937db.c:176` |
| PRNG tempering | `TEMPERING_SHIFT_U` | 46 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/crypto/mersenne/mt19937db.c:174` |

#### `src/crypto/rijndael/rijndael-alg-fst.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| AES word I/O | `GETU32` | 596 | 24 | 24/0/0/0 | 0/0 | 16/16 | `src/crypto/rijndael/rijndael-alg-fst.c:619` |
| AES word I/O | `PUTU32` | 598 | 16 | 16/0/0/0 | 0/0 | 8/8 | `src/crypto/rijndael/rijndael-alg-fst.c:872` |
| AES word I/O | `SWAP` | 594 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `src/hmac/sha1.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|
| SHA-1 rounds | `R2` | 104 | 20 | 20/0/0/0 | 0/0 | 20/20 | `src/hmac/sha1.c:173` |
| SHA-1 rounds | `R3` | 107 | 20 | 20/0/0/0 | 0/0 | 20/20 | `src/hmac/sha1.c:193` |
| SHA-1 rounds | `R4` | 110 | 20 | 20/0/0/0 | 0/0 | 20/20 | `src/hmac/sha1.c:213` |
| SHA-1 rounds | `R0` | 98 | 16 | 16/0/0/0 | 0/0 | 16/16 | `src/hmac/sha1.c:153` |
| SHA-1 rounds | `R1` | 101 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/hmac/sha1.c:169` |
| SHA-1 rounds | `rol` | 84 | 0 | 0/0/0/0 | 13/0 | 0/0 | `src/hmac/sha1.c:91` B |
| SHA-1 rounds | `blk` | 92 | 0 | 0/0/0/0 | 4/0 | 0/0 | `src/hmac/sha1.c:102` B |
| SHA-1 rounds | `blk0` | 88 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/hmac/sha1.c:99` B |

### Diagnostics

#### `src/dbinc/debug.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Assertions and diagnostics | `DB_ASSERT` | 31, 33 | 748 | 723/0/0/25 | 15/0 | 714/694 | `src/btree/bt_compact.c:49` |
| Assertions and diagnostics | `UMRW_SET` | 43, 45 | 17 | 17/0/0/0 | 0/0 | 17/17 | `src/btree/bt_put.c:240` |
| Assertions and diagnostics | `DB_REAL_ERR` | 61 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/common/db_err.c:310` |
| Assertions and diagnostics | `DB_REAL_MSG` | 85 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/common/db_err.c:441` |
| Debug logging | `DEBUG_LWRITE` | 137, 139 | 9 | 9/0/0/0 | 1/0 | 9/9 | `src/db/db_am.c:502` |
| Debug logging | `DEBUG_LREAD` | 132, 134 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/db/db_iface.c:695` |
| Debug logging | `LOG_OP` | 119 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/dbinc/debug.h:132` B |
| Test injection | `DB_TEST_RECOVERY` | 170, 205 | 16 | 16/0/0/0 | 0/0 | 16/16 | `src/db/db_open.c:75` |
| Test injection | `DB_ENV_TEST_RECOVERY` | 153, 204 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/fileops/fop_basic.c:86` |
| Test injection | `DB_TEST_WAIT` | 199, 208 | 3 | 3/0/0/0 | 0/0 | 1/1 | `src/db/db_iface.c:434` |
| Test injection | `DB_TEST_SET` | 193, 207 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_backup.c:551` |
| Test injection | `DB_TEST_SUBLOCKS` | 147, 203 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/fileops/fop_util.c:118` |

### Environment

#### `src/env/env_alloc.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Allocator sizing | `SET_QUEUE_FOR_SIZE` | 100 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/env/env_alloc.c:256` |
| Allocator sizing | `DB_ALLOC_SIZE` | 152, 154 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/env/env_alloc.c:170` |

#### `src/env/env_config.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Config parsing | `CFG_GET_UINT32` | 302 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/env/env_config.c:402` |
| Config parsing | `CFG_GET_INT` | 281 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/env/env_config.c:348` |
| Config parsing | `CFG_GET_UINT` | 295 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/env/env_config.c:362` |
| Config parsing | `CFG_GET_LONG` | 288 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/env/env_config.c:355` |

#### `src/env/env_method.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Mode parsing | `__SETMODE` | 1029 | 9 | 9/0/0/0 | 0/0 | 9/9 | `src/env/env_method.c:1037` |

#### `src/env/env_name.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Path construction | `DB_CHECKFILE` | 86 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/env/env_name.c:143` |
| Path construction | `DB_ADDSTR` | 15 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/env/env_name.c:60` |

#### `src/env/env_region.c`

| Purpose | Macro | Defined at | Direct |  D/R | Example |
|---|---|---|---|---|---|---|---|
| Region rounding | `OS_VMROUNDOFF` | 1142 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/env/env_region.c:1149` |

#### `src/env/env_register.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Registry locking and PID | `REGISTRY_LOCK` | 21 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/env/env_register.c:285` |
| Registry locking and PID | `PID_ISEMPTY` | 18 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/env/env_register.c:248` |
| Registry locking and PID | `REGISTRY_UNLOCK` | 23 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/env/env_register.c:286` |
| Registry locking and PID | `REGISTRY_EXCL_UNLOCK` | 25 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/env/env_register.c:169` |
| Registry locking and PID | `REGISTRY_EXCL_LOCK` | 24 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/env/env_register.c:142` |

#### `src/env/env_sig.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Structure signature | `__ADD` | 49 | 138 | 138/0/0/0 | 0/0 | 138/138 | `src/env/env_sig.c:51` |

### Examples

#### `examples/c/csv/csv.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| CSV fields | `OFFSET_LEN` | 41 | 4 | 0/0/0/4 | 0/0 | 0/0 | `examples/c/csv/DbRecord.c:164` |
| CSV fields | `FIELD_OFFSET` | 67 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `examples/c/ex_rep/base/rep_base.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Socket adapters | `closesocket` | 70 | 7 | 0/0/0/7 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_msg.c:85` |
| Socket adapters | `writesocket` | 73 | 6 | 0/0/0/6 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_net.c:459` |
| Socket adapters | `readsocket` | 72 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_net.c:551` |
| Thread primitives | `mutex_lock` | 65 | 6 | 0/0/0/6 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_net.c:145` |
| Thread primitives | `mutex_unlock` | 66 | 6 | 0/0/0/6 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_net.c:161` |
| Thread primitives | `mutex_init` | 64 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_net.c:115` |

#### `examples/c/ex_rep/common/rep_common.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Thread primitives | `thread_join` | 51 | 8 | 0/0/0/8 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_base.c:163` |
| Thread primitives | `thread_create` | 49 | 7 | 0/0/0/7 | 0/0 | 0/0 | `examples/c/ex_rep/base/rep_base.c:108` |

#### `examples/c/ex_rep_chan/rep_chan.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Thread primitives | `mutex_lock` | 75 | 3 | 0/0/0/3 | 0/0 | 0/0 | `examples/c/ex_rep_chan/rep_chan.c:422` |
| Thread primitives | `mutex_unlock` | 76 | 3 | 0/0/0/3 | 0/0 | 0/0 | `examples/c/ex_rep_chan/rep_chan.c:442` |
| Thread primitives | `thread_create` | 69 | 2 | 0/0/0/2 | 0/0 | 0/0 | `examples/c/ex_rep_chan/rep_chan_util.c:350` |
| Thread primitives | `thread_join` | 71 | 2 | 0/0/0/2 | 0/0 | 0/0 | `examples/c/ex_rep_chan/rep_chan_util.c:373` |
| Thread primitives | `mutex_init` | 74 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/ex_rep_chan/rep_chan.c:46` |

#### `examples/c/txn_guide/txn_guide.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Thread primitives | `mutex_init` | 27 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide.c:136` |
| Thread primitives | `mutex_lock` | 28 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide.c:198` |
| Thread primitives | `mutex_unlock` | 29 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide.c:201` |
| Thread primitives | `thread_create` | 22 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide.c:140` |
| Thread primitives | `thread_join` | 24 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide.c:145` |

#### `examples/c/txn_guide/txn_guide_inmemory.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X---|---|---|---|---|---|
| Thread primitives | `mutex_init` | 27 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide_inmemory.c:141` |
| Thread primitives | `mutex_lock` | 28 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide_inmemory.c:203` |
| Thread primitives | `mutex_unlock` | 29 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide_inmemory.c:206` |
| Thread primitives | `thread_create` | 22 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide_inmemory.c:145` |
| Thread primitives | `thread_join` | 24 | 1 | 0/0/0/1 | 0/0 | 0/0 | `examples/c/txn_guide/txn_guide_inmemory.c:150` |

### File operations

#### `src/dbinc/fop.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| In-memory file names | `MAKE_INMEM` | 16 | 14 | 14/0/0/0 | 0/0 | 14/14 | `src/db/crdel_rec.c:178` |
| In-memory file names | `CLR_INMEM` | 22 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/dbreg/dbreg_util.c:662` |

#### `src/fileops/fop_util.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| File cleanup and locking | `CLOSE_HANDLE` | 72 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/fileops/fop_util.c:394` |
| File cleanup and locking | `GET_ENVLOCK` | 41, 43 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/fileops/fop_util.c:280` |
| File cleanup and locking | `RESET_MPF` | 58 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/fileops/fop_util.c:433` |

### Hash

#### `src/dbinc/hash.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Hash layout and duplicates | `DUP_SIZE` | 119 | 27 | 27/0/0/0 | 0/0 | 27/27 | `src/hash/hash.c:357` |
| Hash layout and duplicates | `BUCKET_TO_PAGE` | 107 | 17 | 17/0/0/0 | 0/0 | 17/17 | `src/hash/hash.c:531` |
| Hash layout and duplicates | `ISBIG` | 112 | 11 | 11/0/0/0 | 0/0 | 11/11 | `src/hash/hash.c:979` |
| Hash layout and duplicates | `BS_TO_PAGE` | 106 | 6 | 6/0/0/0 | 1/0 | 6/6 | `src/db/db_vrfy.c:1712` |
| Hash layout and duplicates | `OPCODE_OF` | 130 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/hash/hash_rec.c:352` |
| Hash layout and duplicates | `PAIR_ISDATABIG` | 128 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/hash/hash_rec.c:362` |
| Hash layout and duplicates | `PAIR_ISDATADUP` | 129 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/hash/hash_rec.c:360` |
| Hash layout and duplicates | `PAIR_ISKEYBIG` | 127 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/hash/hash_rec.c:359` |

#### `src/hash/hash_func.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Hash mixing | `DCHARHASH` | 53 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/hash/hash_func.c:67` |

#### `src/hash/hash_page.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Page arithmetic | `min` | 543 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/hash/hash_page.c:706` |

### Heap

#### `src/heap/heap.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Heap cursor I/O | `ACQUIRE_CUR` | 52 | 17 | 17/0/0/0 | 0/0 | 17/17 | `src/heap/heap.c:260` |
| Heap cursor I/O | `DISCARD` | 66 | 17 | 17/0/0/0 | 0/0 | 17/17 | `src/heap/heap.c:288` |
| Heap cursor I/O | `ACQUIRE` | 37 | 1 | 1/0/0/0 | 1/0 | 1/1 | `src/heap/heap.c:601` |

### Locking

#### `src/dbinc/lock.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Lock acquisition and release | `OBJECT_UNLOCK` | 487 | 28 | 28/0/0/0 | 0/0 | 28/28 | `src/lock/lock.c:328` |
| Lock acquisition and release | `UNLOCK_LOCKERS` | 639 | 20 | 19/0/0/1 | 0/0 | 19/19 | `src/lock/lock.c:422` |
| Lock acquisition and release | `OBJECT_LOCK_NDX` | 485 | 17 | 17/0/0/0 | 0/0 | 17/17 | `src/lock/lock.c:324` |
| Lock acquisition and release | `LOCK_SYSTEM_UNLOCK` | 463 | 16 | 16/0/0/0 | 0/0 | 16/16 | `src/lock/lock.c:423` |
| Lock acquisition and release | `LOCK_REGION_UNLOCK` | 85 | 15 | 15/0/0/0 | 0/0 | 15/15 | `src/lock/lock.c:2040` |
| Lock acquisition and release | `LOCK_LOCKERS` | 633 | 14 | 13/0/0/1 | ` |
| Lock acquisition and release | `LOCK_REGION_LOCK` | 83 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/lock/lock.c:2037` |
| Lock acquisition and release | `LOCK_SYSTEM_LOCK` | 458 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/lock/lock.c:393` |
| Lock acquisition and release | `LOCK_DD` | 493 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/lock/lock.c:1545` |
| Lock acquisition and release | `UNLOCK_DD` | 494 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/lock/lock.c:1547` |
| Lock acquisition and release | `MUTEX_LOCK_PARTITION` | 468 | 5 | 5/0/0/0 | 2/0 | 5/5 | `src/lock/lock.c:2665` |
| Lock acquisition and release | `OBJECT_LOCK` | 479 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/lock/lock.c:660` |
| Lock acquisition and release | `UNLOCK_LOCKERS_REST` | 659 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/lock/lock_id.c:116` |
| Lock acquisition and release | `UNLOCK_LOCKER_WRITE` | 623 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/lock/lock_id.c:322` |
| Lock acquisition and release | `MUTEX_UNLOCK_PARTITION` | 473 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/lock/lock.c:2697` |
| Lock acquisition and release | `UNLOCK_LOCKER_BUCKET` | 597 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/lock/lock_id.c:149` |
| Lock acquisition and release | `LOCK_LOCKERS_REST` | 653 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_id.c:114` |
| Lock acquisition and release | `LOCK_LOCKER_WRITE` | 614 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_id.c:319` |
| Lock acquisition and release | `LOCK_LOCKER_BUCKET` | 591 | 1 | 1/0/0/0 | 1/0 | 1/1 | `src/lock/lock_id.c:147` |
| Lock acquisition and release | `LOCK_LOCKER_ID_ALLOC` | 582 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock_id.c:95` |
| Lock acquisition and release | `RDLOCK_LOCKER` | 570 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock.c:796` |
| Lock acquisition and release | `RDUNLOCK_LOCKER` | 572 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock.c:798` |
| Lock acquisition and release | `UNLOCK_LOCKER_ID_ALLOC` | 583 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock_id.c:159` |
| Lock state and compatibility | `LOCK_INIT` | 70 | 131 | 131/0/0/0 | 4/0 | 131/131 | `src/btree/bt_compact.c:366` |
| Lock state and compatibility | `LOCK_ISSET` | 69 | 19 | 19/0/0/0 | 5/0 | 19/16 | `src/btree/bt_compact.c:530` |
| Lock state and compatibility | `IS_WRITELOCK` | 76 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/lock/lock.c:525` |
| Lock state and compatibility | `CONFLICTS` | 385 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/lock/lock.c:1273` |
| Shared objects and ownership | `LOCK_OWNER` | 419 | 9 | 9/0/0/0 | 2/0 | 9/9 | `src/lock/lock.c:205` |
| Shared objects and ownership | `LOCKER_TD` | 414 | 9 | 9/0/0/0 | 1/0 | 9/9 | `src/lock/lock.c:166` |
| Shared objects and ownership | `SH_DBT_PTR` | 274 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/lock/lock.c:610` |
| Shared objects and ownership | `FREE_LOCKS` | 360 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/lock/lock.c:1430` |
| Shared objects and ownership | `FREE_OBJS` | 361 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/lock/lock.c:2042` |
| Shared objects and ownership | `LOCK_HOLDER` | 417 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/lock/lock.c:163` |
| Shared objects and ownership | `LOCK_READLSN` | 421 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/lock/lock.c:198` |
| Shared objects and ownership | `LOCK_COMMITLSN` | 423 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock.c:240` |
| Shared objects and ownership | `OBJ_LINKS_VALID` | 387 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock.c:1963` |
| Stripe and hash selection | `LOCK_PART` | 342 | 8 | 8/0/0/0 | 3/0 | 6/6 | `src/lock/lock.c:1428` |
| Stripe and hash selection | `LOCK_LOCKER_ALLOC_STRIPE` | 560 | 6 | 6/0/0/0 | 1/0 | 6/6 | `src/lock/lock_id.c:401` |
| Stripe and hash selection | `LOCK_LOCKER_STRIPE` | 46 | 6 | 6/0/0/0 | 1/0 | 6/6 | `src/lock/lock_id.c:401` |
| Stripe and hash selection | `LOCKER_HASH` | 673 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_id.c:393` |
| Stripe and hash selection | `LOCK_LOCKER_ID_LS` | 567 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_id.c:148` |
| Stripe and hash selection | `LOCK_LOCKER_ID_STRIPE` | 553 | 0 | 0/0/0/0 | 7/0 | 0/0 | `src/dbinc/lock.h:568` B |
| Stripe and hash selection | `__lock_locker_hash` | 672 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/dbinc/lock.h:552` B |
| Stripe and hash selection | `LOCK_LOCKER_NDX` | 552 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/lock.h:553` B |

#### `src/dbinc/lock_order.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Lock diagnostics | `DB_LO_ACQUIRED` | 201, 210 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Lock diagnostics | `DB_LO_RELEASED` | 202, 211 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `src/lock/lock_alloc.incl`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Editor marker | `__lock_alloc` | 20 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `src/lock/lock_deadlock.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Deadlock bitmap | `ISSET_MAP` | 16 | 9 | 9/0/0/0 | 0/0 | 9/8 | `src/lock/lock_deadlock.c:237` |
| Deadlock bitmap | `OR_MAP` | 28 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/lock/lock_deadlock.c:631` |
| Deadlock bitmap | `SET_MAP` | 25 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_deadlock.c:580` |
| Deadlock bitmap | `CLEAR_MAP` | 18 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock_deadlock.c:542` |
| Deadlock bitmap | `CLR_MAP` | 26 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock_deadlock.c:642` |

#### `src/lock/lock_list.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Lock list serialization | `COPY_OBJ` | 78 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:135` |
| Lock list serialization | `GET_COUNT` | 83 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:241` |
| Lock list serialization | `GET_PCOUNT` | 88 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:244` |
| Lock list serialization | `GET_PGNO` | 98 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:258` |
| Lock list serialization | `GET_SIZE` | 93 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:245` |
| Lock list serialization | `PUT_COUNT` | 54 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:132` |
| Lock list serialization | `PUT_PCOUNT` | 60 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:133` |
| Lock list serialization | `PUT_SIZE` | 66 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:134` |
| Lock list serialization | `RET_SIZE` | 52 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:127` |
| Lock list serialization | `UINT32_CMP` | 270 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_list.c:282` |
| Lock list serialization | `PUT_PGNO` | 72 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/lock/lock_list.c:193` |

#### `src/lock/lock_util.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Lock hashing | `FAST_HASH` | 38 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock_util.c:54` |

### Logging

#### `src/dbinc/log.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Log records and LSN checks | `CHECK_LSN` | 412 | 73 | 73/0/0/0 | 0/0 | 73/73 | `src/btree/bt_rec.c:223` |
| Log records and LSN checks | `CHECK_ABORT` | 418 | 38 | 38/0/0/0 | 0/0 | 38/38 | `src/btree/bt_rec.c:375` |
| Log records and LSN checks | `RINGBUF_LEN` | 436 | 7 | 7/0/0/0 | 0/0 | 7/4 | `src/log/log.c:1312` |
| Log records and LSN checks | `IS_LOG_FILE` | 100 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/db/db_backup.c:140` |
| Log records and LSN checks | `LOG_HDR_SUM` | 176 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/hmac/hmac.c:183` |
| Log records and LSN checks | `DB_SET_TXN_LSNP` | 445 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1848` |
| Log region locks | `LOG_SYSTEM_UNLOCK` | 218 | 51 | 51/0/0/0 | 0/0 | /51 | `src/dbreg/dbreg.c:135` |
| Log region locks | `LOG_SYSTEM_LOCK` | 217 | 47 | 47/0/0/0 | 0/0 | 46/46 | `src/dbreg/dbreg.c:106` |

#### `src/dbinc/log_handoff_trace.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Handoff measurements | `DB_HOFF_FSYNC_BEGIN` | 151, 191 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1117` |
| Handoff measurements | `DB_HOFF_FSYNC_END` | 157, 192 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1156` |
| Handoff measurements | `DB_HOFF_LEAD_BEGIN` | 143, 190 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1112` |
| Handoff measurements | `DB_HOFF_LEAD_END` | 173, 195 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1197` |
| Handoff measurements | `DB_HOFF_WAIT_DONE` | 132, 189 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1011` |
| Handoff measurements | `DB_HOFF_WAIT_ENQUEUE` | 121, 187 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1005` |
| Handoff measurements | `DB_HOFF_WAIT_WOKEN` | 129, 188 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:1009` |
| Handoff measurements | `DB_HOFF_US` | 117 | 0 | 0/0/0/0 | 5/0 | 0/0 | `src/dbinc/log_handoff_trace.h:137` B |

#### `src/dbinc/log_verify.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Log verification | `IS_DBREG_CLOSE` | 201 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/log/log_verify_int.c:1128` |
| Log verification | `IS_DBREG_OPEN` | 197 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/log/log_verify_int.c:1164` |
| Log verification | `LOGTYPE_NAME` | 187 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/log/log_verify_int.c:217` |
| Log verification | `NUMCMP` | 189 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/log/log_verify_util.c:335` |
| Log verification | `FILE_REG_INFO_TOTSIZE` | 103 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_verify_util.c:926` |
| Log verification | `IS_LOG_VRFY_SUPPORTED` | 203 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_verify.c:230` |
| Log verification | `TXN_VERIFY_INFO_TOTSIZE` | 66 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_verify_util.c:412` |

#### `src/log/log_put.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Flush state | `ALREADY_FLUSHED` | 866 | 4 | 4/0/0/0 | 0/0 | 4/3 | `src/log/log_put.c:905` |

#### `src/log/log_verify.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Log offsets | `FIRST_OFFSET` | 21 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_verify.c:253` |

#### `src/log/log_verify_int.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Verification flow | `LOG_VRFY_PROC` | 95 | 61 | 61/0/0/0 | 0/0 | 61/61 | `src/log/log_verify_int.c:515` |
| Verification flow | `ON_PAGE_UPDATE` | 110 | 30 | 30/0/0/0 | 0/0 | 30/30 | `src/log/log_verify_int.c:516` |
| Verification flow | `ON_ERROR` | 70 | 27 | 27/0/0/0 | 0/0 | 27/27 | `src/log/log_verify_int.c:134` |
| Verification flow | `ON_NOT_SUPPORTED` | 79 | 16 | 16/0/0/0 | 0/0 | 16/16 | `src/log/log_verify_int.c:660` |
| Verification flow | `NOTCOMMIT` | 93 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_verify_int.c:208` |
| Verification flow | `SKIP_FORWARD_CHK` | 89 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_verify_int.c:211` |

#### `src/log/log_verify_util.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Verification records | `ADD_ITEM` | 1779 | 74 | 74/0/0/0 | 0/0 | 74/74 | `src/log/log_verify_util.c:1782` |
| Verification records | `| 56 | 56/0/0/0 | 0/0 | 56/56 | `src/log/log_verify_util.c:118` |
| Verification records | `BDBOP3` | 47 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/log/log_verify_util.c:469` |
| Verification records | `BDBOP2` | 37 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/log/log_verify_util.c:393` |

### Memory pool

#### `src/dbinc/mp.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Buffer state and validation | `BH_REFCOUNT` | 628 | 27 | 27/0/0/0 | 0/0 | 26/15 | `src/mp/mp_alloc.c:322` |
| Buffer state and validation | `IS_DIRTY` | 809 | 16 | 16/0/0/0 | 0/0 | 16/0 | `src/btree/bt_compact.c:49` |
| Buffer state and validation | `MULTIVERSION` | 736 | 6 | 6/0/0/0 | 1/0 | 6/6 | `src/btree/bt_stat.c:116` |
| Buffer state and validation | `PAGE_TO_BH` | 808 | 1 | 0/0/0/1 | 1/0 | 0/0 | `test/bench/opt_deadpin.c:195` |
| Buffer state and validation | `BH_SAMPLE_VALID` | 803 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/mp/mp_fget.c:1387` |
| Diagnostic page protection | `MVCC_MPROTECT` | 870, 886 | 13 | 13/0/0/0 | 0/0 | 11/11 | `src/mp/mp_alloc.c:643` |
| Diagnostic page protection | `MVCC_BHUNALIGN` | 865, 883 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/mp/mp_alloc.c:115` |
| Diagnostic page protection | `MVCC_BHALIGN` | 850, 880 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/mp/mp_alloc.c:111` |
| Diagnostic page protection | `MVCC_BHSIZE` | 843, 877 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/mp/mp_alloc.c:88` |
| Handle guards | `MPF_ILLEGAL_AFTER_OPEN` | 40 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/mp/mp_fmethod.c:110` |
| Handle guards | `MPF_ILLEGAL_BEFORE_OPEN` | 43 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/mp/mp_fget.c:33` |
| Hash and region lookup | `FNBUCKET` | 152 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/mp/mp_fopen.c:176` |
| Hash and region lookup | `NREGION` | 290 | 7 | 7/0/0/0 | 0/0 | 7/3 | `src/mp/mp_resize.c:50` |
| Hash and region lookup | `MP_GET_BUCKET` | 360 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/mp/mp_fget.c:295` |
| Hash and region lookup | `MP_BUCKET` | 332 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/mp/mp_resize.c:41` |
| Hash and region lookup | `MP_MASK` | 319 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/mp/mp_resize.c:122` |
| Hash and region lookup | `MP_HASH` | 310 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/mp/mp_resize.c:178` |
| Hash and region lookup | `MP_HASH_BUCKET` | 325 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/mp/mp_resize.c:178` |
| Hash and region lookup | `MP_GET_REGION` | 343 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/mp/mp_fget.c:728` |
| Hash and region lookup | `FHASH` | 150 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/mp.h:152` B |
| MVCC visibility | `MVCC_SKIP_CURADJ` | 837 | 21 | 21/0/0/0 | 0/0 | 21/21 | `src/btree/bt_curadj.c:39` |
| MVCC visibility | `BH_OWNER` | 811 | 9 | 9/0/0/0 | 2/0 | 9/6 | `src/mp/mp_bh.c:785` |
| MVCC visibility | `BH_OBSOLETE` | 833 | 9 | 9/0/0/0 | 0/0 | 9/7 | `src/mp/mp_alloc.c:402` |
| MVCC visibility | `BH_OWNED_BY` | 813 | 6 | 6/0/0/0 | 0/0 | 6/5 | `src/mp/mp_fget.c:317` |
| MVCC visibility | `VISIBLE_LSN` | 816 | 4 | 4/0/0/0 | 2/0 | 4/2 | `src/mp/mp_bh.c:760` |
| MVCC visibility | `BH_VISIBLE` | 828 | 3 | 3/0/0/0 | 2/0 | 3/1 | `src/mp/mp_fget.c:318` |
| Region locks | `MPOOL_SYSTEM_UNLOCK` | 157 | 21 | 21/0/0/0 | 0/0 | 21/18 | `src/mp/mp_fget.c:1174` |
| Region locks | `MPOOL_SYSTEM_LOCK` | 155 | 19 | 19/0/0/0 | 0/0 | 19/17 | `src/mp/mp_fget.c:1172` |
| Region locks | `MPOOL_REGION_UNLOCK` | 162 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/mp/mp_alloc.c:121` |
| Region locks | `MPOOL_REGION_LOCK` | 161 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/mp/mp_alloc.c:93` |

#### `src/mp/mp_fopen.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example|
| File open count | `MFP_OPEN_CNT` | 77 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/mp/mp_fopen.c:191` |

### Mutexes

#### `src/dbinc/mutex.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Backend selection | `__mutex_unlock` | 98, 153, 160 | 7 | 6/0/0/1 | 1/0 | 6/6 | `src/mutex/mut_method.c:97` |
| Backend selection | `__mutex_lock` | 96, 150, 157 | 4 | 3/0/0/1 | 2/0 | 3/3 | `src/mutex/mut_method.c:77` |
| Backend selection | `__mutex_rdlock` | 127, 162, 172 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/mutex/mut_region.c:222` |
| Backend selection | `__mutex_destroy` | 99, 154, 161 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/mutex/mut_alloc.c:243` |
| Backend selection | `__mutex_init` | 95, 149, 156 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/mutex/mut_alloc.c:157` |
| Backend selection | `__mutex_trylock` | 100, 152, 159 | 1 | 1/0/0/0 | 2/0 | 1/1 | `src/mutex/mut_region.c:214` |
| Backend selection | `__mutex_tryrdlock` | 128, 163, 175 | 1 | 1/0/0/0 | 1/0 | 1/1 | `src/mutex/mut_region.c:221` |
| Backend selection | `__mutex_timedlock` | 97, 151, 158 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/mutex.h:287` B |
| Lock operations | `MUTEX_UNLOCK` | 278 | 346 | 342/0/1/3 | 19/0 | 340/336 | `src/btree/bt_compact.c:662` |
| Lock operations | `MUTEX_LOCK` | 247, 254 | 255 | 251/0/1/3 | 18/0 | 250/246 | `src/btree/bt_compact.c:660` |
| Lock operations | `MUTEX_READLOCK` | 270 | 15 | 15/0/0/0 | 2/0 | 15/15 | `src/db/db.c:1261` |
| Lock operations | `MUTEX_TRYLOCK` | 265 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/mp/mp_alloc.c:492` |
| Lock operations | `MUTEX_TRY_READLOCK` | 275 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/mp/mp_fget.c:373` |
| Lock operations | `MUTEX_WAIT` | 284 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/rep/rep_method.c:2340` |
| Lock-order checking | `__mutex_lock_ck` | 215, 221 | 2 | 2/0/0/0 | 1/0 | 0/0 | `src/mutex/mut_stat.c:579` |
| Lock-order checking | `__mutex_trylock_ck` | 217, 223 | 1 | 1/0/0/0 | 1/0 | 0/0 | `src/mutex/mut_stat.c:582` |
| Lock-order checking | `DB_LO_LOCK` | 199 | 0 | 0/0/0/0 | 4/0 | 0/0 | `src/dbinc/mutex.h:215` B |
| Lock-order checking | `DB_LO_UNLOCK` | 202 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/mutex.h:219` B |
| Lock-order checking | `__mutex_rdlock_ck` | 216, 222 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/mutex.h:272` B |
| Lock-order checking | `__mutex_tryrdlock_ck` | 218, 224 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/mutex.h:276` B |
| Lock-order checking | `__mutex_unlock_ck` | 219, 225 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/mutex.h:280` B |

#### `src/dbinc/mutex_int.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Manager locks | `MUTEX_SYSTEM_UNLOCK` | 99 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/mutex/mut_alloc.c:83` |
| Manager locks | `MUTEX_SYSTEM_LOCK` | 97 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/mutex/mut_alloc.c:74` |
| Ownership and acquisition | `MUTEXP_SET` | 203 | 27 | 23/2/2/0 | 2/0 | 21/20 | `src/mutex/mut_alloc.c:112` |
| Ownership and acquisition | `MUTEX_REQUIRED` | 234 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/env/env_alloc.c:193` |
| Ownership and acquisition | `MUTEXP_IS_BUSY` | 219, 226 | 5 | 5/0/0/0 | 1/0 | 3/3 | `src/mutex/mut_pthread.c:283` |
| Ownership and acquisition | `MUTEXP_BUSY_FIELD` | 222, 227 | 4 | 4/0/0/0 | 0/0 | 0/0 | `src/mutex/mut_pthread.c:194` |
| Ownership and acquisition | `MUTEX_IS_OWNED` | 214 | 2 | 2/0/0/0 | 2/0 | 2/1 | `src/lock/lock.c:2168` |
| Ownership and acquisition | `MUTEXP_ACQUIRE` | 254 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/mutex/mut_tas.c:171` |
| Ownership and acquisition | `MUTEX_IS_BUSY` | 230 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/mutex_int.h:237` B |
| Ownership and acquisition | `MUTEX_REQUIRED_READ` | 236 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `src/mutex/mut_tas.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Spin backoff | `TAS_BACKOFF` | 55 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/mutex/mut_tas.c:185` |

#### `src/mutex/test_mutex.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Thread adapters | `os_thread_create` | 37 | 2 | 0/0/2/0 | 0/0 | 0/0 | `src/mutex/test_mutex.c:333` |
| Thread adapters | `os_thread_join` | 38 | 2 | 0/0/2/0 | 0/0 | 0/0 | `src/mutex/test_mutex.c:351` |
| Thread adapters | `os_thread_self` | 39 | 2 | 0/0/2/0 | 0/0 | 0/0 | `src/mutex/test_mutex.c:371` |

### OS services

#### `src/dbinc/os.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| I/O checks and retry | `RETRY_CHK` | 19 | 19 | 19/0/0/0 | 0/0 | 17/17 | `src/os/os_clock.c:26` |
| I/O checks and retry | `LAST_PANIC_CHECK_BEFORE_IO` | 102 | 9 | 9/0/0/0 | 0/0 | 9/9 | `src/os/os_rename.c:25` |
| I/O checks and retry | `RETRY_CHK_EINTR_ONLY` | 34 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/os/os_flock.c:35` |

#### `src/os/os_dir.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Directory entries | `NAMLEN` | 12 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `src/os/os_fsync.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Sync selection | `fsync` | 18 | 1 | 1/0/0/0 | 0/0 | 0/0 | `src/os/os_fsync.c:63` |

#### `src/os/os_tmpdir.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Temp directory probing | `DB_TEMP_DIRECTORY` | 81 | 4 | 4/0/0/0 | 0/0 | 3/3 | `src/os/os_tmpdir.c:87` |

### Offset lists

#### `src/dbinc/shqueue.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Offset conversion | `SH_OFF_TO_PTR` | 39 | 13 | 13/0/0/0 | 0/0 | 13/12 | `src/lock/lock.c:399` |
| Offset conversion | `SH_PTR_TO_OFF` | 37 | 4 | 4/0/0/0 | 38/0 | 4/4 | `src/lock/lock.c:1457` |
| SH_CHAIN mutations | `SH_CHAIN_INSERT_AFTER` | 67 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/mp/mp_fget.c:1011` |
| SH_CHAIN mutations | `SH_CHAIN_INIT` | 50 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/mp/mp_fget.c:822` |
| SH_CHAIN mutations | `SH_CHAIN_REMOVE` | 91 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/mp/mp_bh.c:776` |
| SH_CHAIN mutations | `SH_CHAIN_INSERT_BEFORE` | 79 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/mp/mp_resize.c:284` |
| SH_CHAIN navigation | `SH_CHAIN_HASNEXT` | 52 | 21 | 21/0/0/0 | 3/0 | 21/13 | `src/mp/mp_alloc.c:560` |
| SH_CHAIN navigation | `SH_CHAIN_SINGLETON` | 64 | 10 | 10/0/0/0 | 0/0 | 10/5 | `src/mp/mp_alloc.c:319` |
| SH_CHAIN navigation | `SH_CHAIN_PREV` | 61 | 9 | 9/0/0/0 | 2/0 | 9/8 | `src/mp/mp_alloc.c:366` |
| SH_CHAIN navigation | `SH_CHAIN_HASPREV` | 58 | 6 | 6/0/0/0 | 2/0 | 6/6 | `src/mp/mp_alloc.c:560` |
| SH_CHAIN navigation | `SH_CHAIN_NEXT` | 55 | 3 | 3/0/0/0 | 2/0 | 3/2 | `src/mp/mp_fget.c:118` |
| SH_CHAIN navigation | `SH_CHAIN_NEXTP` | 53 | 3 | 3/0/0/0 | 2/0 | 3/2 | `src/mp/mp_alloc.c:590` |
| SH_CHAIN navigation | `SH_CHAIN_PREVP` | 59 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/mp/mp_fget.c:568` |
| SH_LIST declarations | `SH_LIST_HEAD` | 105 | 3 | 0/2/0/1 | 0/0 | 2/2 | `src/dbinc/lock.h:316` |
| SH_LIST declarations | `SH_LIST_HEAD_INITIALIZER` | 110 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SH_LIST mutations | `SH_LIST_REMOVE` | 205 | 8 | 5/0/0/3 | 1/0 | 5/5 | `src/lock/lock.c:401` |
| SH_LIST mutations | `SH_LIST_INSERT_HEAD` | 194 | 7 | 4/0/0/3 | 1/0 | 4/4 | `src/lock/lock.c:1470` |
| SH_LIST mutations | `SH_LIST_INIT` | 165 | 3 | 2/0/0/1 | 0/0 | 2/2 | `src/lock/lock_id.c:575` |
| SH_LIST mutations | `SH_LIST_INSERT_AFTER` | 182 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/c/suites/TestQueue.c:169` |
| SH_LIST mutations | `SH_LIST_INSERT_BEFORE` | 167 | 1 | 0/00 | `test/c/suites/TestQueue.c:263` |
| SH_LIST mutations | `SH_LIST_REMOVE_HEAD` | 215 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestQueue.c:180` |
| SH_LIST navigation | `SH_LIST_FIRST` | 125 | 23 | 13/0/0/10 | 2/0 | 13/13 | `src/lock/lock.c:395` |
| SH_LIST navigation | `SH_LIST_NEXT` | 131 | 13 | 3/0/0/10 | 1/0 | 3/3 | `src/lock/lock.c:396` |
| SH_LIST navigation | `SH_LIST_EMPTY` | 121 | 10 | 7/0/0/3 | 2/0 | 7/7 | `src/lock/lock_deadlock.c:678` |
| SH_LIST navigation | `SH_LIST_FOREACH` | 145 | 8 | 5/0/0/3 | 0/0 | 5/4 | `src/lock/lock.c:524` |
| SH_LIST navigation | `SH_LIST_PREV` | 142 | 1 | 0/0/0/1 | 3/0 | 0/0 | `test/c/suites/TestQueue.c:362` |
| SH_LIST navigation | `SH_LIST_NEXT_TO_PREV` | 161 | 0 | 0/0/0/0 | 5/0 | 0/0 | `src/dbinc/shqueue.h:174` B |
| SH_LIST navigation | `SH_LIST_NEXTP` | 128 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/dbinc/shqueue.h:185` B |
| SH_LIST navigation | `__SH_LIST_PREV_OFF` | 140 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/dbinc/shqueue.h:143` B |
| SH_LIST navigation | `SH_LIST_FIRSTP` | 123 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/dbinc/shqueue.h:198` B |
| SH_TAILQ declarations | `SH_TAILQ_HEAD` | 225 | 29 | 3/25/0/1 | 0/0 | 28/28 | `src/common/db_shash.c:88` |
| SH_TAILQ declarations | `SH_TAILQ_HEAD_INITIALIZER` | 231 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SH_TAILQ mutations | `SH_TAILQ_REMOVE` | 374 | 66 | 62/0/0/4 | 0/0 | 62/62 | `src/dbreg/dbreg.c:499` |
| SH_TAILQ mutations | `SH_TAILQ_INSERT_HEAD` | 319 | 40 | 38/0/0/2 | 1/0 | 38/38 | `src/dbreg/dbreg.c:307` |
| SH_TAILQ mutations | `SH_TAILQ_INIT` | 313 | 32 | 31/0/0/1 | 0/0 | 31/31 | `src/common/db_shash.c:93` |
| SH_TAILQ mutations | `SH_TAILQ_INSERT_TAIL` | 332 | 23 | 22/0/0/1 | 0/0 | 22/22 | `src/env/env_alloc.c:545` |
| SH_TAILQ mutations | `SH_TAILQ_INSERT_AFTER` | 360 | 6 | 4/0/0/2 | 0/0 | 4/4 | `src/env/env_alloc.c:332` |
| SH_TAILQ mutations | `SH_TAILQ_INSERT_BEFORE` | 345 | 6 | 5/0/0/1 | 0/0 | 5/5 | `src/env/env_alloc.c:547` |
| SH_TAILQ navigation | `SH_TAILQ_FIRST` | 247 | 78 | 69/0/0/9 | 6/0 | 69/64 | `src/dbreg/dbreg.c:649` |
| SH_TAILQ navigation | `SH_TAILQ_FOREACH` | 305 | 63 | 60/0/0/3 | 0/0 | 60/60 | `src/dbreg/dbreg_stat.c:77` |
| SH_TAILQ navigation | `SH_TAILQ_NEXT` | 252 | 31 | 23/0/0/8 | 1/0 | 23/23 | `src/dbreg/dbreg.c:650` |
| SH_TAILQ navigation | `SH_TAILQ_LAST` | 288 | 6 | 2/0/0/4 | 1/0 | 2/1 | `src/log/log.c:418` |
| SH_TAILQ navigation | `SH_TAILQ_EMPTY` | 243 | 5 | 3/0/0/2 | 2/0 | 3/2 | `src/dbreg/dbreg_util.c:141` |
| SH_TAILQ navigation | `SH_TAILQ_PREV` | 268 | 2 | 1/0/0/1 | 1/0 | 1/1 | `src/env/env_alloc.c:407` |
| SH_TAILQ navigation | `SH_TAILQ_FOREACH_REVERSE` | 309 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestQueue.c:634` |
| SH_TAILQ navigation | `SH_TAILQ_NEXT_TO_PREV` | 300 | 0 | 0/0/0/0 | 5/0 | 0/0 | `src/dbinc/shqueue.h:323` B |
| SH_TAILQ navigation | `__SH_TAILQ_PREV_OFF` | 262 | 0 | 0/0/0/0 | 4/0 | 0/0 | `src/dbinc/shqueue.h:266` B |
| SH_TAILQ navigation | `SH_TAILQ_FIRSTP` | 245 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/dbinc/shqueue.h:247` B |
| SH_TAILQ navigation | `SH_TAILQ_NEXTP` | 249 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/dbinc/shqueue.h:364` B |
| SH_TAILQ navigation | `SH_TAILQ_PREVP` | 265 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/dbinc/shqueue.h:352` B |
| SH_TAILQ navigation | `SH_TAILQ_LASTP` | 281 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/shqueue.h:289` B |
| SH_TAILQ navigation | `__SH_TAILQ_LAST_OFF` | 279 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/shqueue.h:339` B |

### Page layout

#### `src/dbinc/db_page.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|-tem layout | `GET_BKEYDATA` | 710 | 99 | 86/0/0/13 | 1/0 | 86/86 | `src/btree/bt_compact.c:398` |
| B-tree item layout | `B_TYPE` | 696 | 94 | 91/0/0/3 | 3/0 | 91/91 | `src/btree/bt_compact.c:34` |
| B-tree item layout | `GET_BINTERNAL` | 774 | 62 | 62/0/0/0 | 0/0 | 62/62 | `src/btree/bt_compact.c:33` |
| B-tree item layout | `BINTERNAL_SIZE` | 780 | 37 | 37/0/0/0 | 2/0 | 37/36 | `src/btree/bt_compact.c:983` |
| B-tree item layout | `B_DISSET` | 694 | 35 | 27/0/0/8 | 1/0 | 27/27 | `src/btree/bt_cursor.c:1897` |
| B-tree item layout | `B_TSET` | 697 | 21 | 21/0/0/0 | 0/0 | 21/21 | `src/btree/bt_compact.c:1405` |
| B-tree item layout | `GET_RINTERNAL` | 796 | 21 | 21/0/0/0 | 0/0 | 21/21 | `src/btree/bt_compact.c:261` |
| B-tree item layout | `GET_BOVERFLOW` | 735 | 20 | 18/0/0/2 | 0/0 | 18/18 | `src/btree/bt_compact.c:44` |
| B-tree item layout | `BKEYDATA_PSIZE` | 720 | 18 | 13/0/0/5 | 3/0 | 13/13 | `src/btree/bt_cursor.c:2019` |
| B-tree item layout | `BKEYDATA_SIZE` | 719 | 18 | 18/0/0/0 | 2/0 | 18/18 | `src/btree/bt_compact.c:1079` |
| B-tree item layout | `BINTERNAL_PSIZE` | 781 | 15 | 15/0/0/0 | 0/0 | 15/15 | `src/btree/bt_compact.c:963` |
| B-tree item layout | `B_DSET` | 693 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/btree/bt_cursor.c:743` |
| B-tree item layout | `BITEM_PSIZE` | 746 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/btree/bt_compact.c:901` |
| B-tree item layout | `BITEM_SIZE` | 744 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/btree/bt_compact.c:1100` |
| B-tree item layout | `B_TSET_DELETED` | 698 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_put.c:851` |
| B-tree item layout | `B_DCLR` | 692 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/btree/bt_rec.c:1364` |
| Hash layout | `HPAGE_PTYPE` | 576 | 44 | 44/0/0/0 | 0/0 | 44/42 | `src/db/db_overflow.c:557` |
| Hash layout | `HKEYDATA_DATA` | 601 | 39 | 39/0/0/0 | 0/0 | 39/39 | `src/db/db_conv.c:497` |
| Hash layout | `H_PAIRDATA` | 634 | 34 | 34/0/0/0 | 0/0 | 34/34 | `src/db/db_reclaim.c:151` |
| Hash layout | `HOFFPAGE_PGNO` | 650 | 23 | 23/0/0/0 | 0/0 | 23/23 | `src/db/db_conv.c:512` |
| Hash layout | `H_DATAINDEX` | 632 | 22 | 22/0/0/0 | 3/0 | 22/21 | `src/hash/hash.c:350` |
| Hash layout | `H_PAIRKEY` | 633 | 19 | 19/0/0/0 | 0/0 | 19/19 | `src/hash/hash.c:637` |
| Hash layout | `LEN_HDATA` | 637 | 17 | 17/0/0/0 | 0/0 | 17/17 | `src/db/db_reclaim.c:159` |
| Hash layout | `LEN_HKEYDATA` | 610 | 16 | 16/0/0/0 | 2/0 | 16/16 | `src/db/db_conv.c:496` |
| Hash layout | `LEN_HITEM` | 607 | 15 | 15/0/0/0 | 3/0 | 15/15 | `src/db/db_rec.c:2596` |
| Hash layout | `HPAGE_TYPE` | 577 | 14 | 14/0/0/0 | 0/0 | 14/13 | `src/db/db_conv.c:492` |
| Hash layout | `H_KEYINDEX` | 631 | 12 | 12/0/0/0 | 3/0 | 12/12 | `src/hash/hash_compact.c:134` |
| Hash layout | `HOFFPAGE_TLEN` | 651 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/db/db_overflow.c:561` |
| Hash layout | `HOFFDUP_PGNO` | 668 | 11 | 11/0/0/0 | 0/0 | 11/11 | `src/db/db_pr.c:716` |
| Hash layout | `HKEYDATA_SIZE` | 617 | 6 | 6/0/0/0 | 2/0 | 6/6 | `src/db/db_ret.c:101` |
| Hash layout | `HKEYDATA_PSIZE` | 618 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/db/db_vrfy.c:1194` |
| Hash layout | `LEN_HKEY` | 638 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/hash/hash.c:666` |
| Hash layout | `H_NUMPAIRS` | 630 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/hash/hash_page.c:2205` |
| Hash layout | `PUT_HKEYDATA` | 621 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/hash/hash_page.c:507` |
| Hash layout | `H_PAIRSIZE` | 635 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/hash/hash_page.c:2652` |
| Heap layout | `HEAP_HIGHINDX` | 449 | 31 | 31/0/0/0 | 1/0 | 31/30 | `src/db/db_pr.c:648` |
| Heap layout | `HEAP_HDRSIZE` | 387 | 20 | 20/0/0/0 | 0/0 | p/heap.c:341` |
| Heap layout | `HEAP_OFFSETTBL` | 421 | 16 | 16/0/0/0 | 0/0 | 16/15 | `src/heap/heap.c:181` |
| Heap layout | `HEAP_FREEINDX` | 448 | 14 | 14/0/0/0 | 0/0 | 14/14 | `src/db/db_pr.c:649` |
| Heap layout | `HEAP_FREESPACE` | 441 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/heap/heap.c:337` |
| Heap layout | `HEAP_CALCSPACEBITS` | 427 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/heap/heap.c:337` |
| Heap layout | `HEAP_REGION_SIZE` | 397 | 7 | 7/0/0/0 | 3/0 | 7/7 | `src/db/db_pr.c:516` |
| Heap layout | `HEAP_REGION_PGNO` | 400 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/heap/heap.c:373` |
| Heap layout | `HEAP_REGION_NUM` | 403 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/heap/heap_open.c:338` |
| Heap layout | `HEAP_SETSPACE` | 411 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/heap/heap.c:388` |
| Heap layout | `HEAP_REGION_COUNT` | 395 | 4 | 4/0/0/0 | 1/0 | 4/4 | `src/heap/heap_open.c:150` |
| Heap layout | `HEAPTYPE` | 452 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_pr.c:595` |
| Heap layout | `HEAP_SPACE` | 409 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_pr.c:519` |
| Heap layout | `HEAP_DEFAULT_REGION_MAX` | 396 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/heap/heap_open.c:205` |
| Heap layout | `HEAP_MAXDATASIZE` | 446 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/heap/heap.c:2056` |
| Heap layout | `HEAPPG_SZ` | 389 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/dbinc/db_page.h:395` B |
| Heap layout | `HEAP_SPACEMAP` | 418 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/dbinc/db_page.h:409` B |
| Page fields and sizes | `LSN` | 310 | 671 | 671/0/0/0 | 0/0 | 668/665 | `src/btree/bt_compact.c:645` |
| Page fields and sizes | `PGNO` | 311 | 264 | 264/0/0/0 | 2/0 | 264/252 | `src/btree/bt_compact.c:90` |
| Page fields and sizes | `NUM_ENT` | 314 | 260 | 257/0/0/3 | 8/0 | 256/249 | `src/btree/bt_compact.c:78` |
| Page fields and sizes | `TYPE` | 317 | 259 | 258/0/0/1 | 18/0 | 255/238 | `src/btree/bt_compact.c:32` |
| Page fields and sizes | `NEXT_PGNO` | 313 | 126 | 126/0/0/0 | 1/0 | 126/123 | `src/btree/bt_compact.c:1663` |
| Page fields and sizes | `HOFFSET` | 315 | 103 | 103/0/0/0 | 5/0 | 103/102 | `src/btree/bt_compact.c:744` |
| Page fields and sizes | `P_ENTRY` | 528 | 71 | 71/0/0/0 | 8/0 | 71/71 | `src/btree/bt_delete.c:398` |
| Page fields and sizes | `P_INIT` | 510 | 70 | 70/0/0/0 | 0/0 | 70/70 | `src/btree/bt_open.c:468` |
| Page fields and sizes | `PREV_PGNO` | 312 | 67 | 67/0/0/0 | 4/0 | 67/65 | `src/btree/bt_compact.c:1835` |
| Page fields and sizes | `LEVEL` | 316 | 65 | 65/0/0/0 | 2/0 | 65/64 | `src/btree/bt_compact.c:264` |
| Page fields and sizes | `P_INP` | 296 | 52 | 51/0/0/1 | 9/0 | 51/51 | `src/btree/bt_compact.c:762` |
| Page fields and sizes | `P_FREESPACE` | 525 | 49 | 49/0/0/0 | 0/0 | 48/46 | `src/btree/bt_compact.c:891` |
| Page fields and sizes | `OV_LEN` | 549 | 39 | 39/0/0/0 | 0/0 | 39/38 | `src/btree/bt_rec.c:1844` |
| Page fields and sizes | `P_OVERHEAD` | 291 | 34 | 34/0/0/0 | 4/0 | 34/32 | `src/btree/bt_compact.c:1175` |
| Page fields and sizes | `OV_REF` | 550 | 21 | 21/0/0/0 | 0/0 | 21/21 | `src/btree/bt_rec.c:1843` |
| Page fields and sizes | `RE_NREC` | 496 | 9 | 9/0/0/0 | 0/0 | 9/9 | `src/btree/bt_cursor.c:2711` |
| Page fields and sizes | `P_MAXSPACE` | 553 | 8 | 8/0/0/0 | 1/0 | 8/8 | `src/btree/bt_put.c:506` |
| Page fields and sizes | `RE_NREC_SET` | 501 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/btree/bt_delete.c:423` |
| Page fields and sizes | `RE_NREC_ADJ` | 500 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/btree/bt_rec.c:1277` |
| Page fields and sizes | `QPAGE_SZ` | 477 | 4 | 4/0/0/0 | 2/0 | 4/4 | `src/qam/qam.c:1363` |
| Page fields and sizes | `LOFFSET` | 522 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/btds and sizes | `P_CHKSUM` | 302 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db_conv.c:127` |
| Page fields and sizes | `P_IV` | 299 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db_conv.c:338` |
| Page fields and sizes | `P_OVFLSPACE` | 556 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/btree/bt_stat.c:382` |

### Pointer lists

#### `src/dbinc/queue.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| LIST declarations | `LIST_ENTRY` | 419 | 6 | 0/5/0/1 | 0/0 | 4/4 | `examples/c/ex_rep/base/rep_net.c:81` |
| LIST declarations | `LIST_HEAD` | 412 | 6 | 0/5/0/1 | 0/0 | 4/4 | `examples/c/ex_rep/base/rep_net.c:66` |
| LIST declarations | `LIST_HEAD_INITIALIZER` | 417 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| LIST mutations | `LIST_REMOVE` | 467 | 15 | 13/0/0/2 | 0/0 | 13/13 | `src/db/db.c:768` |
| LIST mutations | `LIST_INSERT_HEAD` | 457 | 10 | 8/0/0/2 | 0/0 | 8/8 | `src/db/db_am.c:920` |
| LIST mutations | `LIST_INIT` | 436 | 6 | 4/0/0/2 | 0/0 | 4/4 | `src/db/db_method.c:229` |
| LIST mutations | `LIST_INSERT_AFTER` | 441 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| LIST mutations | `LIST_INSERT_BEFORE` | 449 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| LIST navigation | `LIST_FIRST` | 431 | 26 | 14/0/0/12 | 7/0 | 14/14 | `src/db/db.c:779` |
| LIST navigation | `LIST_NEXT` | 465 | 16 | 4/0/0/12 | 14/0 | 4/4 | `src/db/db.c:781` |
| LIST navigation | `LIST_FOREACH` | 433 | 16 | 11/0/0/5 | 0/0 | 11/10 | `src/db/db.c:766` |
| LIST navigation | `LIST_EMPTY` | 429 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Queue diagnostics | `QMD_TRACE_ELEM` | 233, 242 | 0 | 0/0/0/0 | 7/0 | 0/0 | `src/dbinc/queue.h:535` B |
| Queue diagnostics | `QMD_TRACE_HEAD` | 225, 243 | 0 | 0/0/0/0 | 7/0 | 0/0 | `src/dbinc/queue.h:503` B |
| Queue diagnostics | `TRASHIT` | 220, 245 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/dbinc/queue.h:586` B |
| SLIST declarations | `SLIST_ENTRY` | 258 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST declarations | `SLIST_HEAD` | 251 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST declarations | `SLIST_HEAD_INITIALIZER` | 256 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST mutations | `SLIST_REMOVE_HEAD` | 309 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/queue.h:299` B |
| SLIST mutations | `SLIST_INIT` | 277 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST mutations | `SLIST_INSERT_AFTER` | 282 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST mutations | `SLIST_INSERT_HEAD` | 288 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST mutations | `SLIST_REMOVE` | 296 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST navigation | `SLIST_NEXT` | 294 | 0 | 0/0/0/0 | 12/0 | 0/0 | `src/dbinc/queue.h:271` B |
| SLIST navigation | `SLIST_FIRST` | 268 | 0 | 0/0/0/0 | 9/0 | 0/0 | `src/dbinc/queue.h:271` B |
| SLIST navigation | `SLIST_EMPTY` | 266 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST navigation | `SLIST_FOREACH` | 270 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| SLIST navigation | `SLIST_FOREACH_PREVPTR` | 273 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| STAILQ declarations | `STAILQ_ENTRY` | 325 | 3 | 0/3/0/0 | 0/0 | 3/3 | `src/dbinc/repmgr.h:243` |
| STAILQ declarations | `STAILQ_HEAD` | 317 | 2 | 0/2/0/0 | 0/0 | 2/2 | `src/dbinc/rep.h:872` |
| STAILQ declarations | `STAILQ_HEAD_INITIALIZER` | 323 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| STAILQ mutations | `STAILQ_INIT` | 349 | 5 | 5/0/0/0 | 1/0 | 5/5 | `src/repmgr/repmgr_method.c:762` |
| STAILQ mutations | `STAILQ_REMOVE_HEAD` | 397 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/repmgr/repmgr_net.c:1360` |
| STAILQ mutations | `STAILQ_INSERT_TAIL` | 369 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/repmgr/repmgr_net.c:1389` |
| STAILQ mutations | `STAILQ_REMOVE` | 383 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/repmgr/repmgr_queue.c:65` |
| STAILQ mutations | `STAILQ_CONCAT` | 333 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/txn/txn.c:985` |
| STAILQ mutations | `STAILQ_INSERT_HEAD` | 362 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/log/log_put.c:2043` |
| STAILQ mutations | `STAILQ_INSERT_AFTER` | 355 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| STAILQ mutations | `STAILQ_REMOVE_HEAD_UNTIL` | 403 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| STAILQ navigation | `STAILQ_FIRST` | 344 | 8 | 8/0/0/0 | 12/0 | 8/8 | `src/repmgr/repmgr_net.c:1359` |
| STAILQ navigation | `STAILQ_EMPTY` | 342 | 7 | 7/0/0/0 | 2/0 | 7/7 | `src/repmgr/repmgr_net.c:863` |
| STAILQ navigation | `STAILQ_FOREACH` | 346 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/repmgr/repmgr_queue.c:98` |
| STAILQ navigation | `STAILQ_NEXT` | 381 | 0 | 0/0/0/0 | 17/0 | 0/0 | `src/dbinc/queue.h:347` B |
| STAILQ navigation | `STAILQ_LAST` | 376 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| TAILQ declarations | `TAILQ_HEAD` | 477 | 6 | 0/6/0/0 | 0/0 | 6/6 | `src/dbinc/env.h:92` |
| TAILQ declarations | `TAILQ_ENTRY` | 486 | 5 | 1/4/0/0 | 0/0 | 5/5 | `src/txn/txn_util.c:21` |
| TAILQ declarations | `TAILQ_HEAD_INITIALIZER` | 484 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| TAILQ mutations | `TAILQ_REMOVE` | 577 | 32 | 32/0/0/0 | 0/0 | 32/32 | `src/db/db.c:821` |
| TAILQ mutations | `TAILQ_INIT` | 518 | 21 | 21/0/0/0 | 1/0 | 21/21 | `src/db/db_method.c:224` |
| TAILQ mutations | `TAILQ_INSERT_TAIL` | 561 | 20 | 20/0/0/0 | 0/0 | 20/20 | `src/db/db_am.c:455` |
| TAILQ mutations | `TAILQ_INSERT_HEAD` | 549 | 10 | 10/0/0/0 | 0/0 | 10/10 | `src/db/db.c:511` |
| TAILQ mutations | `TAILQ_INSERT_AFTER` | 525 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/db/db.c:514` |
| TAILQ mutations | `TAILQ_INSERT_BEFORE` | 539 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/repmgr/repmgr_util.c:71` |
| TAILQ mutations | `TAILQ_CONCAT` | 496 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| TAILQ navigation | `TAILQ_FIRST` | 510 | 42 | 42/0/0/0 | 7/0 | 42/40 | `src/db/db.c:814` |
| TAILQ navigation | `TAILQ_FOREACH` | 512 | 17 | 17/0/0/0 | 0/0 | 17/17 | `src/db/db.c:480` |
| TAILQ navigation | `TAILQ_NEXT` | 573 | 10 | 10/0/0/0 | 18/0 | 10/10 | `src/db/db.c:1264` |
| TAILQ navigation | `TAILQ_EMPTY` | 508 | 7 | 7/0/0/0 | 1/0 | 7/5 | `src/repmgr/repmgr_method.c:627` |
| TAILQ navigation | `TAILQ_PREV` | 575 | 0 | 0/0/0/0 | 4/0 | 0/0 | `src/dbinc/db_am.h:255` B |
| TAILQ navigation | `TAILQ_LAST` | 571 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/queue.h:516` B |
| TAILQ navigation | `TAILQ_FOREACH_REVERSE` | 515 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

### Public C API

#### `src/db.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Compatibility APIs | `dbm_clearerr` | 2697 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:647` |
| Compatibility APIs | `dbm_close` | 2698 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:626` |
| Compatibility APIs | `dbm_delete` | 2699 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:469` |
| Compatibility APIs | `dbm_dirfno` | 2700 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:663` |
| Compatibility APIs | `dbm_error` | 2701 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:687` |
| Compatibility APIs | `dbm_fetch` | 2702 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:381` |
| Compatibility APIs | `dbm_firstkey` | 2703 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:489` |
| Compatibility APIs | `dbm_nextkey` | 2704 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:529` |
| Compatibility APIs | `dbm_open` | 2705 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:255` |
| Compatibility APIs | `dbm_pagfno` | 2706 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:675` |
| Compatibility APIs | `dbm_rdonly` | 2707 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:701` |
| Compatibility APIs | `dbm_store` | 2708 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:441` |
| Compatibility APIs | `dbminit` | 2724 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:353` |
| Compatibility APIs | `delete` | 2726 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:467` |
| Compatibility APIs | `fetch` | 2727  0/0 | 0/0 | `lang/tcl/tcl_compat.c:379` |
| Compatibility APIs | `hcreate` | 2745 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:73` |
| Compatibility APIs | `hsearch` | 2747 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:101` |
| Compatibility APIs | `nextkey` | 2729 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:523` |
| Compatibility APIs | `store` | 2730 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:428` |
| Log records and recovery | `DB_REDO` | 778 | 152 | 152/0/0/0 | 1/0 | 151/151 | `src/btree/bt_rec.c:209` |
| Log records and recovery | `DB_UNDO` | 777 | 121 | 121/0/0/0 | 0/0 | 121/121 | `src/btree/bt_rec.c:1102` |
| Log records and recovery | `LOG_DBT_SIZE` | 577 | 70 | 0/69/0/1 | 0/0 | 69/69 | `examples/c/ex_apprec/ex_apprec_auto.h:21` |
| Log records and recovery | `DB_SET_TXN_LSNP` | 544 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Public bulk buffers | `DB_MULTIPLE_NEXT` | 1810 | 33 | 13/0/0/20 | 0/0 | 13/7 | `src/btree/bt_compress.c:188` |
| Public bulk buffers | `DB_MULTIPLE_INIT` | 1806 | 26 | 16/0/0/10 | 0/0 | 16/12 | `src/btree/bt_compress.c:182` |
| Public bulk buffers | `DB_MULTIPLE_WRITE_INIT` | 1856 | 20 | 2/0/0/18 | 0/0 | 2/2 | `src/btree/bt_compress.c:1791` |
| Public bulk buffers | `DB_MULTIPLE_KEY_NEXT` | 1825 | 12 | 8/0/0/4 | 0/0 | 8/6 | `src/btree/bt_compress.c:166` |
| Public bulk buffers | `DB_MULTIPLE_WRITE_NEXT` | 1881 | 9 | 0/0/0/9 | 0/0 | 0/0 | `examples/c/ex_bulk.c:355` |
| Public bulk buffers | `DB_MULTIPLE_KEY_WRITE_NEXT` | 1915 | 8 | 0/0/0/8 | 0/0 | 0/0 | `examples/c/ex_bulk.c:364` |
| Public bulk buffers | `DB_MULTIPLE_RECNO_WRITE_INIT` | 1929 | 6 | 0/0/0/6 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:1200` |
| Public bulk buffers | `DB_MULTIPLE_RECNO_WRITE_NEXT` | 1955 | 6 | 0/0/0/6 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:1203` |
| Public bulk buffers | `DB_MULTIPLE_RECNO_NEXT` | 1841 | 5 | 4/0/0/1 | 0/0 | 4/4 | `src/db/db_am.c:568` |
| Public bulk buffers | `DB_MULTIPLE_KEY_RESERVE_NEXT` | 1892 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/btree/bt_compress.c:1792` |
| Public bulk buffers | `DB_MULTIPLE_RESERVE_NEXT` | 1864 | 2 | 2/0/0/0 | 1/0 | 2/2 | `src/btree/bt_compress.c:1845` |
| Public bulk buffers | `DB_MULTIPLE_RECNO_RESERVE_NEXT` | 1937 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/db.h:1958` B |

### Queue access method

#### `src/dbinc/qam.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Queue page I/O | `__qam_fput` | 196 | 31 | 31/0/0/0 | 0/0 | 31/31 | `src/db/db_vrfy.c:2583` |
| Queue page I/O | `__qam_fget` | 193 | 13 | 13/0/0/0 | 0/0 | 13/13 | `src/db/db_vrfy.c:2561` |
| Queue page I/O | `__qam_dirty` | 199 | 1 | 1/0/0/0 | 1/0 | 1/1 | `src/qam/qam.c:1031` |
| Record placement and ranges | `QAM_GET_RECORD` | 134 | 18 | 18/0/0/0 | 0/0 | 18/18 | `src/db/db_pr.c:619` |
| Record placement and ranges | `QAM_RECNO_PAGE` | 123 | 17 | 17/0/0/0 | 1/0 | 17/17 | `src/qam/qam.c:50` |
| Record placement and ranges | `QAM_BEFORE_FIRST` | 151 | 14 | 14/0/0/0 | 1/0 | 14/14 | `src/qam/qam.c:285` |
| Record placement and ranges | `QAM_AFTER_CURRENT` | 146 | 9 | 9/0/0/0 | 1/0 | 9/9 | `src/qam/qam.c:290` |
| Record placement and ranges | `QAM_INC_RECNO` | 169 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/qam/qam.c:281` |
| Record placement and ranges | `QAM_WAKEUP` | 158 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/qam/qam.c:317` |
| Record placement and ranges | `QAM_RECNO_PER_PAGE` | 121 | 3 | 3/0/0/0 | 2/0 | 3/3 | `src/db/db_pr.c:616` |
| Record placement and ranges | `QAM_PAGE_EXTENT` | 126 | 3 | 3/0/0/0 | 1/0 | 3/3 | `src/qam/qam_files.c:68` |
| Record placement and ranges  | 174 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/qam/qam.c:359` |
| Record placement and ranges | `QAM_RECNO_EXTENT` | 128 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/qam/qam_files.c:646` |
| Record placement and ranges | `QAM_RECNO_INDEX` | 130 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/qam/qam.c:59` |
| Record placement and ranges | `CALC_QAM_RECNO_PER_PAGE` | 116 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/qam/qam_open.c:229` |
| Record placement and ranges | `QAM_NOT_VALID` | 155 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/qam/qam.c:483` |
| Record placement and ranges | `QAM_OUTSIDE_QUEUE` | 141 | 0 | 0/0/0/0 | 2/0 | 0/0 | `src/dbinc/qam.h:148` B |

#### `src/qam/qam.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Queue locking | `DONT_NEED_LOCKS` | 27 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/qam/qam.c:895` |

#### `src/qam/qam_files.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Extent names | `QAM_EXNAME` | 19 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/qam/qam_files.c:260` |

#### `src/qam/qam_rec.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Queue recovery | `QAM_DIRTY` | 30 | 10 | 10/0/0/0 | 0/0 | 10/10 | `src/qam/qam_rec.c:374` |

### RFC experiments

#### `rfc/0001/test_adaptive.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 24 | 7 | 0/0/0/7 | 0/0 | 0/0 | `rfc/0001/test_adaptive.c:63` |

### Regions

#### `src/dbinc/region.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Panic and file checks | `PANIC_CHECK` | 314 | 10 | 10/0/0/0 | 3/0 | 10/10 | `src/db/db_iface.c:1898` |
| Panic and file checks | `PANIC_CHECK_RET` | 318 | 5 | 5/0/0/0 | 1/0 | 5/5 | `src/xa/xa.c:454` |
| Panic and file checks | `IS_DB_FILE` | 124 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/db/db_backup.c:351` |
| Panic and file checks | `PANIC_ISSET` | 310 | 2 | 2/0/0/0 | 2/0 | 2/2 | `src/env/env_open.c:468` |
| Region mapping | `R_ADDR` | 298 | 230 | 229/0/0/1 | 9/0 | 227/225 | `src/crypto/crypto.c:76` |
| Region mapping | `R_OFFSET` | 301 | 79 | 77/0/0/2 | 1/0 | 77/75 | `src/crypto/crypto.c:66` |

### Replication

#### `src/dbinc/rep.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| API mode | `APP_IS_REPMGR` | 946, 994 | 9 | 9/0/0/0 | 0/0 | 9/9 | `src/log/log_archive.c:300` |
| API mode | `APP_IS_BASEAPI` | 955, 999 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/rep/rep_method.c:168` |
| API mode | `APP_SET_REPMGR` | 963, 995 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/rep/rep_method.c:278` |
| API mode | `APP_SET_BASEAPI` | 975, 1000 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_method.c:1536` |
| Diagnostics | `RPRINT` | 159 | 160 | 160/0/0/0 | 2/0 | 159/156 | `src/rep/rep_backup.c:298` |
| Diagnostics | `VPRINT` | 164 | 67 | 67/0/0/0 | 0/0 | 66/66 | `src/rep/rep_backup.c:269` |
| Diagnostics | `REP_PRINT_MESSAGE` | 169 | 3 | 3/0/0/0 | 1/0 | 2/2 | `src/rep/rep_record.c:56` |
| Election and lockout | `CLR_RECOVERY_SETTINGS` | 604 | 8 | 8/0/0/0 | 0/0 | 8/8 | `src/rep/rep_method.c:2150` |
| Election and lockout | `ISSET_LOCKOUT_BDB` | 592 | 6 | 6/0/0/0 | 1/0 | 6/6 | `src/rep/rep_elect.c:350` |
| Election and lockout | `CLR_LOCKOUT_BDB` | 594 | 5 | 5/0/0/0 | 1/0 | 5/5 | `src/rep/rep_backup.c:1032` |
| Election and lockout | `IN_ELECTION` | 617 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/rep/rep_backup.c:821` |
| Election and lockouINIT` | 621 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/rep/rep_backup.c:1983` |
| Election and lockout | `IN_ELECTION_TALLY` | 618 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/rep/rep_elect.c:715` |
| Election and lockout | `ELECTION_MAJORITY` | 619 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_elect.c:126` |
| Election and lockout | `IS_REP_RECOVERING` | 610 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_record.c:368` |
| Region and event locks | `REP_SYSTEM_UNLOCK` | 218 | 119 | 118/0/0/1 | 4/0 | 118/117 | `src/rep/rep_backup.c:110` |
| Region and event locks | `REP_SYSTEM_LOCK` | 217 | 98 | 97/0/0/1 | 4/0 | 96/95 | `src/rep/rep_backup.c:108` |
| Region and event locks | `REP_EVENT_LOCK` | 225 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/rep/rep_elect.c:1203` |
| Region and event locks | `REP_EVENT_UNLOCK` | 226 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/rep/rep_elect.c:1208` |
| Replication state and dispatch | `IS_ENV_REPLICATED` | 646 | 45 | 45/0/0/0 | 1/0 | 45/45 | `src/db/db_iface.c:83` |
| Replication state and dispatch | `REPLICATION_WRAP` | 691 | 39 | 39/0/0/0 | 0/0 | 39/39 | `src/db/db_backup.c:39` |
| Replication state and dispatch | `IS_USING_LEASES` | 630 | 36 | 36/0/0/0 | 1/0 | 35/30 | `src/db/db_iface.c:649` |
| Replication state and dispatch | `IS_REP_CLIENT` | 625 | 24 | 24/0/0/0 | 7/0 | 24/20 | `src/common/db_err.c:701` |
| Replication state and dispatch | `IS_REP_MASTER` | 623 | 24 | 24/0/0/0 | 0/0 | 22/20 | `src/common/db_err.c:733` |
| Replication state and dispatch | `GET_CURINFO` | 718 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/rep/rep_backup.c:1637` |
| Replication state and dispatch | `IS_REP_STARTED` | 627 | 6 | 6/0/0/0 | 0/0 | 6/6 | `src/rep/rep_elect.c:68` |
| Replication state and dispatch | `SET_GEN` | 667 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/rep/rep_method.c:541` |
| Replication state and dispatch | `MASTER_UPDATE` | 651 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/rep/rep_record.c:651` |
| Replication state and dispatch | `IS_CLIENT_PGRECOVER` | 633 | 2 | 2/0/0/0 | 0/0 | 2/1 | `src/mp/mp_bh.c:317` |
| Replication state and dispatch | `IS_REP_FILE` | 36 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/db/db_backup.c:351` |
| Replication state and dispatch | `REP_MSG_REQ` | 101 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_record.c:358` |
| Replication state and dispatch | `REP_FLAGS_SET` | 642 | 0 | 0/0/0/0 | 1/0 | 0/0 | `src/dbinc/rep.h:646` B |

#### `src/rep/rep_backup.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Backup file list | `FIRST_FILE_PTR` | 36 | 6 | 6/0/0/0 | 0/0 | 6/5 | `src/rep/rep_backup.c:125` |

#### `src/rep/rep_elect.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Election predicates | `I_HAVE_WON` | 25 | 5 | 5/0/0/0 | 0/0 | 5/5 | `src/rep/rep_elect.c:509` |
| Election predicates | `IS_PHASE1_DONE` | 23 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_elect.c:409` |
| Election predicates | `SLEEPTIME` | 1219 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_elect.c:1242` |

#### `src/rep/rep_record.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Message role checks | `CLIENT_ONLY` | 43 | 11 | 11/0/0/0 | 0/0 | 10/10 | `src/rep/rep_record.c:548` |
| Message role checks | `ANYSITE` | 128 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/rep/rep_record.c:486` |
| Message role checks | `MASTER_ONLY` | 32 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_record.c:638` |

#### `src/rep/rep_stat.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Replication statistics | `PRINT_LOGQUEUED` | 28 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_stat.c:389` |
| Replication statistics | `PRINT_MAXPERMLSN` | 33 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_stat.c:367` |
| Replication statistics | `PRINT_MSGSRECOVER` | 41 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_stat.c:404` |
| Replication statistics | `PRINT_MSGSSENDFAILURES` | 47 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_stat.c:405` |
| Replication statistics | `PRINT_STARTUPCOMPLETE` | 52 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_tics | `PRINT_STATUS` | 60 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/rep/rep_stat.c:359` |

#### `src/rep/rep_util.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| LSN and time checks | `TIMESTAMP_CHECK` | 30 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/rep/rep_util.c:908` |
| LSN and time checks | `LSN_ARG` | 979 | 0 | 0/0/0/0 | 3/0 | 0/0 | `src/rep/rep_util.c:980` B |

### Replication manager

#### `src/dbinc/repmgr.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Manager mutex | `LOCK_MUTEX` | 731 | 79 | 79/0/0/0 | 0/0 | 79/79 | `src/repmgr/repmgr_elect.c:157` |
| Manager mutex | `UNLOCK_MUTEX` | 737 | 77 | 77/0/0/0 | 0/0 | 76/76 | `src/repmgr/repmgr_elect.c:159` |
| Message framing | `REPMGR_IOVECS_ALLOC_SZ` | 208 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/repmgr/repmgr_method.c:1841` |
| Message framing | `REPMGR_HDR1` | 616 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Message framing | `REPMGR_HDR2` | 617 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Site and connection state | `SITE_FROM_EID` | 433 | 63 | 63/0/0/0 | 0/0 | 63/62 | `src/repmgr/repmgr_method.c:120` |
| Site and connection state | `IS_VALID_EID` | 435 | 31 | 31/0/0/0 | 0/0 | 31/16 | `src/repmgr/repmgr_method.c:87` |
| Site and connection state | `FOR_EACH_REMOTE_SITE_INDEX` | 438 | 12 | 12/0/0/0 | 0/0 | 12/12 | `src/repmgr/repmgr_method.c:871` |
| Site and connection state | `IS_KNOWN_REMOTE_SITE` | 436 | 12 | 12/0/0/0 | 0/0 | 12/5 | `src/repmgr/repmgr_method.c:953` |
| Site and connection state | `IS_SUBORDINATE` | 693 | 10 | 10/0/0/0 | 0/0 | 10/8 | `src/repmgr/repmgr_method.c:209` |
| Site and connection state | `IS_READY_STATE` | 398 | 8 | 8/0/0/0 | 1/0 | 8/8 | `src/repmgr/repmgr_net.c:730` |
| Site and connection state | `EID_FROM_SITE` | 434 | 7 | 7/0/0/0 | 0/0 | 7/7 | `src/repmgr/repmgr_method.c:2599` |
| Site and connection state | `REPMGR_INITED` | 758 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/repmgr/repmgr_method.c:104` |
| Site and connection state | `RESERVED_MSG_TH` | 691 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/repmgr/repmgr_method.c:268` |
| Site and connection state | `SELECTOR_RUNNING` | 760 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/repmgr/repmgr_method.c:2640` |
| Site and connection state | `IS_DEFERRABLE` | 685 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/repmgr/repmgr_msg.c:76` |
| Site and connection state | `IS_PEER_POLICY` | 695 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/repmgr/repmgr_msg.c:452` |
| Socket I/O | `closesocket` | 754 | 11 | 9/0/0/2 | 0/0 | 7/7 | `src/repmgr/repmgr_net.c:115` |
| Socket I/O | `sendsocket` | 753 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/repmgr/repmgr_sel.c:1815` |

#### `src/repmgr/repmgr_msg.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Message status | `NEXT_STATUS` | 42 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/repmgr/repmgr_msg.c:882` |

#### `src/repmgr/repmgr_net.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Connection send | `SEND_ONE_CONNECTION` | 320 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/repmgr/repmgr_net.c:329` |

#### `src/repmgr/repmgr_sel.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Handshake checks | `ONLY_HANDSHAKE` | 35 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/repmgr/repmgr_sel.c:950` |

### Sequences

#### `src/sequence/sequence.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Sequence byte order | `SEQ_SWAP_OUT` | | 0/0 | 3/3 | `src/sequence/sequence.c:242` |
| Sequence byte order | `SEQ_SWAP_IN` | 37 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/sequence/sequence.c:295` |
| Sequence byte order | `SEQ_SWAP` | 28 | 1 | 1/0/0/0 | 2/0 | 1/1 | `src/sequence/sequence.c:311` |

### Tcl

#### `lang/tcl/tcl_db_pkg.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Tcl command helpers | `ADD_CONFIG_NAME` | 4342 | 11 | 0/0/0/11 | 0/0 | 0/0 | `lang/tcl/tcl_db_pkg.c:4372` |

#### `lang/tcl/tcl_internal.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Tcl command helpers | `GLOB_CHAR` | 35 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_internal.c:430` |

#### `lang/tcl/tcl_txn.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Tcl command helpers | `DO_PREPLIST` | 776 | 2 | 0/0/0/2 | 0/0 | 0/0 | `lang/tcl/tcl_txn.c:820` |

#### `src/dbinc/tcl_db.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Tcl flags and results | `MAKE_STAT_LIST` | 203 | 178 | 0/0/0/178 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:677` |
| Tcl flags and results | `MAKE_WSTAT_LIST` | 210 | 110 | 0/0/0/110 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:687` |
| Tcl flags and results | `IS_HELP` | 308 | 94 | 0/0/0/94 | 0/0 | 0/0 | `lang/tcl/tcl_compat.c:58` |
| Tcl flags and results | `NewStringObj` | 186 | 73 | 0/0/0/73 | 1/0 | 0/0 | `lang/tcl/tcl_db.c:272` |
| Tcl flags and results | `FLAG_CHECK` | 279 | 35 | 0/0/0/35 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:1061` |
| Tcl flags and results | `FLAG_CHECK2` | 293 | 16 | 0/0/0/16 | 0/0 | 0/0 | `lang/tcl/tcl_dbcursor.c:603` |
| Tcl flags and results | `MAKE_STAT_LSN` | 225 | 6 | 0/0/0/6 | 0/0 | 0/0 | `lang/tcl/tcl_rep.c:902` |
| Tcl flags and results | `MAKE_STAT_STRLIST` | 248 | 3 | 0/0/0/3 | 0/0 | 0/0 | `lang/tcl/tcl_mp.c:386` |
| Tcl flags and results | `MAKE_SITE_LIST` | 261 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_rep.c:1393` |
| Tcl object lookup | `NAME_TO_TXN` | 193 | 20 | 0/0/0/20 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:644` |
| Tcl object lookup | `NAME_TO_ENV` | 190 | 6 | 0/0/0/6 | 0/0 | 0/0 | `lang/tcl/tcl_db_pkg.c:1945` |
| Tcl object lookup | `NAME_TO_DB` | 188 | 4 | 0/0/0/4 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:3035` |
| Tcl object lookup | `NAME_TO_DBC` | 189 | 2 | 0/0/0/2 | 0/0 | 0/0 | `lang/tcl/tcl_db.c:3442` |
| Tcl object lookup | `NAME_TO_LOCK` | 191 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_lock.c:603` |
| Tcl object lookup | `NAME_TO_MP` | 192 | 1 | 0/0/0/1 | 0/0 | 0/0 | `lang/tcl/tcl_mp.c:792` |
| Tcl object lookup | `NAME_TO_SEQUENCE` | 194 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

### Tests and benchmarks

#### `test/backup/backup_direct.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK0` | 64 | 21 | 0/0/0/21 | 0/0 | 0/0 | `test/backup/backup_direct.c:118` |
| Test assertions and fixtures | `CHK` | 54 | 2 | 0/0/0/2 | 1/0 | 0/0 | `test/backup/backup_direct.c:114` |

#### `test/bench/bh_layout.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `P` | 25 | 14 | 0/0/0/14 | 0/0 | 0/0 | `test/bench/bh_layout.c:37` |

#### `test/bench/rdl_bench.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `PCT` | 239 | 3 | 0/0/0/3 | 0/0 | 0/dl_bench.c:252` |

#### `test/bench/rdl_count.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `CK` | 29 | 29 | 0/0/0/29 | 0/0 | 0/0 | `test/bench/rdl_count.c:71` |

#### `test/bench/rdl_where.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `CK` | 28 | 20 | 0/0/0/20 | 0/0 | 0/0 | `test/bench/rdl_where.c:83` |

#### `test/bench/scale_bench.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `PCT` | 151 | 5 | 0/0/0/5 | 0/0 | 0/0 | `test/bench/scale_bench.c:160` |

#### `test/bench/spin_hint_cost.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `RUN` | 26 | 5 | 0/0/0/5 | 0/0 | 0/0 | `test/bench/spin_hint_cost.c:44` |

#### `test/bench/ssi_abort_bench.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `IS_SSI_ABORT` | 224 | 10 | 0/0/0/10 | 0/0 | 0/0 | `test/bench/ssi_abort_bench.c:272` |

#### `test/bench/tproc_c.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `RETRY` | 265 | 16 | 0/0/0/16 | 0/0 | 0/0 | `test/bench/tproc_c.c:318` |

#### `test/bench/xe_tproc_c.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `BATCH_TICK` | 326 | 7 | 0/0/0/7 | 0/0 | 0/0 | `test/bench/xe_tproc_c.c:349` |
| Benchmark workload and measurement | `RECSZ` | 214 | 6 | 0/0/0/6 | 0/0 | 0/0 | `test/bench/xe_tproc_c.c:219` |

#### `test/bench/xe_tproc_h.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `TICK` | 218 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/bench/xe_tproc_h.c:249` |
| Benchmark workload and measurement | `RECSZ` | 153 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/bench/xe_tproc_h.c:158` |

#### `test/c/batch_diff.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 75 | 13 | 0/0/0/13 | 0/0 | 0/0 | `test/c/batch_diff.c:158` |
| Test assertions and fixtures | `DIE` | 85 | 12 | 0/0/0/12 | 0/0 | 0/0 | `test/c/batch_diff.c:235` |
| Test assertions and fixtures | `IS_LOCK_ABORT` | 433 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/c/batch_diff.c:489` |
| Test assertions and fixtures | `IS_SSI_ABORT` | 430 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/c/batch_diff.c:493` |
| Test assertions and fixtures | `PAIR` | 480 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/c/batch_diff.c:487` |

#### `test/c/common/test_util.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `TEST_ENVx` | 19 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `test/c/cov_api_surface.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK_OK` | 70 | 276 | 0/0/0/276 | 0/0 | 0/0 | `test/c/cov_api_surface.c:253` |
| Test assertions and fixtures | `CHK_FAILS` | 81 | 39 | 0/0/0/39 | 0/0 | 0/0 | `test/c/cov_api_surface.c:327` |
| Test assertions and fixtures | `C/0 | 0/0 | `test/c/cov_api_surface.c:256` |
| Test assertions and fixtures | `CHK_EQ` | 94 | 21 | 0/0/0/21 | 0/0 | 0/0 | `test/c/cov_api_surface.c:285` |

#### `test/c/cov_codecs.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `FAILF` | 58 | 20 | 0/0/0/20 | 0/0 | 0/0 | `test/c/cov_codecs.c:92` |

#### `test/c/cov_logrec_print.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK_OK` | 67 | 166 | 0/0/0/166 | 0/0 | 0/0 | `test/c/cov_logrec_print.c:141` |
| Test assertions and fixtures | `TRY` | 79 | 9 | 0/0/0/9 | 0/0 | 0/0 | `test/c/cov_logrec_print.c:210` |

#### `test/c/cov_oom_paths.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `NOTE` | 134 | 21 | 0/0/0/21 | 0/0 | 0/0 | `test/c/cov_oom_paths.c:155` |

#### `test/c/cov_rep_api.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK_OK` | 60 | 92 | 0/0/0/92 | 0/0 | 0/0 | `test/c/cov_rep_api.c:167` |
| Test assertions and fixtures | `CHK_FAILS` | 84 | 38 | 0/0/0/38 | 0/0 | 0/0 | `test/c/cov_rep_api.c:178` |
| Test assertions and fixtures | `CHK_EQ` | 97 | 26 | 0/0/0/26 | 0/0 | 0/0 | `test/c/cov_rep_api.c:170` |
| Test assertions and fixtures | `CHK_ERR` | 72 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `test/c/cutest/CuTest.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CuAssertTrue` | 98 | 242 | 0/0/0/242 | 2/0 | 0/0 | `test/c/suites/TestChannel.c:388` |
| Test assertions and fixtures | `CuAssert` | 97 | 145 | 0/0/0/145 | 0/0 | 0/0 | `test/c/suites/TestDbHotBackup.c:98` |
| Test assertions and fixtures | `SUITE_ADD_TEST` | 126 | 38 | 0/0/0/38 | 0/0 | 0/0 | `test/c/cutest/CuTests.c:73` |
| Test assertions and fixtures | `CU_ALLOC` | 20 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/c/cutest/CuTest.c:209` |
| Test assertions and fixtures | `CuAssertDblEquals` | 108 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertDblEquals_Msg` | 110 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertIntEquals` | 104 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertIntEquals_Msg` | 106 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertPtrEquals` | 112 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertPtrEquals_Msg` | 114 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertPtrNotNull` | 117 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertPtrNotNullMsg` | 119 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertStrEquals` | 100 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuAssertStrEquals_Msg` | 102 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Test assertions and fixtures | `CuFail` | 96 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `test/c/flag_misc.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `VERIFY_ARM` | 1810 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/c/flag_misc.c:1824` |

#### `test/c/lock_order_check.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CK` | 76 | 18 | 0/0/0/18 | 0/0 | 0/0 | `test/c/lock_order_check.c:105` |

#### `test/c/p2_align.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Local copies | `ALIGNP_INC` | 26 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/p2_align.c:32` |

#### `test/c/p3_align.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Local copies | `ALIGNP_INC` | 54 | 2 | 0/0/0/2 | 0/0 | 0/0 `test/c/p3_align.c:93` |

#### `test/c/suites/TestChannel.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 199 | 35 | 0/0/0/35 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:210` |
| Test assertions and fixtures | `ADD_TEST_DATA` | 1056 | 7 | 0/0/0/7 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:1062` |
| Thread primitives | `LOCK_MUTEX` | 98 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:578` |
| Thread primitives | `UNLOCK_MUTEX` | 105 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:583` |
| Thread primitives | `mutex_destroy` | 32 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:134` |
| Thread primitives | `mutex_init` | 29 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:129` |
| Thread primitives | `cond_init` | 34 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:133` |
| Thread primitives | `cond_wait` | 35 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:580` |
| Thread primitives | `cond_wake` | 36 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestChannel.c:820` |
| Thread primitives | `mutex_lock` | 30 | 0 | 0/0/0/0 | 1/0 | 0/0 | `test/c/suites/TestChannel.c:101` B |
| Thread primitives | `mutex_unlock` | 31 | 0 | 0/0/0/0 | 1/0 | 0/0 | `test/c/suites/TestChannel.c:108` B |

#### `test/c/suites/TestDbTuner.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test data generation | `random` | 29 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/c/suites/TestDbTuner.c:137` |

#### `test/c/suites/TestKeyExistErrorReturn.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Thread primitives | `mutex_init` | 31 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestKeyExistErrorReturn.c:89` |
| Thread primitives | `mutex_lock` | 32 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestKeyExistErrorReturn.c:124` |
| Thread primitives | `mutex_unlock` | 33 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestKeyExistErrorReturn.c:127` |
| Thread primitives | `thread_create` | 27 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestKeyExistErrorReturn.c:92` |
| Thread primitives | `thread_join` | 28 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/c/suites/TestKeyExistErrorReturn.c:95` |

#### `test/c/test_api_methods.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `E` | 19 | 16 | 0/0/0/16 | 0/0 | 0/0 | `test/c/test_api_methods.c:76` |
| Test assertions and fixtures | `F` | 27 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/c/test_api_methods.c:80` |

#### `test/cbmc/harness_dd_find.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Proof harness substitutes | `ISSET_MAP` | 45 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/cbmc/harness_dd_find.c:104` |
| Proof harness substitutes | `OR_MAP` | 46 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/cbmc/harness_dd_find.c:109` |

#### `test/cbmc/harness_getlong.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Proof harness substitutes | `DB_STR_A` | 95 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Proof harness substitutes | `__os_get_errno` | 94 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Proof harness substitutes | `__os_set_errno` | 93 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Proof harness substitutes | `fprintf` | 47 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Proof harness substitutes | `strerror` | 48 | 0 | 0/0/est/cbmc/harness_okitem.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Proof harness substitutes | `TYPE` | 121 | 11 | 0/0/0/11 | 0/0 | 0/0 | `test/cbmc/harness_okitem.c:210` |
| Proof harness substitutes | `B_TYPE` | 92 | 5 | 0/0/0/5 | 0/0 | 0/0 | `test/cbmc/harness_okitem.c:253` |
| Proof harness substitutes | `SSZA` | 102 | 3 | 0/0/0/3 | 1/0 | 0/0 | `test/cbmc/harness_okitem.c:250` |
| Proof harness substitutes | `HPAGE_PTYPE` | 163, 165 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/cbmc/harness_okitem.c:241` |
| Proof harness substitutes | `NUM_ENT` | 120 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/cbmc/harness_okitem.c:223` |
| Proof harness substitutes | `P_INP` | 133 | 2 | 0/0/0/2 | 1/0 | 0/0 | `test/cbmc/harness_okitem.c:208` |
| Proof harness substitutes | `GET_BKEYDATA` | 152 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/cbmc/harness_okitem.c:252` |
| Proof harness substitutes | `HKEYDATA_SIZE` | 167 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/cbmc/harness_okitem.c:244` |
| Proof harness substitutes | `HEAP_HIGHINDX` | 189 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/cbmc/harness_okitem.c:211` |
| Proof harness substitutes | `DB_ALIGN` | 103 | 0 | 0/0/0/0 | 1/0 | 0/0 | `test/cbmc/harness_okitem.c:153` B |
| Proof harness substitutes | `P_ENTRY` | 138 | 0 | 0/0/0/0 | 1/0 | 0/0 | `test/cbmc/harness_okitem.c:152` B |
| Proof harness substitutes | `P_TO_UINT16` | 101 | 0 | 0/0/0/0 | 1/0 | 0/0 | `test/cbmc/harness_okitem.c:102` B |

#### `test/db/compact_subdb_remove.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 39 | 9 | 0/0/0/9 | 0/0 | 0/0 | `test/db/compact_subdb_remove.c:83` |

#### `test/db/hash_unsorted_cmp.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK0` | 79 | 12 | 0/0/0/12 | 0/0 | 0/0 | `test/db/hash_unsorted_cmp.c:178` |
| Test assertions and fixtures | `CHKEQ` | 89 | 5 | 0/0/0/5 | 0/0 | 0/0 | `test/db/hash_unsorted_cmp.c:371` |

#### `test/db/lock_priority_nullderef.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 34 | 5 | 0/0/0/5 | 0/0 | 0/0 | `test/db/lock_priority_nullderef.c:76` |

#### `test/db/lock_stripe_exhaustion.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 56 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/db/lock_stripe_exhaustion.c:106` |

#### `test/db/log_emfile_nopanic.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 44 | 9 | 0/0/0/9 | 0/0 | 0/0 | `test/db/log_emfile_nopanic.c:104` |

#### `test/db/null_method_slots.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 33 | 9 | 0/0/0/9 | 0/0 | 0/0 | `test/db/null_method_slots.c:76` |

#### `test/db/qam_extent_vrfy.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 48 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/db/qam_extent_vrfy.c:203` |

#### `test/db/qam_readpath_bound.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 62 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/db/qam_readpath_bound.c:211` |

#### `test/db/recd_compact.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK0` | 46 | 19 | 0/0/0/19 | 0/0 | 0/0 | `test/db/recd_compact.c:100` |

#### `test/db/recd_handlers.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK` | 72 | 55 | 0/0/0/55 0/0 | 0/0 | `test/db/recd_handlers.c:139` |
| Test assertions and fixtures | `CHK_OK` | 83 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `test/db/recover_foreign_file.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 39 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/db/recover_foreign_file.c:164` |

#### `test/db/rep_cmpvote_order.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Local copies | `ZERO_LSN` | 74 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/db/rep_cmpvote_order.c:128` |
| Local copies | `LOG_COMPARE` | 70 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/db/rep_cmpvote_order.c:100` |
| Local copies | `RPRINT` | 80 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/db/rep_cmpvote_order.c:247` |

#### `test/db/truncate_subdb.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CK` | 33 | 8 | 0/0/0/8 | 0/0 | 0/0 | `test/db/truncate_subdb.c:124` |

#### `test/db/txn_remevent_leak.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHECK` | 44 | 17 | 0/0/0/17 | 0/0 | 0/0 | `test/db/txn_remevent_leak.c:149` |

#### `test/isolation/test_ssi_cycle.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `ADD_EDGE` | 637 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/isolation/test_ssi_cycle.c:651` |

#### `test/micro/source/b_latch.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `ENV_ARG` | 30, 32 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/micro/source/b_latch.c:64` |

#### `test/micro/source/b_util.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `OS_EXISTS` | 62, 64 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/micro/source/b_util.c:74` |

#### `test/micro/source/b_workload.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `GET_KEY_NEXT` | 27 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/micro/source/b_workload.c:288` |
| Benchmark workload and measurement | `INIT_KEY` | 14 | 3 | 0/0/0/3 | 0/0 | 0/0 | `test/micro/source/b_workload.c:274` |
| Benchmark workload and measurement | `BENCH_Q_TAIL_INSERT` | 74 | 2 | 0/0/0/2 | 0/0 | 0/0 | `test/micro/source/b_workload.c:289` |
| Benchmark workload and measurement | `BENCH_Q_POP` | 87 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/micro/source/b_workload.c:307` |
| Benchmark workload and measurement | `BENCH_Q_POP_PUSH` | 105 | 1 | 0/0/0/1 | 0/0 | 0/0 | `test/micro/source/b_workload.c:298` |
| Benchmark workload and measurement | `M_32_SWAP` | 51 | 0 | 0/0/0/0 | 1/0 | 0/0 | `test/micro/source/b_workload.h:33` B |

#### `test/micro/source/bench.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Benchmark workload and measurement | `DB_BENCH_ASSERT` | 35 | 230 | 0/0/0/230 | 3/0 | 0/0 | `test/micro/source/b_curalloc.c:36` |
| Benchmark workload and measurement | `TIMER_DISPLAY` | 80 | 13 | 0/0/0/13 | 0/0 | 0/0 | `test/micro/source/b_curalloc.c:54` |
| Benchmark workload and measurement | `TIMER_GET` | 75 | 4 | 0/0/0/4 | 0/0 | 0/0 | `test/micro/source/b_workload.c:314` |
| Benchmark workload and 87 | 1 | 0/0/0/1 | 1/0 | 0/0 | `test/micro/source/b_workload.c:236` |
| Benchmark workload and measurement | `SET_TIMER_FROM_GETRUSAGE` | 60 | 0 | 0/0/0/0 | 2/0 | 0/0 | `test/micro/source/bench.h:68` B |

#### `test/os/os_aio_direct.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK_OK` | 46 | 28 | 0/0/0/28 | 0/0 | 0/0 | `test/os/os_aio_direct.c:149` |

#### `test/pbt/pbt_common.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `PBT_CHECK` | 48 | 88 | 0/0/0/88 | 0/0 | 0/0 | `test/pbt/pbt_byteswap.c:50` |
| Test assertions and fixtures | `PBT_MAIN` | 108, 148 | 13 | 0/0/0/13 | 0/0 | 0/0 | `test/pbt/pbt_byteswap.c:177` |

#### `test/sim/sim_buggify.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Simulation hooks | `DB_BUGGIFY` | 77 | 9 | 9/0/0/0 | 0/0 | 0/0 | `src/btree/bt_put.c:664` |

#### `test/sim/sim_fault.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Simulation hooks | `DB_SIM_BUGGIFY` | 155 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

#### `test/sim/sim_inject.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Simulation hooks | `DB_DST_BUG` | 129, 131 | 0 | 0/0/0/0 | 0/15 | 0/0 | `src/db/db_rec.c:268` P |

#### `test/sim/sim_scenario.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Simulation hooks | `SIM_CRASH_EXIT` | 203 | 28 | 0/0/0/28 | 0/0 | 0/0 | `test/sim/test_sim_abort_atomic.c:108` |

#### `test/sim/test_sim_rng.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Checks | `CHECK` | 34 | 8 | 0/0/0/8 | 0/0 | 0/0 | `test/sim/test_sim_rng.c:63` |

#### `test/xa/xa_direct.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Test assertions and fixtures | `CHK` | 52 | 26 | 0/0/0/26 | 1/0 | 0/0 | `test/xa/xa_direct.c:157` |
| Test assertions and fixtures | `CHK_OK` | 62 | 5 | 0/0/0/5 | 0/0 | 0/0 | `test/xa/xa_direct.c:170` |

### Tooling

#### `tools/cocci/bdb_defs.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Parser stubs | `CIRCLEQ_ENTRY` | 116 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Parser stubs | `CIRCLEQ_HEAD` | 110 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Parser stubs | `LIST_ENTRY` | 90 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Parser stubs | `LIST_HEAD` | 85 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Parser stubs | `SH_LIST_HEAD` | 60 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Parser stubs | `SH_TAILQ_HEAD` | 48 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Parser stubs | `TAILQ_ENTRY` | 103 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |
| Parser stubs | `TAILQ_HEAD` | 96 | 0 | 0/0/0/0 | 0/0 | 0/0 | — |

### Transactions

#### `src/dbinc/txn.h`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Snapshot visibility | `TXN_SI_PAST_CHECK` | 160 | 3 | 3/0/0/0 | 0/0 | 3/3 | `src/lock/lock.c:917` |
| Snapshot visibility | `TXN_SI_CONCURRENT` | 302 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/lock/lock.c:890` |
| Transaction locks | `TXN_SYSTEM_UNLOCK` | 225 | 37 | 37/0/0/0 | 0/0 | 37/37 | `src/env/env_method.c:745` |
| Transaction locks | `TXN_SYSTEM_LOCK` | 223 | 29 | 29/0/0/0 | 0/0 | 29/29 | `src/env/env_method.c:742` |

#### `src/txn/txn.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Transaction logging and tests | `SSI_CRASH_POINT` | 87, 89 | 4 | 4/0/0/0 | 0/0 | 4/4 | `src/txn/txn.c:824` |
| Transaction logging and tests | `LOG_FLAGS` | 92 | 2 | 2/0/0/0 | 0/0 | 2/2 | `src/txn/txn.c:947` |

#### `src/txn/txn_util.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|traversal | `TXN_TOP_PARENT` | 42 | 1 | 1/0/0/0 | 0/0 | 1/1 | `src/txn/txn_util.c:65` |

### Utilities

#### `util/db_load.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Input parsing | `G` | 53 | 50 | 0/0/0/50 | 1/0 | 0/0 | `util/db_load.c:301` |
| Input parsing | `DIGITIZE` | 1109 | 3 | 0/0/0/3 | 0/0 | 0/0 | `util/db_load.c:1226` |
| Input parsing | `NUMBER` | 698 | 0 | 0/0/0/0 | 8/0 | 0/0 | `util/db_load.c:718` B |
| Input parsing | `FLAG` | 681 | 0 | 0/0/0/0 | 5/0 | 0/0 | `util/db_load.c:719` B |
| Input parsing | `STRING` | 705 | 0 | 0/0/0/0 | 1/0 | 0/0 | `util/db_load.c:729` B |

#### `util/db_recover.c`

| Purpose | Macro | Defined at | Direct | L/H/O/X | B/P | D/R | Example |
|---|---|---|---|---|---|---|---|
| Input parsing | `ATOI2` | 184 | 8 | 0/0/0/8 | 0/0 | 0/0 | `util/db_recover.c:241` |

