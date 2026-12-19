# libdb TODO

Repository: bjornaugestad/libdb
Branch: lts
Last verified commit: bee73738730d4a4bf38e330975e4ea42df3ae69e
Updated: 2026-12-19

Read AGENTS.md and MANIFEST.md before changing code. MANIFEST.md records
architecture, scope and invariants; this file is the actionable backlog.
Where the older release policy conflicts with the modernization manifest,
follow the maintainer's explicit decisions. Do not change release branches,
tags or backport policy without approval.

### Evaluate replacement of custom hybrid mutexes

- [ ] Benchmark native pthread mutexes and rwlocks against the
  custom TAS/hybrid implementation on modern Linux.
- [ ] Measure uncontended and contended locking, CPU consumption,
  tail latency, and real database throughput.
- [ ] Test both thread-private and process-shared mutexes.
- [ ] Identify special DB_MUTEX_SELF_BLOCK and lock-handoff
  semantics that require separate synchronization primitives.
- [ ] Verify timeout, failchk and owner-death behavior.
- [ ] Prefer native POSIX primitives unless the custom implementation
  demonstrates a significant advantage.

## Current status

- [x] Recent repository work through `0039-a2` includes native `calloc`
  migration, fixed-size allocation updates, errno simplification, removal
  of obsolete OS wrappers, and Tcl/test fixes. See `git log` for the exact
  commit sequence; this is source-history evidence, not a fresh build result.
- [ ] A fresh build/test matrix for the current tip has not been recorded.
  Do not carry forward older test counts as evidence for `bee7373`.
- [x] Replace `DB_REAL_ERR` and `DB_REAL_MSG` with typed inline helpers
  using caller-owned `va_start()`/`va_end()` and independent `va_copy()`
  lists for callbacks and output files. Preserve output routing.

- [x] Replace LF_*, FLD_*, F_* and F2_* flag macros with typed helpers
  in active code. Legacy templates and validation tools remain.
- [x] Extract ENV and DB_BACKUP into src/dbinc/env.h.
- [x] Introduce object-specific ENV and DB_BACKUP flag accessors.
- [x] Encapsulate DB_FH flags in src/dbinc/os.h.
- [x] Encapsulate DB_MUTEX flags in src/dbinc/mutex_int.h, preserving
  atomic operations and memory orders.
- [x] Restore native long-width XA flag operations; address the reported
  uninitialized ip and home warnings. Maintainer reports a clean build
  after manual corrections; XA runtime coverage is not established.
- [x] Maintainer reports that the DB_MUTEX commit builds and passes tests.
  Exact configurations and individual test counts were not supplied.

## 1. Replace selected macros with typed inline functions

### Next change: error reporting helpers

- [x] Convert `DB_REAL_ERR` to a typed `db_real_err()` helper accepting
  `va_list`, keeping `va_start()`/`va_end()` in its variadic callers.
  Use a separate `va_copy()` for each consumer so the callback and output
  file each receive the complete argument list.
- [x] Preserve callback/file routing exactly: explicit error files receive
  output even when a callback is set; default stderr behavior depends on
  `app_call` and `ENV_NO_OUTPUT_SET`. Check `dbenv == NULL` paths too.
- [x] Convert `DB_REAL_MSG` separately with the same independent-copy rule.
  Preserve callback and stdout routing.
- [ ] Compile debug and release configurations before taking another macro
  family.

### Subsequent refactoring: BH flag accessors

- [ ] Inspect current src/dbinc/mp.h and all BH flag users. No BH accessor
  patch has been applied yet.
- [ ] Add typed bh_get_flags(), bh_isset_flags(), bh_set_flags(),
  bh_clear_flags() and, if needed, bh_assign_flags(). Use uint16_t for
  flags and masks. Distinguish OR from assignment explicitly.
- [ ] Convert f16_* calls for BH and direct reads/assignments. Known users
  include mp_alloc.c, mp_bh.c, mp_fget.c, mp_fput.c, mp_mvcc.c,
  mp_resize.c, mp_stat.c and mp_sync.c. Search the entire checkout for
  aliases, multiline expressions and tests, not just these files.
- [ ] Preserve the existing order of flags, generation updates and fences
  in bh_set_exclusive() and bh_clear_exclusive(). Do not change locking,
  memory ordering, generation behavior or structure layout in this step.
- [ ] Review whole-word assignments in mp_fget.c and mp_resize.c. Some
  include BH_EXCLUSIVE directly; preserve behavior for now and audit
  generation transitions separately.
- [ ] Preserve the all-bits test in IS_DIRTY(), which differs from an
  ordinary any-bit test. Keep matching-bit return values for isset.
- [ ] Decide separately whether BH and its helpers warrant a dedicated
  internal header; do not combine header relocation with flag migration.
- [ ] Build and test both compilers before moving to the next object.

### Remaining objects

- [ ] DBC, DB (flags and flags2), DB_ENV, REP and other flag-owning types.
  Inventory actual types and callers first. Handle smaller objects
  independently; do not introduce a generic void-pointer flag API.
- [ ] Review other widths and flag groups, including HEAPHDR, QAM and
  FLD_/LF_ descendants. Keep local flag words distinct from object state.
