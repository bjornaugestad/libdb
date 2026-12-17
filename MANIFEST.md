# libdb modernization manifest

## Purpose

Modernize Berkeley DB into a small, maintainable embedded transactional
key/value database for modern Linux. Retain the embedded architecture,
transactions, recovery, concurrent access and multi-process shared memory.
Reduce the amount of code and the number of abstractions required to
understand and maintain the library.

This file records the modernization direction, current state and session
handover. Read it together with AGENTS.md and keep it current.

## Target platform and compatibility

- Linux/POSIX, glibc, LP64, modern GCC and Clang; C17 build standard.
- GNU Make is the supported build system. Do not reintroduce Autotools.
- Windows and obsolete operating-system support are out of scope.
- Native lock-free C11 atomics are required. Verify their process-shared
  behavior on supported targets; lock freedom alone is not sufficient.
- Historical Berkeley DB API, ABI, database-format and shared-region
  compatibility is not a requirement for this modernization effort.
  Changes to current formats and layouts must nevertheless be deliberate,
  documented and tested. Recreate shared regions after layout changes;
  never discard database or log files merely to reset a shared region.
- Preserve database features unless removal is explicitly agreed.
  Removing portability code does not imply removing database features.
- Preserve Tcl bindings and test code. The Tcl build and test workflow
  still needs modernization; do not assume that make check covers Tcl.

The existing AGENTS.md describes an older release policy with frozen LTS
formats and ABI, and FreeBSD/EC2 testing. Reconcile it with this manifest
in a later documentation commit. Do not infer permission to change
published release branches, tags or backport policy.

## Engineering principles

- Prefer standard language and library facilities to custom equivalents.
- Prefer simple, explicit C and typed static inline functions to macros,
  unnecessary typedefs, wrappers, callbacks and layers of indirection.
  Use one name per object/type where practical. Do not cast malloc in C.
- Avoid macros that depend on local variable names or hide control flow.
  Prefer explicit inputs, outputs, ownership and error propagation.
- Verify that a function or macro is used before refactoring it. Use
  cscope, git grep and the actual build manifest. Check indirect calls,
  callback tables, tests and Tcl. Delete dead code instead of migrating it.
- Remove unused arguments when all callers and signatures can be changed.
  In particular, remove ENV dependencies from helpers that do not need
  environment state. Preserve required callback signatures and mark
  genuinely unused parameters with __attribute__((unused)). Remove dead
  assignments while preserving required side effects. Do not restore
  COMPQUIET or introduce equivalent suppression macros.
- Use assertions for internal invariants and _Static_assert() for compile-
  time checks. Preserve the DB_ASSERT callback contract described below.
  Never put required side effects, external-input validation or recoverable
  runtime error handling solely inside assertions.
- Keep direct header dependencies explicit and minimal. Do not rely on
  accidental transitive includes or remove headers solely because the
  default build happens to compile without them.
- Checked-in headers and generated sources are authoritative, including
  src/dbinc_auto/. Edit them directly. Do not restore old generators or
  PUBLIC/EXTERN prototype metadata in comments.
- Comments should explain intent, invariants and non-obvious behavior,
  not duplicate function names or signatures. Preserve license notices.
- Each numbered change should build and be testable independently.
  Introduce temporary compatibility shims where needed, then remove them.
  Keep mechanical cleanup separate from changes to synchronization,
  algorithms, clock semantics or persistent data structures.
- Use English in code and documentation; communicate with the maintainer
  in Norwegian. Prefer reviewable diffs or small shell/Perl/sed scripts.

## Working state (2026-12-15)

Repository: bjornaugestad/libdb
Branch: lts
Last remotely verified commit: f1f12b066b95c3f80ec0a0697fb34433449fe4f5
Commit subject: Reorder static functions to get rid of (nameless) declarations

Always resolve the current lts tip before reviewing source or generating
patches. Do not substitute the default branch. The maintainer may have
additional local edits. This snapshot records work, not a release verdict.

