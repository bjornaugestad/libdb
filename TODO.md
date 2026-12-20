# libdb TODO

Repository: bjornaugestad/libdb
Development branch: lts
Source baseline: 18dd0e6796e619cbe02d11bfd30c7807d24a6972
Decomposition starting point: 68eee2b129bcb8852fbcc282f7fdc1318da98e82
Updated: 2026-12-20

Read AGENTS.md, MANIFEST.md and
[rfc/0016-type-and-header-decomposition.md](rfc/0016-type-and-header-decomposition.md).
This TODO replaces the old priority order in MANIFEST.md; the manifest
remains the record of scope, historical evidence and invariants.
Do not change release policy, release branches, tags or backport policy.
Resolve the current lts tip before every patch; the maintainer may have
additional local changes.

## Objective

Decompose libdb into small, self-contained C modules without losing database
features. Each independently used named struct has one name, one owning
header and one associated implementation file. Remove struct typedef
aliases, broad forward-declaration lists, accidental transitive includes
and function-like megamacros. Keep declarations close to their use.

The work is deliberately split into structural refactoring and correctness
changes. Do not combine the two unless a dependency makes that unavoidable
and the reason is documented.

## Current state and next patch order

The source baseline above contains 39 commits after the decomposition
starting point. Code completion below means the change is present in the
repository, not that every build or regression gate has passed.

| Measure | Starting point | Current source |
| --- | ---: | ---: |
| src/db.h lines | 2731 | 1459 |
| src/db_int.h lines | 733 | 669 |
| Struct typedef aliases in db_forwards.h | 54 | 43 |

The maintainer is running the full build/test/sanitizer matrix at
18dd0e67. Results are pending; do not describe TSan or the full matrix
as clean. The new TestLeaseTableResize test is committed, but its
outcome has not yet been recorded here.

Next:

1. Collect the current matrix and clean up actual build/test/sanitizer
   failures first. Preserve exact reports and compiler versions.
2. Finish the narrow replication correctness issues described in section 7.
   Prioritize transaction boundaries, error propagation and lock ownership
   over renaming replication handles while those bugs are unresolved.
3. Resume low-dependency type extraction (section 4), preferably the
   remaining small public records and statistics types. Finish the
   standalone/public-install checks in parallel with extraction.
4. Continue deeper decomposition only after an inventory of complete-type
   dependencies and explicit ownership. Remove unnecessary includes after
   each extraction, rather than accumulating a new umbrella.

## 0. Establish a baseline and build gates

- [ ] Record the full GCC/Clang debug, release, asan, ubsan, lsan, tsan
  and combined san matrix at 18dd0e67 (maintainer run in progress).
  Record per-configuration exit status, compiler versions, warnings,
  failing tests and sanitizer summaries. Rerun independently as
  necessary; no stale passing counts or claims of clean TSan.
- [x] Makefile provides separate compiler/mode build trees, compiler-specific
  check targets and sanitizer-symbol checks for ASan, UBSan and TSan.
- [x] Clang builds generate a compilation database from -MJ fragments;
  Makefile retains ccache for GCC.
- [ ] Confirm sanitizer diagnostics cause a failing make check, including
  worker-thread assertions and recoverable UBSan reports. Record
  unsupported sanitizer environments explicitly.
- [ ] Record public exported symbols and representative struct sizes,
  alignments and field offsets. Cover shared regions, pages, log records,
  API handles, mutex/buffer structures and conditional layouts.
- [ ] Establish on-disk/log/recovery and actual multi-process regression
  checks, including opening a database created before extraction, crash
  recovery and concurrent access via independent processes.
- [ ] Add `make check-headers`: compile every extracted, self-contained
  C header as the first and only project include, with its supported
  feature configuration. Test installed public headers separately,
  including C++ consumers if the existing public API supports them.
- [x] Makefile now has PUBLIC_HEADERS and installs the listed dbinc headers
  alongside src/db.h and libdb.a.
- [ ] Verify the installed public dependency closure from a staging prefix;
  compile/link a small consumer outside the source tree, with C++ checks
  where supported. Extend PUBLIC_HEADERS for each public extraction.