- [ ] Verify remaining direct flag access to ENV, DB_BACKUP, DB_FH and
  DB_MUTEX, including test stubs, aliases and offsetof users. In
  particular, check standalone pbt_lsn.c against db_swap.h.
- [ ] Consider renaming each encapsulated flags member to private_flags
  in a separate commit to expose missed direct accesses. Audit structure
  signatures, offset expressions and validation tools before doing so.
- [ ] Remove generic f_*, f8_*, f16_*, f_atomic_*, f2_*, flags_* and fld_*
  helpers only when their remaining users have been eliminated or their
  local-word use has been explicitly retained.
- [ ] Prefer semantic operations (e.g. bh_set_exclusive()) when a flag
  update is part of a larger invariant. Introduce these separately from
  mechanical accessor conversion.
- [ ] Continue moving internal definitions to their owning headers.
  Gradually make db_int.h an aggregator; establish explicit dependencies
  without introducing include cycles. Header extraction is a separate
  change from API or representation changes.
- [ ] Remove redundant parentheses in ordinary C expressions. Retain
  necessary macro argument parentheses. Avoid broad substitutions that
  accidentally match suffixes of other identifiers (env/dbenv/renv).

## 2. Compiler diagnostics and recovery cleanup

- [ ] Obtain fresh GCC and Clang debug and optimized release warning logs.
  Do not assume the previous warning list is still current.
- [ ] bt_split.c: signed local/parameter flags passed to flags_clear().
  Verify and use the correct unsigned type across declarations/callers.
- [ ] env_config.c: align __config_scan declarations; replace the
  unprototyped function-pointer dispatch with typed callbacks.
- [ ] lock_alloc.incl: review both inclusions of the constant address
  comparison and express specialization explicitly.
- [ ] mp_fput.c and txn.c: signed atomic counters compared to unsigned
  quantities. Establish nonnegative and overflow invariants before fixes.
- [ ] Remove unused variables/assignments in partition.c, hash_rec.c,
  mp_fget.c, db_tuner.c and elsewhere, preserving necessary side effects.
- [ ] Check os_open.c indentation and non-default pthread configuration
  syntax; compile every configuration that is intended to be supported.
- [ ] Review XA error paths and thread-table assumptions if XA is retained.
  Low priority for the maintainer's intended workload. Keep the external
  long-width XA interface; do not cast away warnings.
- [ ] Replace REC_FGET and REC_DIRTY with typed helpers and explicit error
  branches. Preserve recovery return codes, ownership and cleanup.
- [ ] Simplify recovery aliases after macro migration; review record
  ownership in __log_read_record() and stale REC_INTRO comments.
- [ ] Enable -Wconversion/-Wsign-conversion deliberately; triage rather
  than silence warnings. Move to -Werror once supported builds are clean.

## 3. Assertion and platform cleanup

- [ ] Remove ENV from DB_ASSERT and __db_assert where feasible. Preserve
  db_env_set_func_assert(), DB_GLOBAL(j_assert), diagnostic behavior and
  the replacement callback contract, including callbacks that return.
- [ ] Convert all assertion callers and wrappers with balanced argument
  handling. Never hide required side effects or external validation in
  assertions. Remove now-unused ENV parameters bottom-up.
- [ ] Review DB_REAL_ERR/DB_REAL_MSG and va_list helper opportunities.
- [ ] Continue collapsing mandatory Linux/POSIX conditionals using
  unifdef on selected source/header files only. Inventory non-#if uses
  before removing db_config.h definitions.
- [ ] Preserve optional database features, diagnostics and Tcl. Keep
  mutex hybrid/non-hybrid implementations until an explicit decision;
  review architecture-selection rules, ARM64 and page-size assumptions.
- [ ] Review signal handler state (volatile sig_atomic_t), sigaction
  and residual signal conditionals; audit _XPG4_2/NDBM datum sizing.
- [ ] Inventory legacy .in templates and remove only after checking all
  build, validation, binding and tooling consumers. Checked-in active
  headers and generated C files are authoritative.
- [ ] Update obsolete dist/, RELEASE and build-tool references; review
  remaining alignment macros and reserved identifiers separately.

## 4. Synchronization and correctness audits

### Replication (known TSan finding)

- [ ] Reproduce and address REP.flags race between __rep_start_int() and
  __rep_stat(). First inventory accessors, initialization, copies and
  shared-region layout. A separate synchronization commit is required.
- [ ] Audit elect_flags, lockout_flags, sync_state, generations and
  election state; preserve multi-field invariants and lock ordering.
- [ ] Review __rep_stat() snapshot locking and initial atomic statistics
  implementation; distinguish independent counters from live state.
- [ ] Audit st_log_queued, queued_total/max and election time snapshots.
- [ ] Convert REP.mstat/repmgr statistics without copying or clearing
  live atomic structures using memcpy/memset. Preserve max/live counters.
- [ ] Add focused concurrent snapshot/clear and replication lifecycle
  tests. Check sanitizer status propagation (previous Error 66 ignored).

### Memory pool and mutexes