### Completed modernization work

- Direct GNU Make build with separate compiler/mode build directories.
- Large-scale K&R-to-ANSI conversion and argument-order audit. Some
  conversion defects were fixed manually. Do not assume every inactive
  branch, test or binding has been converted or compiled.
- Removed COMPQUIET, CTRACE and many historical platform/configuration
  branches. Reduced db_config.h from about 699 to 93 lines during the
  initial cleanup. Further mandatory-facility flags remain.
- Removed unused pointer/64-bit CAS and unused atomic store/add/fetch-add/
  exchange wrappers after checking their callers. Removed ENV arguments,
  migrated db_atomic_t to native _Atomic int and deleted os_atomic.c,
  associated prototypes and its build entry.
- Reduced mutex_int.h from about 890 to 234 lines during the main cleanup.
  Removed obsolete architecture-specific TAS implementations and legacy
  pthread error-handling workarounds. Retain the CPU pause hint: it is
  used through TAS_BACKOFF. Preserve hybrid and pthread behavior until
  a separate decision is made about their future.
- Migrated TAS, sharecount, wait and flags to C11 atomics. Added lock-free
  and layout checks. Replaced the old mutex alignment default with
  _Alignof(DB_MUTEX), validated the configured minimum and synchronized
  the attaching handle's alignment with the shared region.
- Removed obsolete mutex system-resource support, Windows mutex code,
  Windows IOCP and Windows replication implementation. Removed PERFMON
  no-op infrastructure. Residual platform references may still exist.
- Removed dist/. Moved RELEASE and ChangeLog to the root, Coccinelle and
  environment-signature tools to tools/, and retained validation tools
  to test/validate/. Some retained scripts and documentation still need
  path and build-system updates; do not assume all of them work.
- Replaced db_timespec with struct timespec, replaced comparison and
  arithmetic macros with typed inline functions, and replaced timeout
  conversion macros with inline functions (0781886).
- Removed legacy generator metadata and redundant function headings from
  many source comments (dab8a88).
- Simplified __os_gettime() to clock_gettime() (70df5d46) and changed its
  clock selector to clockid_t (dc5ac131). The implementation deliberately
  still reads CLOCK_REALTIME; actual clock migration is unfinished.
- Fixed the orphan else in __repmgr_await_cond() introduced when removing
  COMPQUIET (cdf172ac). Timed waits no longer skip the predicate/wait loop.
  A subsequent GCC/debug run passed TestChannelFeature. This is not a
  proof of the cause of the historical pre-modernization failure.
- Replaced REC_CLOSE with rec_close(), and REC_NOOP_INTRO/REC_NOOP_CLOSE
  with explicit code (810446d9, f6c90e8b).
- Replaced all 59 REC_INTRO call sites across B-tree, database, hash,
  heap, queue and create/delete recovery (01f2200c through 6f27c392).
  Recovery uses struct rec_state, typed record-reader inline functions
  and explicit cursor creation/error handling. REC_INTRO is no longer
  defined in db_am.h at the verified tip. REC_FGET and REC_DIRTY remain.
- Separated internal replication statistics from public DB_REP_STAT
  (f0b38f2e). Added atomic fields, explicit initialization and fieldwise
  snapshots. Counter clear uses atomic exchange. The public statistics
  structure is unchanged; REP's shared-memory layout has changed.
  This is the first step of a larger synchronization audit, not a
  complete replication race fix.
- Removed mixed-size addressing support (4490d446). Keep db_mutex_t as
  uintptr_t: it is a handle, not a pthread mutex object. A private region
  uses a pointer value and a shared region uses a mutex-array index.
- Collapsed STDC_HEADERS branches (ef9b568c), then a further batch of
  mandatory Linux/POSIX and mutex conditionals (92d6967a, 51 files).
  The latter includes Tcl source cleanup, but not verified Tcl builds.
  Redundant definitions and references still remain in db_config.h and
  legacy templates; do not consider this inventory complete.
