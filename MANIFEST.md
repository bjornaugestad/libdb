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

- Linux/POSIX, LP64, modern GCC and Clang; C17 build standard.
- GNU Make is the supported build system. Do not reintroduce Autotools.
- Windows and obsolete operating-system support are out of scope.
- Native lock-free C11 atomics are required. Verify their process-shared
  behavior on supported targets; lock freedom alone is not sufficient.
- Historical Berkeley DB API, ABI, database-format and shared-region
  compatibility is not a requirement for this modernization effort.
  Changes to current formats and layouts must nevertheless be deliberate,
  documented and tested.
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
- Verify that a function or macro is used before refactoring it. Use
  cscope, git grep and the actual build manifest. Check indirect calls,
  callback tables, tests and Tcl. Delete dead code instead of migrating it.
- Remove unused arguments when all callers and signatures can be changed.
  Preserve required callback signatures and mark genuinely unused
  parameters with __attribute__((unused)). Remove dead locals and
  assignments while preserving required side effects. Do not restore
  COMPQUIET or introduce equivalent suppression macros.
- Use assert() for internal invariants and _Static_assert() for compile-
  time checks. Never put required side effects, external-input validation
  or recoverable runtime error handling solely inside assertions.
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
Last remotely verified commit: dab8a88330d83299f381531ea22411e79b503df9
Commit subject: Get rid of insane comments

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
  conversion macros with inline functions (commit 0781886).
- Removed legacy generator metadata and redundant function headings from
  many source comments (commit dab8a88).
- Continued explicit include and compiler-warning cleanup. Some warnings
  remain and some expose genuine defects rather than mere clutter.

### Synchronization invariants

Keep these semantics unless a separately reviewed change is justified:

- Atomic reads: acquire or explicitly relaxed as appropriate.
- Atomic increment/decrement: acq_rel, return the new value. Preserve
  signed wraparound without ordinary signed overflow.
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

### Build and test evidence

- GCC/debug built at fe76426 (timespec and unused args), with warnings.
  Later changes were reported to look good, but a complete fresh build
  and test matrix for dab8a88 has not been supplied.
- Earlier GCC/debug and Clang/debug CuTest runs passed 37 of 38 cases.
  TestChannelFeature failed with DB_REP_UNAVAIL (-30975) at repmgr_start.
  The maintainer reports this failure predates the modernization.
  Keep the test enabled; the exact cause remains unestablished.
- The mutex counter stress test and the two-thread handoff test passed
  in the maintainer's earlier runs. These are not a proof of correctness
  and not a clean TSan baseline; audit the stress harness itself.
- BH layout was reported unchanged after the atomic conversion
  (sizeof(BH) = 96, sizeof(_Atomic int) = 4 on the tested platform).
- GCC and Clang environment-structure signatures before the timespec
  conversion were both 0x14c8a048. Obtain and record fresh signatures
  after the conversion. The signature checks sizes, not all offsets or
  synchronization semantics.
- Full current release, sanitizer, Tcl, ARM64 and multi-process test
  coverage has not been established. Do not describe the library as
  stable or the test matrix as green until verified.

## Next steps (ordered)

### 1. Finish clock modernization

Type and arithmetic cleanup is complete. Clock selection is not.

1. Record the current GCC/Clang build/test and environment-signature
   baseline. Check that obsolete time types/macros and redundant casts
   are gone, including test and binding sources.
2. Simplify src/os/os_clock.c without changing current clock behavior.
   HAVE_CLOCK_GETTIME is defined, HAVE_CLOCK_MONOTONIC is not: today
   __os_gettime() always obtains CLOCK_REALTIME, even when requested
   to use monotonic time. Remove the obsolete fallback and feature flags
   only after checking all uses, including benchmark/test sources.
3. Inventory all __os_gettime() callers and replace the int monotonic
   selector with an explicit clockid_t in a coordinated, buildable step.
   Keep behavior unchanged until the consumers are ready. Update active
   prototypes and DST hooks together; do not silently discard the hooks.
4. Use CLOCK_MONOTONIC for local elapsed time and deadlines, and
   CLOCK_REALTIME for calendar timestamps. Verify the origin and use of
   timestamps in replication messages and leases; never compare times
   from unrelated clock domains or unrelated hosts' monotonic clocks.
5. Coordinate monotonic deadlines with pthread condition variables.
   The current pthread_cond_timedwait() users have default REALTIME
   clocks. Use matching condattr clocks (or a suitable explicit-clock
   wait API) and retain PTHREAD_PROCESS_SHARED where required. Account
   for existing shared regions and their initialized condition objects.
   Do not enable monotonic deadline calculation in isolation.
6. Update lock_stat.c: its deadline formatting uses localtime/strftime
   and would misinterpret monotonic timestamps as calendar dates.
   Review replication election/lease/retry/heartbeat logic and DST
   clock-skew tests before changing their time semantics.
7. Verify timeout boundaries, elapsed waits, normalization, clock
   changes and relevant concurrency/recovery behavior. Test both
   compilers and Tcl/DST as available. Recheck layout/signature.

Time arithmetic contracts:

- db_timeout_t is a public unsigned 32-bit count of microseconds; keep
  the existing API and its units. Use struct timespec internally.