- [ ] Measure header fan-out using the existing -MMD dependency files;
  record translation-unit count and rebuild time for db.h, db_int.h,
  rep.h, mp.h and db_page.h. Re-measure after each milestone.
- [ ] Audit -DDEBUG=1 versus NDEBUG in Makefile and all active source.
  Standardize assertion-related debug conditionals on NDEBUG; retain
  independent diagnostic/configuration switches when necessary.
- [x] TestChannel.c msg_disp2() initializes ret (verified in current source).
- [ ] Fix the remaining straightforward baseline issues: src/xa/xa.c
  corrupted_env() can use an uninitialized home when get_home returns a
  NULL path; src/os/os_open.c still has misleading indentation;
  src/os/os_rpath.c still returns char * from a const char * input.
  Check callers and contracts before changing the last signature.

## 1. Leaf headers: types and constants

- [x] src/dbinc/db_types.h exists, includes its own standard headers,
  and owns db_size_t, db_ssize_t, db_seq_t, db_threadid_t, db_pgno_t,
  db_indx_t, db_recno_t, db_mutex_t, db_timeout_t and roff_t, plus the
  lock mode, request and status enums.
- [x] src/dbinc/db_limits.h contains the relocated independent storage,
  time, flag, limit and other compile-time constants.
- [x] Follow the standard-header naming convention: error codes live in
  db_errno.h, version information in db_version.h, not db_limits.h.
  These leaf headers are included from db.h during migration.