- Continued static-function reordering, declaration, include and warning
  cleanup (including f1f12b06). Some warnings remain and some expose
  genuine defects rather than mere clutter.

### Synchronization invariants

Keep these semantics unless a separately reviewed change is justified:

- Atomic reads: acquire or explicitly relaxed as appropriate.
- Atomic increment/decrement helpers: acq_rel, return the new value.
  Preserve signed wraparound without ordinary signed overflow.
- Compare/exchange: strong, seq_cst, return success, expected value passed
  by value. Preserve required fences and release stores.
- Distinguish initial construction from resetting an existing atomic.
  Do not replace atomic stores with non-atomic memset on live objects.
- TAS acquisition uses acquire exchange; unlock uses release store.
  Preserve release of the exclusive sharecount and waiter wakeup protocol.
- Hybrid waiter count uses relaxed atomic operations with the existing
  seq_cst fences. Do not remove fences based solely on x86 behavior.
- Atomic flags are not a complete solution to mutex-object lifetime or
  statistics races. Audit recycling, initialization/publication, pid/tid
  and statistics readers separately.
- Preserve shared-region alignment and process-sharing requirements.
- Use relaxed atomics for independent statistics counters. Never copy or
  clear a live atomic statistics structure with memcpy/memset. An atomic
  exchange avoids losing increments for one resettable counter, but does
  not provide a globally consistent snapshot across multiple counters.
- Distinguish resettable counters, live state and derived snapshots.
  Preserve multi-field invariants using the appropriate locking or other
  synchronization protocol. Atomics alone do not establish correctness.

### Build and test evidence

- Earlier GCC/debug and Clang/debug CuTest runs passed 37 of 38 cases.
  TestChannelFeature failed with DB_REP_UNAVAIL (-30975) at repmgr_start.
  The maintainer reports this historical failure predates modernization.
- After the orphan-else repair and B-tree REC_INTRO conversion, the
  maintainer reported GCC/debug CuTest 38/38, including TestChannelFeature.
  TestDbTuner reported 96/96 and the two TestQueue groups 68/68 each.
  This result predates the final recovery/statistics/platform changes.
- An optimized GCC/release build with -O2 and uninitialized-variable
  warnings enabled completed compilation/linking, with 175 warnings
  (90 -Wmaybe-uninitialized, 37 of these involving recovery mpf).
  This baseline predates the REC_INTRO replacement. Obtain a fresh log;
  the old warning locations/counts must not be treated as current.
- Clang/TSan initially reported a race between __rep_stat()'s whole-
  structure memcpy and __rep_send_message() updating st_msgs_sent.
  After f0b38f2e, the next maintainer run instead reported a race on
  REP.flags: __rep_start_int() sets REP_F_START_CALLED under the region
  mutex while __rep_stat() reads REP_F_CLIENT without that mutex.
  TSan halts at the first reported error. The absence of the first
  report in the later run is not proof that every counter race is fixed.
- The mutex counter stress test and two-thread handoff test passed in
  earlier maintainer runs (69,247,169 acquisitions and 1,409,778 handoff
  rounds respectively). These are not a clean TSan baseline or proof of
  correctness; audit the stress harness itself.
- BH layout was reported unchanged after the initial atomic conversion
  (sizeof(BH) = 96, sizeof(_Atomic int) = 4 on the tested platform).
- GCC and Clang environment-structure signatures before the timespec
  conversion were both 0x14c8a048. Obtain fresh signatures after the
  timespec and REP layout changes. The signature checks sizes, not all
  offsets or synchronization semantics.
- No complete fresh test matrix for f1f12b06 has been supplied. Full
  release, sanitizer, Tcl, ARM64 and multi-process coverage remains
  unestablished. Do not describe the library as stable or green.

## Next steps (ordered)

### 1. Complete the current mechanical cleanup and assertion refactor

The maintainer is currently simplifying headers and portability switches.
Finish the small independent changes already in progress before larger
synchronization or clock changes.

