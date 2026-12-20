# libdb TODO

Repository: bjornaugestad/libdb
Development branch: lts
Source baseline: 68eee2b129bcb8852fbcc282f7fdc1318da98e82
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

## 0. Establish a baseline and build gates

- [ ] Record a fresh, clean GCC and Clang debug/release build and C-test
  matrix for the current tip. Record actual outcomes, compiler versions
  and known failures; do not reuse older passing test counts.
- [ ] Run ASan, UBSan, LSan and TSan independently. Record existing failures
  and compare subsequent reports with that baseline. TSan is NOT clean
  merely because an earlier race no longer appears.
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
- [ ] Repair `make install`: the current rule copies src/db.h alone, but
  db.h already includes dbinc headers. Install the actual public header
  dependency closure and compile/link a small consumer outside the tree.
- [ ] Measure header fan-out using the existing -MMD dependency files;
  record translation-unit count and rebuild time for db.h, db_int.h,
  rep.h, mp.h and db_page.h. Re-measure after each milestone.
- [ ] Audit -DDEBUG=1 versus NDEBUG in Makefile and all active source.
  Standardize assertion-related debug conditionals on NDEBUG; retain
  independent diagnostic/configuration switches when necessary.
- [ ] Fix known straightforward correctness regressions in the baseline:
  check src/xa/xa.c corrupted_env() (`home` lost COMPQUIET initialization),
  TestChannel.c msg_disp2() (`ret` can be uninitialized), os_open.c
  indentation and os_rpath.c const correctness. Recheck each against
  current source; do not assume the old line numbers are still valid.

## 1. Leaf headers: types and constants

- [ ] Inventory scalar typedefs and enum types in db.h, db_int.h,
  dbinc/*, dbinc_auto/*, and active test/binding headers.
- [ ] Complete src/dbinc/db_types.h; include standard headers directly
  (including <stddef.h> for size_t). Retain domain aliases such as
  db_pgno_t, db_recno_t, db_indx_t and db_timeout_t; remove redundant
  aliases of standard types when separately reviewed. Do not change widths,
  signedness, alignment or semantics during relocation.
- [ ] Move primitive db_mutex_t from db_mutex.h to db_types.h, and move
  db_size_t/db_ssize_t, db_seq_t and db_threadid_t as appropriate. Preserve
  system type dependencies and public declarations.
- [ ] Keep independently defined enum types with their enumerators;
  do not turn them into unrelated integer constants. No struct aliases,
  callbacks depending on incomplete object types, or generated queues in
  db_types.h. No BDB header dependencies.
- [ ] Create src/dbinc/db_limits.h. Inventory named compile-time
  constants and move independent constants unchanged, grouped by
  subsystem and meaning (flags, errors, limits, defaults, units, format
  identifiers, protocol constants). Keep preprocessor configuration
  separate. Do not change an integer constant expression into a C17
  static const object where an array bound or #if needs it.
- [ ] Keep sizeof/offsetof-derived definitions with the owning type.
  Leave enum enumerators with their enum. Document exceptions; never
  make db_limits.h include object headers.
- [ ] Make all consumers explicitly include db_types.h/db_limits.h where
  needed; initially retain old umbrella headers as migration shims.
- [ ] Validate constant values and type widths against the baseline.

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
- [ ] Remove permanently disabled HAVE_STATISTICS branches with
  unifdef -UHAVE_STATISTICS only after confirming current policy,
  active build options and all call sites. Delete unreachable stubs and
  stale macro references; preserve intentional live statistics or
  diagnostic behavior until explicitly reviewed.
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
- [ ] Record extraction progress in a small table keyed by canonical
  struct name. Report actual completed files, not just renamed types.

## 4. Pilot extraction: enforce the pattern

- [ ] Start with DB_LSN: src/dbinc/db_lsn.h and src/db/db_lsn.c already
  exist, but the definition remains in db.h and aliases in db_forwards.h.
  Move the complete definition, rename to struct db_lsn, remove the
  alias, migrate every caller and include. Preserve all functions and
  layout. Add focused LSN tests and standalone-header verification.
- [ ] Repeat for DBT: existing db_dbt.h/.c become the sole owner of
  struct db_dbt and its operations. Audit public consumers and bulk
  helpers. Preserve DBT ownership/flags and native-endian encoding.
- [ ] Complete db_msgbuf.h/.c and separate DB_BACKUP from ENV. Remove
  blanket db.h/db_int.h dependencies where unnecessary.
- [ ] Extract small independent types (heap RID, key range, compact/
  statistics structs, simple queue heads and dispatch records) based
  on the inventory. A data-only named type still gets its file pair;
  do not invent useless accessors or dummy operations.
- [ ] Verify each new header and implementation independently. Update
  Makefile and public installation when applicable. Do not move a
  structure definition into two headers even temporarily.
- [ ] Keep the public db.h as a temporary umbrella including extracted
  public headers. It is not the source of internal type definitions.
- [ ] Commit one type/family at a time after review and passing gates.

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

## 7. Correctness backlog (not part of mechanical extraction)

The rep_flags atomic conversion and gmdb_dirty atomic exchange are
committed (900351cf and 68eee2b1). No new passing TSan run for 68eee2b1
has been established here. These are specific race fixes, not proof that
replication state is consistently synchronized.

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
- [ ] Repair TestQueue callback types; TestDbTuner buffer sizes, ownership
  and ignored results; TestDbHotBackup truncation/leaks; TestChannel
  iterator checks and uninitialized returns; TestEncryption status checks.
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
Update this TODO and link commit IDs when completion is verified.
Reconcile MANIFEST.md and AGENTS.md separately with explicit approval;
do not change old release policy by implication.