- [ ] Audit BH.gen, BH.wired, optimistic page reads, publication and
  lifetime. Fences alone do not make ordinary concurrent accesses valid
  under C11. Review generation wraparound/ABA and exclusive transitions.
- [ ] Review BH flags and page data access under shared/exclusive latches,
  MP_GET_BUCKET and shared-memory lifetime. Do not equate accessor
  encapsulation with race freedom.
- [ ] Audit nreg, nbuckets, pages, put_counter, deadfile, priority,
  file_written, no_backing_file, unlink_on_close, I/O state and counters.
- [ ] Audit mutex initialization/recycling, pid/tid, statistics,
  backoff caches, process sharing and cacheline alignment. Verify that
  all atomic resets are safe and that object publication is synchronized.
- [ ] Preserve mutex identity/allocation separately from lock mechanics.
  Benchmark native POSIX locks versus hybrid before choosing a design.
- [ ] Revisit historical sanitizer findings and record ownership/cleanup
  issues listed in MANIFEST.md. Simplify excessive cursor abstractions
  only when their behavior and lifetime contracts are understood.

## 5. Clock modernization

- [ ] Inventory __os_gettime() callers. Its clockid_t argument currently
  does not control the physical clock read (still CLOCK_REALTIME).
- [ ] Choose CLOCK_MONOTONIC for local elapsed time/deadlines and
  CLOCK_REALTIME for calendar timestamps; review lease/wire/DST use.
- [ ] Migrate condition-variable clock attributes and timed waits in
  coordination with deadline calculations. Preserve process sharing.
- [ ] Adjust lock_stat.c and other timestamp formatting to the intended
  clock domain. Test time jumps, boundary cases and normalization.
- [ ] Preserve timeout units and arithmetic contracts in MANIFEST.md.
  Review the getrusage benchmark timer and layout signatures.

## 6. Tests, validation and build matrix

- [ ] Fix CuTest assertion callback failure accounting, including worker
  threads. Do not longjmp across threads or held database locks.
- [ ] Fix TestQueue callback type mismatches with typed adapters.
- [ ] Repair TestDbTuner buffer sizes, ownership and ignored results;
  verify earlier sanitizer findings.
- [ ] Fix TestDbHotBackup path truncation and allocation leaks.
- [ ] Fix TestChannel iterator result checking and uninitialized ret;
  review ignored operation status in TestEncryption.
- [ ] Restore s_chk_flags and s_chk_flags.c for object-specific accessors
  and current flag namespaces. Audit standalone CBMC/PBT test helpers.
- [ ] Restore test/bench/opt_teeth.sh for GNU Make and the new
  bh_set_exclusive() implementation. Test normal and mutation arms.
- [ ] Repair mutex stress harness coordination and add process-sharing
  coverage. Retain focused lock-handoff and replication timeout tests.
- [ ] Restore Tcl build/check under GNU Make. Use the existing Tcl suite
  and test/MANIFEST subset; default C make check does not cover Tcl.
- [ ] Establish fresh GCC/Clang debug/release and ASan/UBSan/LSan/TSan
  results, plus supported ARM64 and actual multi-process tests.
- [ ] Verify environment layout signatures and relevant offsets after
  structural changes; signatures alone are insufficient. Never discard
  database/log files merely to reset a shared region.

## 7. Documentation and handover

- [ ] Update MANIFEST.md's working state and old handover instructions.
  Reconcile AGENTS.md and active project policies with the Linux/C17/
  GNU Make modernization profile. Keep release-policy changes explicit.
- [ ] Keep this TODO current as work is completed. Record commit IDs and
  actual test outcomes rather than anticipated results.
- [ ] Return to Highlander/beep integration when the agreed libdb work
  and relevant correctness/testing gates are satisfied.

## Workflow

One commit does one thing. Prefer small, independent, reviewable changes.
Check usage before refactoring; remove dead code instead of migrating it.
Use English in code/docs and Norwegian in conversation. Avoid unnecessary
casts, wrapper layers and changes merely intended to silence warnings.

Resolve the current lts tip before preparing a patch; local changes may
not yet be pushed. Provide numbered downloadable patches, full paths
under ~/Downloads/, git apply --check and git apply commands. Do not
commit or push on the maintainer's behalf unless asked.

For each change, inspect the diff and run relevant builds/tests. A useful
starting point (verify current Makefile targets):

```sh
(
    git status --short
    git log -1 --oneline
    git diff --check
    make -k check-gcc_debug check-clang_debug
)
```

When resuming: read AGENTS.md, MANIFEST.md and this file, verify the current
`lts` tip and inspect recent source and test changes. The
`DB_REAL_ERR`/`DB_REAL_MSG` inline-helper conversion is implemented; build
verification remains outstanding. Choose the next macro family using
`MACROS.md`. BH flag accessors are also pending: `src/dbinc/mp.h` still uses `f16_*` in
`bh_set_exclusive()`/`bh_clear_exclusive()`, and active memory-pool code still
has direct `f16_*` accesses. Do not redo completed ENV, backup, file-handle
or mutex migrations. Separate mechanical refactoring from synchronization,
format, layout and algorithm changes.