- Use unifdef only on selected C/C++ source and header files, not
  Makefiles, scripts, prose or arbitrary .in templates. Retain actual
  database features and optional facilities. Do not define all legacy
  feature macros indiscriminately.
- Check references outside preprocessor conditions, including Makefile,
  test code and Tcl, before deleting definitions from db_config.h.
  STDC_HEADERS and several already-folded mandatory platform flags are
  still defined at f1f12b06. Remove obsolete comments as well.
- Retain HAVE_MUTEX_HYBRID and the non-hybrid implementation for now.
  HAVE_MUTEX_X86_64_GCC_ASSEMBLY still participates in source selection
  in Makefile. Do not remove it without addressing ARM64 and build rules.
  Inspect PTHREAD_COND/RWLOCK_REINIT_OKAY rather than assuming them safe.
- Retain DIAG_MVCC, DIAGNOSTIC, DEBUG and CONFIG_TEST. DIAG_MVCC assumes
  VM_PAGESIZE is 4096; review actual system page size, especially ARM64.
- In util_sig.c the signal() fallback has been removed. The signal
  handler still modifies a plain int; review conversion to volatile
  sig_atomic_t, use of sigaction and remaining signal #ifdefs separately.
- The _XPG4_2 branch changes the public NDBM datum size type. Audit
  callers and compatibility before choosing one representation.

Assertion refactor (agreed, not yet committed at the verified tip):

- Preserve db_env_set_func_assert() and DB_GLOBAL(j_assert). The public
  contract allows a process-wide replacement callback that may return.
  CuTest registers CuTestAssertForDb in test/c/cutest/Runner.c.
- Remove ENV * from __db_assert() and DB_ASSERT. Keep DIAGNOSTIC and
  existing callback semantics in the first step. Default failure can
  write expression/file/line to stderr and abort without ENV. Explicitly
  account for loss of environment-specific output and stack traces;
  retain environment-independent backtraces if separately agreed.
- Update active declarations, including src/dbinc_auto/common_ext.h,
  direct callers, macro wrappers, tests and tooling. Check expression
  contexts and side effects; use a balanced-argument transformation
  or manual edits for multiline assertions, not a naive regex.
- Recheck MUTEX_REQUIRED, MUTEX_REQUIRED_READ and other assertion
  wrappers. Compile debug and release with -Wunused-parameter, then
  remove now-unnecessary ENV arguments bottom-up. Do not remove genuine
  environment dependencies used for errors, memory, locking or callbacks.
- Do not silently replace DB_ASSERT with standard assert(): that would
  bypass the existing callback. Review callback registration before
  worker threads start; runtime replacement also needs synchronization.
- DB_REAL_ERR and DB_REAL_MSG now have one active variadic implementation
  each. Consider typed va_list helpers and va_copy in a separate change,
  preserving error/message callbacks, output routing and formatting.

### 2. Finish the replication synchronization audit

The initial atomic counter conversion is committed. The next known race
is REP.flags; it is still uint32_t at f1f12b06.

1. Review and apply the proposed _Atomic uint32_t REP.flags change and
   initialize it explicitly before publication. Audit every accessor,
   including flag macros, copies and initialization. Verify layout and
   lock-free process-shared operations. Rerun Clang/TSan.
2. Audit elect_flags, lockout_flags and sync_state, then generation and
   election fields. Use atomic scalar flags where appropriate, but use
   correct synchronization for multi-field state. Do not turn every
   field into an atomic simply to silence a report.
3. Audit __rep_stat()'s derived snapshot. It currently reads election
   and region fields without the region mutex and conditionally skips
   the clientdb mutex during recovery. Determine the established lock
   ordering before introducing locks. Preserve required non-blocking
   behavior and avoid deadlocks with recovery and log-region locks.
4. Review the initial rep_statistics implementation: lock-free widths,
   explicit initialization, all writers and readers, CONFIG_TEST and
   no-statistics builds. Remaining implicit atomic operations may use
   seq_cst. Relax independent counters deliberately. Treat startup
   completion as live state and verify its publication semantics.