- timespecadd/sub expect normalized operands: 0 <= tv_nsec < 1000000000.
  Preserve self-add, self-subtract and normalized negative differences.
- timespec_cmp has strcmp-like ordering, without subtracting seconds.
- timespec_to_timeout currently retains the legacy extra_usec behavior:
  the flag adds one microsecond even for an exact conversion. Do not
  silently change to ceiling rounding or change overflow semantics.
  Audit negative and out-of-range durations before changing the contract.
- The getrusage-based microbenchmark timer can produce unnormalized
  nanoseconds. Fix separately or use an equivalent process CPU clock.

### 2. Fix replication wait defect

In __repmgr_await_cond() (src/repmgr/repmgr_posix.c), an orphan else
following the timed deadline setup causes the entire predicate/wait loop
to be skipped for timed waits. Remove that else and test both timed and
untimed waits, including an already-satisfied predicate and timeout.
This defect predates the latest cleanup. Its relation to the known
TestChannelFeature failure is plausible but not established.

### 3. Finish warnings

- Obtain a fresh warning list; do not blindly reapply old sed ranges.
- Recovery functions use REC_INTRO to assign mpf even when the caller
  never reads it; DB_MULTIPLE_KEY_NEXT assigns unused partition outputs.
  Do not delete the variables without accounting for those macros.
- lock_alloc.incl specializes lock/object allocation using an address
  comparison that is constant in each inclusion. Replace with explicit
  compile-time specialization, or simplify the implementation separately.
- Audit signed atomic counters versus unsigned counts in mp_fput.c and
  txn.c; verify nonnegative invariants and arithmetic overflow rather
  than adding arbitrary casts.
- Align prototypes/definitions, remove dead assignments and use proper
  callback types. Fix unchecked/truncated path construction in tests.
- Recheck inactive non-hybrid pthread code for syntax errors introduced
  by earlier mechanical cleanup. Compile configurations we intend to
  retain, rather than relying solely on the default hybrid build.
- Make warnings errors after supported builds are warning-free.

### 4. Repair and strengthen test code

- TestDbTuner: key.data points to a single recno while key.size can be
  larger; data.size can exceed the allocated buffer; missing free;
  ignored system() result. Repair buffer sizing, ownership and result
  checking. Earlier ASan runs also reported out-of-bounds reads/leaks.
- TestQueue: calls through incompatible function-pointer types;
  qds_t is void *, making qds_t * a void **. Use typed adapters and make
  failures reach CuTest reliably; do not merely silence cast warnings.
- TestDbHotBackup: check snprintf results and earlier allocation leaks.
- Mutex stress harness: replace unsafe shared coordination flags with
  proper atomics or synchronization; retain the intentional protected
  data checks. Run applicable TSan and process-sharing tests.
- Recheck TestChannelFeature after the replication fix. Investigate
  remaining failures independently.

### 5. Finish platform/configuration and template cleanup

- Inventory .in files under src/ and confirm no remaining build, tool,
  test or binding consumers before deleting. Some headers may be the
  only remaining copies of declarations; check each individually.
- Finish mandatory POSIX/platform switches; retain actual database
  features and optional facilities such as io_uring until separately
  decided. Check multiline conditions and uses outside #if directives.
- Audit remaining mixed-size addressing paths and shared-region formats
  separately. Do not combine layout changes with portability cleanup.
- Update active tool and documentation references to the relocated
  RELEASE file and removed dist/ build infrastructure.

### 6. Restore the Tcl build and test workflow

The direct Makefile builds C/CuTest, not Tcl. Keep the existing binding
sources and tests. The historical suite is substantial and especially
valuable for locking, transactions and recovery. test/MANIFEST lists a
five-test CI subset (lock001, txn001, test001, ssi001, ssi002) and an
extended suite. test/tcl/include.tcl still contains old build-system
substitutions. Establish a separate GNU Make Tcl build/check workflow
with explicit Tcl dependencies and test configuration. Agree on the
implementation before introducing new build targets. Do not claim Tcl
coverage from the current make check.

### 7. Update project policy and finish the handover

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
- Audit DB_ASSERT and its DIAGNOSTIC/custom callback behavior before
  replacing it with assert(). Check side effects, expression contexts
  and callback dependencies; remove obsolete handlers only when unused.
- Replace generic function-pointer casts in env_config.c with a typed
  representation. Simplify excessive cursor-walk and virtual-method
  abstractions where they do not provide useful polymorphism.
- Recheck historical sanitizer findings: zero-length memcpy with a null
  source in __db_pitem_nolog; P_OVERHEAD null-pointer offset arithmetic
  (verify previously prepared correction); replication statistics races
  during whole-struct copies; test allocation leaks.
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
Verify exact file revisions before using numbered sed ranges. Prefer
symbol-based changes; check transformations before proposing them.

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
Review the diff, inspect references and compile each independent batch.
Do not apply all legacy configuration definitions indiscriminately.

When resuming in a new session, read AGENTS.md and MANIFEST.md, resolve
the current lts tip, and check recent build/test logs. Resume at the first
unfinished step under Next steps. Do not repeat the completed C11 atomic
or timespec arithmetic migration.