- [ ] Inventory remaining scalar typedefs and independent enums in db.h,
  db_int.h, dbinc/*, dbinc_auto/* and active test/binding headers.
  Keep domain aliases such as db_pgno_t; review redundant standard-type
  aliases separately. Preserve widths, signedness, alignment and units.
- [ ] Continue moving remaining independent named compile-time constants
  to db_limits.h (including constants still in individual public types).
  Keep error codes in db_errno.h, version constants in db_version.h,
  enum enumerators with their type, feature switches in configuration,
  and sizeof/offsetof-dependent expressions with their owning type.
  Preserve preprocessor and integer constant expressions.
- [ ] Ensure leaf headers depend only on necessary standard headers.
  No struct aliases, object-dependent callbacks or generated queues
  in db_types.h. No dependency from db_limits.h to an object header.
- [ ] Make consumers explicitly include the leaf headers they need;
  retain migration shims only while necessary.
- [ ] Validate constant values, typedef widths and enum values against
  the starting point. Test all four foundation headers individually.

## 2. Extract general-purpose functions and unblock type analysis

- [ ] Inventory non-object functions in db_int.h and other umbrella
  headers. Give each coherent family a dedicated header/source pair:
  flags, alignment, byte order, clock/time and numeric helpers.
  Retain existing suitable modules (e.g. clock.h, db_swap.h) rather
  than creating parallel implementations. Do not create a new util.h
  dumping ground.
- [ ] Move ordinary function definitions out of large headers. Prefer
  normal C functions; permit a small, typed static inline in its owning
  header only for a justified hot-path or language requirement.
- [ ] Eliminate macros generating types first: remaining LIST/STAILQ/
  SH_LIST/SH_TAILQ families and macro-generated hash heads. Inventory
  every concrete queue type; retain node/head layout, relative-offset
  arithmetic, empty-list sentinels and shared-region semantics.
- [ ] Remove macros that capture caller locals or hide return/goto/
  break/continue. Expand control flow explicitly at call sites; typed
  helpers return status. Preserve evaluation count, short-circuiting,
  cleanup, callback ordering and locking.
- [ ] Replace state-changing macros and member-access macros with typed
  operations. Compile-time-only macros (include guards, fixed constants,
  offsetof-based expressions, feature conditions) are not runtime helpers.
- [ ] Finish REC_FGET, REC_DIRTY and recovery alias cleanup separately.
  Preserve ownership, pin/unpin, dirtying, error paths and return codes.
- [x] HAVE_STATISTICS is no longer defined in the active db_config.h.
- [ ] Finish removing dead HAVE_STATISTICS conditionals, STAT/STAT_*
  macro machinery and unused state. Audit live statistics separately:
  some public counters and synchronization still have consumers.
  Do not remove features or change API/region layouts silently.
- [ ] Remove obsolete configuration branches only with explicit feature
  decisions. Do not remove access methods, transactions, XA or Tcl as
  a side effect of portability cleanup.
- [ ] Preserve checked-in generated headers/sources as authoritative;
  audit legacy templates and validation/binding consumers. No regeneration.

## 3. Inventory types and their dependencies

- [ ] Build a read-only inventory from the actual clang compilation
  database. For each struct: canonical tag, aliases, definition, owners,
  by-value members, pointer members, API declarations, functions that
  dereference it, macro-generated uses and configuration guards.
- [ ] Classify storage/lifetime: public handle, process-private object,
  shared region, disk page/log record, wire record, local aggregate.
- [ ] Model complete-type dependencies separately from pointer-only
  dependencies; identify cycles and strongly connected components.
  Topologically order the complete-type graph. A text search alone
  cannot establish completeness; use compiler/AST evidence.
- [ ] Choose one native tag for every independently used struct and a
  matching .h/.c pair. Resolve name conflicts (public DB_ENV versus
  private ENV, DB_REP versus REP); do not merge distinct types.
- [ ] Track generated log argument records, named nested structs,
  anonymous/local aggregates, unions and callbacks explicitly. Keep
  truly implementation-local aggregates local; document the exception.
- [x] Initial extraction inventory recorded in section 4.
- [ ] Keep the inventory current, including actual files and unresolved
  type dependencies; do not count renames as completed extraction.

## 4. Leaf and small-type extraction

These owning headers and associated implementation files exist at the
current baseline. The canonical names below are native struct tags
(no struct typedef aliases). An include-only .c for a data record is
intentional, not an invitation to invent dummy functions.

| Status | Canonical type(s) | Owning file pair(s) |
| --- | --- | --- |
| Extracted | db_lsn, db_dbt | dbinc/db_lsn.h + db/db_lsn.c; dbinc/db_dbt.h + db/db_dbt.c |
| Extracted | db_msgbuf | dbinc/db_msgbuf.h + db/db_msgbuf.c |
| Extracted | db_btree_stat, db_hash_stat, db_heap_stat, db_queue_stat | Each dbinc/<type>.h + db/<type>.c |
| Extracted | db_log_stat, db_mpool_stat, db_mpool_fstat | Each dbinc/<type>.h + db/<type>.c |
| Extracted | db_rep_stat, db_repmgr_stat, db_sequence_stat | Each dbinc/<type>.h + db/<type>.c |
| Extracted | db_lock, db_lock_ilock, db_lockreq, db_lock_stat, db_lock_hstat, db_lock_pstat | Each dbinc/<type>.h + db/<type>.c |
| Extracted | db_heap_rid, db_key_range, db_txn_token | Each dbinc/<type>.h + db/<type>.c |
| Extracted | db_compact | dbinc/db_compact.h + db/db_compact.c |
| Extracted | db_log_cursor | dbinc/db_log_cursor.h + log/db_log_cursor.c |

Paths in the table are relative to src/. For the types extracted from
db.h, the canonical definitions now live outside that umbrella.
db.h still includes the public headers for compatibility during migration.

- [x] Complete the LSN and DBT definition/alias migration; bulk DBT
  operations are real functions declared in db_dbt.h.
- [ ] Add focused LSN and DBT tests: ordering, sentinel values, empty
  inputs, ownership, bulk iteration/reservation and buffer alignment.
- [ ] Verify all extracted headers as the first and only project include
  and test their associated C modules. Check Makefile, installation,
  type-dependent constants, layout and consumer includes.
- [ ] Finish db_msgbuf standalone contract and focused lifecycle/format
  tests; review ownership, const correctness and allocation failures.
- [ ] Extract DB_BACKUP (currently in db_env.h). Keep it distinct from ENV.
- [ ] Next small candidates still defined in db.h: db_txn_stat,
  DB_PREPLIST, DB_TXN_ACTIVE, DB_REPMGR_SITE, DB_REPMGR_CONN_ERR,
  DB_SEQ_RECORD and DB_LOG_VERIFY_CONFIG. Select the actual dependency
  order; migrate aliases and member use together. db_mutex_stat and
  related mutex types need an ownership/layout review.
- [ ] Inventory remaining db.h enums, log record specs, recovery
  convenience macros and pointer-only declarations. Migrate them to
  their proper owners instead of pulling the whole public umbrella in.
- [ ] Keep public db.h as a temporary public-only umbrella; remove
  each obsolete db_forwards.h entry when its canonical type lands.
- [ ] Continue one type/family per reviewable patch; do not merge or
  duplicate definitions, change persisted representations or move
  cross-subsystem algorithms unnecessarily.

## 5. Vertical decomposition of remaining subsystems

- [ ] Derive a subsystem work order from real dependencies rather than
  assume a fixed order. Likely candidates: page/log/region, lock, txn,
  memory pool, access methods and replication.
- [ ] For each subsystem, split one struct at a time, move its natural
  operations/prototypes, remove aliases, and reduce consumer includes.
  Cross-subsystem algorithms need not all be moved into the type's .c.
- [ ] Extract DB/DBC/DBC_INTERNAL and public/private environment
  objects once their dependencies are explicit. Do not merge public
  and private handles or change callback tables during extraction.
- [ ] Remove individual obsolete entries from db_forwards.h with each
  type migration; ultimately delete the central header. Where C requires
  a pointer-only local tag declaration, document/use the minimal one.
- [ ] Reduce db_int.h to a temporary migration umbrella, then remove
  its includes one translation unit at a time. Add direct standard and
  project includes; forbid new dependencies on db_int.h.
- [ ] Preserve the public db.h include entry point, unless the maintainer
  explicitly changes it; make it a public-only umbrella. No internal
  source should need it simply for a single unrelated type.
- [ ] Delete db_int.h and obsolete shims when no active code, tests,
  bindings, installation rule or validation tool depends on them.
- [ ] Enforce self-contained headers, no circular includes, no struct
  typedef aliases, no runtime megamacros and no new umbrella coupling.
  Repeat the baseline audit and measure header fan-out/rebuild reduction.

## 6. Assertions, ownership and code cleanup (separate commits)

- [ ] Declare variables near first use; combine declarations and
  initialization where safe and minimize scope. AST coverage is a
  discovery aid, not proof that proposed edits preserve semantics.
- [ ] Treat internal pointer parameters as non-NULL by default. Search
  explicit NULL callers and actual pointer flow; add asserts for
  verified or testable invariants. Document genuinely optional inputs.
  Do not remove necessary error handling or rely on debug asserts for
  validating external data, resource failures or runtime side effects.
- [ ] Audit __env_panic_set/__env_panic and legitimate partially
  initialized environment paths. Identify the REGENV.panic race
  separately from NULL contract changes; shared magic/panic access
  must be synchronized with an explicit protocol.
- [ ] Move DB_ASSERT toward standard assertions where feasible,
  preserving db_env_set_func_assert(), DB_GLOBAL(j_assert), diagnostics
  and any callbacks that return until the contract is explicitly changed.
- [ ] BH flags: convert direct reads and f16_* users to object-specific
  operations; preserve uint16_t masks, whole-word assignment semantics,
  all-bits IS_DIRTY tests, generation updates and fences.
- [ ] Review flag owners (DBC, DB flags/flags2, DB_ENV, REP, HEAPHDR,
  QAM, ENV, backup, file handle, mutex). Distinguish local scalar flags
  from object state. Avoid generic void-pointer APIs; use semantic
  operations for multi-field invariants.
- [ ] Retire redundant flag helper families and reserved identifiers
  after callers are gone; consider unique member prefixes only as
  separate renames. Audit offsetof and tools.
- [ ] Remove redundant macro-parentheses in ordinary expressions,
  unused variables/assignments and unnecessary arguments. Preserve
  required callback signatures and side effects.
- [ ] Audit remaining K&R declarations, callback types, format strings,
  const and alignment warnings. Fix causes, not suppressions; alignment
  changes must preserve persisted layout.
- [ ] Revisit env_config.c __config_scan, lock_alloc.incl specialization,
  unsigned bt_split flags, mp_fput/txn signed counter comparisons,
  and unused partition/hash/mpool/tuner state. Re-audit current source
  rather than apply stale line numbers.
- [ ] Enable -Wconversion/-Wsign-conversion after triage; use -Werror
  once supported configurations are clean.
- [ ] Audit remaining Linux/POSIX conditionals, signal state and sigaction,
  architecture selection, _XPG4_2/NDBM remnants, old dist/RELEASE/tools
  references and legacy templates after confirming actual consumers.
- [ ] Review apparently accidental tracked artifacts added since the
  starting point: src/btree/.bt_split.c.swp, src/dbreg/cscope.out and
  src/dbinc/x. Remove only after maintainer review; update ignore rules
  as appropriate.

## 7. Correctness backlog (not part of mechanical extraction)

The rep_flags atomic conversion and gmdb_dirty atomic exchange are
committed (900351cf and 68eee2b1). Recent correctness patches:

- 158a5b2f: initialization and recovery error paths, including GMDB key
  marshalling, election wait/retry handling, legacy recovery paths.
- 4554985e: explicit membership rollback before first-phase commit,
  restore under the repmgr mutex, propagate abort/site-count failures
  and preserve the actual GMDB close error code.
- 18dd0e67: failure-safe lease table replacement and site-count update
  under the replication region mutex; error propagation in startup
  and membership refresh; publish refreshed membership version only
  after successful application; regression test for resize failure.

These changes are present in source. No full clean sanitizer result
is established here.

Immediate replication follow-up:

- [ ] Review incr_gm_version() and finish_gmdb_update() in repmgr_msg.c.
  The in-memory membership version is advanced before transaction
  commit; determine how to publish on successful commit without
  exposing a version/status mismatch during retries or message sends.
- [ ] Audit resolve_limbo_int(): limbo_victim is cleared before secondary
  finish_gmdb_update() succeeds. Preserve pending work if that phase
  fails. Verify the already-committed primary-phase error/retry path,
  including final site-count allocation failures.
- [ ] Review __db_txn_auto_resolve() callers and setup/cleanup_gmdb_op()
  for failure precedence, fatal abort results and mutex/API lockout
  cleanup. Preserve DB_RUNRECOVERY; never blindly retry a failed
  rollback or roll back a committed transaction.
- [ ] Revisit __repmgr_refresh_membership(): errors can leave partial
  changes before the new version is published. Make retry semantics
  explicit and audit checked marshal/unmarshal return values.
- [ ] Audit lease grant validity, table lifetime across role changes and
  same-size reconfiguration. Replacement temporarily requires memory
  for both tables; measure impact before optimizing. Do not reuse an
  old lease or change quorum/lease timing semantics to save allocation.
- [ ] Add targeted tests that exercise the actual error paths, not just
  the successful TestChannel scenario. Verify region/shared-memory
  behavior, lock order and no hidden mutex return paths.

Longer-running correctness audits:

- [ ] Replication: reproduce rep_master_id race; audit rep_gen, rep_mgen,
  rep_sync_state, elect_flags, lockout_flags, membership versions,
  have_gmdb, event publication and multi-field invariants. Establish
  lock ownership/order and do not merely atomize adjacent fields.
- [ ] Audit surviving statistics, snapshot/clear and atomic counters
  (including log queues, election times, repmgr state). Never memcpy or
  memset live atomics; preserve semantics of max/live counters.
- [ ] Mpool: audit BH.gen/wired, optimistic reads, lifetime, shared/
  exclusive page access, generation wraparound/ABA and publication.
  Fences alone do not make ordinary unsynchronized C accesses valid.
- [ ] Audit nreg/nbuckets/pages, put_counter, priority, deadfile,
  file_written, no_backing_file, unlink_on_close, I/O state and counts.
- [ ] Mutexes: audit recycler, pid/tid, owner death/failchk, timeout,
  identity/allocation/stride, process sharing, alignment, atomic resets
  and publication. Preserve identity separately from lock mechanics.
- [ ] Benchmark pthread mutexes/rwlocks versus custom TAS/hybrid using
  thread-private and process-shared tests, uncontended/contended locks,
  CPU use, tail latency and database throughput. Review SELF_BLOCK and
  lock-handoff semantics before choosing native implementations.
- [ ] Clock audit: examine __os_gettime clockid_t behavior; choose
  monotonic elapsed deadlines vs realtime calendar/lease/wire timestamps;
  coordinate condvar clock attributes, timed waits and formatting.
  Preserve units and test jumps, normalization and overflow, including
  benchmark getrusage timers.
- [ ] XA: retain the external long-width interface, audit error paths,
  thread-table assumptions and actual runtime coverage.
- [ ] Audit recovery record lifetime/ownership, stale REC_INTRO comments,
  log-read ownership and excessive cursor abstractions before changing
  algorithms. Defer major __memp_fget() rewrite until focused tests exist.

## 8. Testing backlog

- [ ] Fix CuTest worker-thread failure accounting; never longjmp across
  threads or held database locks.
- [x] TestLeaseTableResize added to CuTest's TestEnvMethod suite in
  18dd0e67. It forces ENOMEM during resize and checks the old table/count
  survive, then exercises successful resizing. Execution evidence pending.
- [ ] Extend lease testing to real multi-process/multi-site groups,
  same-size refresh, role changes, failures during primary/secondary
  membership updates and retries after allocation failure.
- [ ] Re-audit TestQueue callback types; TestDbTuner buffer sizes, ownership
  and ignored results; TestDbHotBackup truncation/leaks; TestChannel
  iterator checks; TestEncryption status checks. Verify earlier fixes
  against current sanitizer output before repeating them.
- [ ] Add focused tests for each extracted operational type and its
  lifecycle, including negative cases and known boundary conditions.
- [ ] Extend C coverage by translating selected Tcl test behavior into
  C; preserve Tcl sources and restore the Tcl build/check under GNU Make.
- [ ] Restore s_chk_flags, s_chk_flags.c, CBMC/PBT helpers and
  test/bench/opt_teeth.sh as appropriate. Check normal and mutation arms.
- [ ] Repair mutex stress harness; keep lock-handoff, replication
  timeout, recovery/crash and process-sharing tests. Add concurrent
  snapshot/clear and replication lifecycle tests.
- [ ] Establish supported Linux/LP64 and ARM64 evidence, and verify
  process-shared atomic behavior on each supported target.
- [ ] After each layout-sensitive phase verify offsets, sizes, alignment,
  shared-region attachment and persisted data. Signatures alone are
  insufficient. Never discard database/log files to reset a region.
- [ ] Once agreed stability and coverage gates are met, resume
  Highlander/beep integration.

## Workflow and definition of done

One commit, one coherent change. Separate rename/relocation, public API
changes, synchronization, resource ownership and algorithm/layout changes.
Never use tests as permission to change an invariant silently.

A typical manual patch review is:

~~~sh
(
    git apply --check ~/Downloads/NNNN-description.patch &&
    git apply ~/Downloads/NNNN-description.patch &&
    git diff --check &&
    make -ksj4 check-gcc_debug &&
    make -ksj4 check-clang_debug
) |& tee x
~~~

Run release/sanitizer checks sequentially at checkpoints, not concurrently
against fixed TestChannel ports and shared test directories. The proposed
check-headers target must be implemented before it is used. For every
milestone record tested commit, configurations, known failures and
intentional symbol/API/layout differences. Do not claim tests not run.

Provide numbered patches and full apply paths; never commit or push
without a request. No broad regex transformations without review and
compilation. Use English for code/docs and Norwegian in conversation.
Update this TODO when code lands; separately record which test gates and
configurations actually passed, including the tested commit ID.
Reconcile MANIFEST.md and AGENTS.md separately with explicit approval;
do not change old release policy by implication.