5. Review st_log_queued, queued_total and queued_max together. The
   existing clear operation seeds total/max from a sampled queue size;
   concurrent queue changes and max updates can violate the intended
   relationship. The election seconds/useconds pair also needs a
   consistent snapshot if that is part of the API contract.
6. Apply the same internal/public separation to REP.mstat and
   __repmgr_stat(): the latter still uses memcpy and memset on live
   statistics. Preserve the documented max-election-thread semantics;
   st_elect_threads is live state, not a resettable event counter.
7. Investigate Error 66 (ignored) in make check. Ensure sanitizer failures
   reach the caller. Inspect local make options/MAKEFLAGS as well as the
   recipe; the checked-in check rule does not visibly ignore errors.
8. Add targeted concurrent snapshot/clear tests and verify replication
   behavior, including election, recovery and startup. Test actual
   shared-memory use across processes as well as in-process TSan.

### 3. Finish clock modernization

Type and arithmetic cleanup is complete. Clock selection is not.

- __os_gettime() already accepts clockid_t and uses clock_gettime().
  It intentionally ignores clock_id for the physical read and always
  reads CLOCK_REALTIME. The DST hook receives a monotonic boolean.
  Do not reintroduce db_timespec, old fallbacks or boolean selectors.
- Inventory all callers: local elapsed time and deadlines should use
  CLOCK_MONOTONIC, calendar timestamps CLOCK_REALTIME. Review random-seed
  and diagnostic uses. Verify replication wire and lease timestamps;
  never compare times from unrelated domains or hosts' monotonic clocks.
- Coordinate monotonic deadlines with pthread condition variables.
  Current pthread_cond_timedwait() users have default REALTIME clocks.
  Use matching condattr clocks (or a suitable explicit-clock wait API)
  and retain PTHREAD_PROCESS_SHARED where required. Account for existing
  shared regions and initialized condition objects. Do not enable
  monotonic deadline calculation in isolation.
- Update lock_stat.c: localtime/strftime would misinterpret monotonic
  deadlines as calendar dates. Review replication election/lease/retry/
  heartbeat logic and DST clock-skew tests before changing semantics.
- Verify timeout boundaries, elapsed waits, normalization, clock jumps
  and relevant concurrency/recovery behavior. Test both compilers and
  Tcl/DST as available. Recheck layout/signature.

Time arithmetic contracts:

- db_timeout_t is a public unsigned 32-bit count of microseconds; keep
  the existing API and its units. Use struct timespec internally.
- timespecadd/sub expect normalized operands: 0 <= tv_nsec < 1000000000.
  Preserve self-add, self-subtract and normalized negative differences.
- timespec_cmp has strcmp-like ordering, without subtracting seconds.
- timespec_to_timeout retains the legacy extra_usec behavior: the flag
  adds one microsecond even for an exact conversion. Do not silently
  change to ceiling rounding or change overflow semantics. Audit negative
  and out-of-range durations before changing the contract.
- The getrusage-based microbenchmark timer can produce unnormalized
  nanoseconds. Fix separately or use an equivalent process CPU clock.

### 4. Finish recovery and compiler-warning cleanup

- Obtain a fresh optimized warning list and compare with the baseline.
  REC_INTRO no longer assigns hidden locals. Do not blindly reapply old
  sed ranges or initialize all variables merely to suppress warnings.
- Replace REC_FGET and REC_DIRTY with typed helpers and explicit error
  branches, preserving DB_PAGE_NOTFOUND handling, __db_pgerr calls and
  cleanup paths. Check all callers, page pointer types and QAM helpers.
- Simplify duplicated recovery state and aliases only after those macros
  are gone. Preserve DB_DELETED handling, custom cursor paths and record
  ownership. Review the early error return in __log_read_record() for a
  potential allocated-record leak separately.
- Update stale REC_INTRO references in dbreg_util.c and the faultinject
  README without losing the partial-handle recovery invariant.
- DB_MULTIPLE_KEY_NEXT assigns unused partition outputs. Account for
  those assignments before deleting variables.
- lock_alloc.incl specializes lock/object allocation using an address
  comparison that is constant in each inclusion. Replace with explicit
  compile-time specialization, or simplify separately.
- Audit signed atomic counters versus unsigned counts in mp_fput.c and
  txn.c; verify nonnegative invariants and overflow rather than casting.
- Align prototypes/definitions, remove dead assignments and use proper
  callback types. Replace generic function-pointer calls in env_config.c
  with a typed representation.
- Recheck inactive non-hybrid pthread code for syntax errors introduced
  by earlier mechanical cleanup. Compile configurations we intend to
  retain, rather than relying solely on the default hybrid build.
- Make warnings errors after supported builds are warning-free.

### 5. Repair and strengthen test code

- CuTest's CuTestAssertForDb calls CuFail_Line(NULL, ...). CuFailInternal
  only logs when tc is NULL, so a failed internal DB assertion need not
  fail the test. Make these failures count, including from worker
  threads. Do not longjmp across threads or past held database locks.
  A fail-fast abort or a thread-safe recorded failure needs an explicit
  design decision. Preserve the library callback contract separately.
- TestDbTuner: key.data points to a single recno while key.size can be
  larger; data.size can exceed the allocated buffer; missing free;
  ignored system() result. Repair buffer sizing, ownership and result
  checking. Earlier ASan runs also reported out-of-bounds reads/leaks.
- TestQueue: calls through incompatible function-pointer types;
  qds_t is void *, making qds_t * a void **. Use typed adapters and make
  failures reach CuTest reliably; do not merely silence cast warnings.
- TestDbHotBackup: check snprintf results and earlier allocation leaks.
- Restore test/validate/s_chk_flags and s_chk_flags.c for the typed
  flag helpers and current source layout. Preserve flag namespace
  checks; the legacy macro-name scanner is no longer sufficient.
  Audit the standalone CBMC/PBT and replication test helpers.
- Restore test/bench/opt_teeth.sh under GNU Make. Update the mutation
  of bh_set_exclusive() to match the generation update exactly once.
  Verify that the normal and control arms pass and that the mutated
  library fails the intended validation test, not the build.
- Mutex stress harness: replace unsafe shared coordination flags with
  proper atomics or synchronization; retain intentional protected data
  checks. Run applicable TSan and process-sharing tests.
- Keep TestChannelFeature enabled. Add focused regression coverage for
  timed and untimed __repmgr_await_cond(), including an already-satisfied
  predicate and an actual timeout. Verify sanitizer exit status.

### 6. Finish platform/configuration and template cleanup

- Inventory .in files under src/ and confirm no remaining build, tool,
  test or binding consumers before deleting. Some headers may be the
  only remaining copies of declarations; check each individually.
- Finish mandatory POSIX/platform switches; retain actual database
  features and optional facilities such as io_uring until separately
  decided. Check multiline conditions and uses outside #if directives.
- Verify residual mixed-size addressing and DB_ALIGN8 references and
  shared-region alignment. Removing empty alignment macros must not
  remove actual alignment requirements for page data or shared objects.
- Update active tool and documentation references to the relocated
  RELEASE file and removed dist/ build infrastructure.

### 7. Restore the Tcl build and test workflow

The direct Makefile builds C/CuTest, not Tcl. Keep the existing binding
sources and tests. The historical suite is substantial and especially
valuable for locking, transactions and recovery. test/MANIFEST lists a
five-test CI subset (lock001, txn001, test001, ssi001, ssi002) and an
extended suite. test/tcl/include.tcl still contains old build-system
substitutions. Establish a separate GNU Make Tcl build/check workflow
with explicit Tcl dependencies and test configuration. Agree on the
implementation before introducing new build targets. Do not claim Tcl
coverage from the current make check.

### 8. Update project policy and finish the handover

Reconcile AGENTS.md, MANIFEST.md, contribution/review rules and remaining
active build instructions with the supported Linux/C17/GNU Make profile.
Record actual test results, remaining defects and supported configurations.
Then return to Highlander/beep integration work.

## Deferred correctness audits

These remain important even after the immediate cleanup is complete:

- Memory pool synchronization: review readers/writers of nreg, nbuckets,
  pages, put_counter, deadfile, priority, file_written, no_backing_file,
  unlink_on_close and statistics. Use relaxed atomics only for truly
  independent counters; preserve multi-field invariants with an appropriate
  protocol.
- Audit BH.wired, BH.gen, optimistic reader/pin publication, page-byte
  accesses, io_ret/done and aggregate copies of structures containing
  atomics. Volatile and fences alone do not make plain concurrent
  accesses race-free. Wider generation counters reduce but do not
  eliminate ABA risk. Review MP_GET_BUCKET and shared-memory lifetime.
- Mutex recycling and initialization publication: verify reset of each
  atomic field without non-atomic access to live objects; check allocation
  flags, pid/tid and unsynchronized statistics. Verify cacheline alignment
  separately from size assertions. Review unsynchronized cached backoff
  values and all process-sharing assumptions.
- Keep mutex identity/allocation separate from lock implementation.
  db_mutex_t identifies a DB_MUTEX; it is not pthread_mutex_t. Benchmark
  native POSIX locks versus the hybrid implementation before deciding
  whether to simplify it further. Preserve self-blocking semantics,
  failchk, shared latches, statistics and process-sharing behavior.
- Simplify excessive cursor-walk and virtual-method abstractions where
  they do not provide useful polymorphism.
- Recheck historical sanitizer findings: zero-length memcpy with a null
  source in __db_pitem_nolog; P_OVERHEAD null-pointer offset arithmetic
  (verify previously prepared correction); test allocation leaks.
- Remove reserved double-underscore application identifiers and simplify
  old page-layout macros and historical format structures in deliberate,
  independently tested changes.

## Practical workflow

The maintainer edits and tests locally, supplies logs, and pushes changes.
Agents should inspect the latest remote lts source and provide small,
reviewable changes for local application. Do not commit or push on the
maintainer's behalf unless explicitly instructed. Do not overwrite local
edits, invent test results, or claim a full build that was not performed.
Use shell command groups `( ... )` so output can be captured in one file.
Make each command group self-contained; variables defined inside a
subshell do not survive its termination. Verify exact file revisions
before using numbered sed ranges. Prefer symbol-based changes; check
transformations before proposing them.

Useful commands (from the repository root):

```sh
(
    git status --short
    git log -1 --oneline
    git diff --check
    CC=gcc sh tools/env_sig_print.sh
    CC=clang sh tools/env_sig_print.sh
    make -k check-gcc_debug check-clang_debug
)
```

Also verify check-gcc_release and check-clang_release, plus the supported
asan, ubsan, lsan, tsan and san modes. Recheck Makefile targets as needed.
The signature helper is useful for sizes but is not a complete ABI or
shared-memory validation. Record actual results, not expected outcomes.

For mechanical platform cleanup, use unifdef with explicitly selected
macros, excluding db_config.h itself until remaining uses are checked.
Use a positive file-extension filter for C/C++ source and headers. Review
the diff, inspect references and compile each independent batch. Retain
legacy templates for a separate inventory. A partial failed transformation
may have already modified files: inspect git status/diff before retrying.

When resuming in a new session, read AGENTS.md and MANIFEST.md, resolve
the current lts tip, and check recent build/test logs. Resume at the first
unfinished step under Next steps. Do not repeat the completed C11 atomic,
timespec arithmetic or REC_INTRO migrations. The current handover is the
assertion/platform cleanup, followed by the replication TSan audit.

Prefer globally distinguishable structure member names to facilitate lexical analysis, automated refactoring, dependency tracking and AI-assisted maintenance.
