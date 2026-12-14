# libdb modernization manifest

## Purpose

Modernize Berkeley DB into a small, maintainable embedded transactional
key/value database for modern Linux. Retain the embedded architecture,
transactions, recovery, concurrent access and multi-process shared memory.
Reduce the amount of code and the number of abstractions required to
understand and maintain the library.

This file records the current modernization direction and session handover.
Read it together with AGENTS.md. Keep it current as work progresses.

## Target platform and compatibility

- Linux and POSIX, with modern GCC and Clang.
- C17 is the current build standard; use standard C11/C17 facilities.
- GNU Make is the supported build system. Do not reintroduce Autotools.
- Windows and obsolete operating-system support are out of scope.
- Native lock-free atomics suitable for process-shared memory are required
  for the planned atomic implementation.
- Backward compatibility with historical Berkeley DB APIs, ABIs, database
  formats and shared-region layouts is not a requirement for this
  modernization effort. Changes to current formats should nevertheless
  be deliberate, documented and tested.
- Keep existing database features unless their removal is explicitly agreed.
  Removing portability code is not the same as removing database features.

The existing AGENTS.md describes an older release policy with frozen LTS
formats and ABI, and FreeBSD/EC2 testing. These provisions need reconciliation
with the maintainer's current modernization direction. Do not infer permission
to change published release branches, release tags or backport policy from
this manifest. The active modernization branch is `lts`, not necessarily a
versioned `lts/<base>` release branch.

## Engineering principles

- Prefer standard language and library facilities to custom equivalents.
- Prefer simple, explicit C over macros, unnecessary typedefs, wrappers,
  callbacks and layers of indirection. Use one name per object/type where
  practical. Do not cast malloc's return value in C.
- Before refactoring a function, verify that it has callers. Use cscope
  (cscope -dL -3 function_name), git grep and the actual build manifest.
  Check indirect references as well as direct calls. Prefer deleting dead
  code to modernizing it.
- Remove unused function arguments when the signature and all callers can
  be changed. Preserve required callback and function-pointer signatures;
  mark genuinely unused parameters with `__attribute__((unused))`.
- Remove unused local variables and dead assignments. Preserve any necessary
  side effects. Move configuration-specific variables into their relevant
  conditional blocks. Do not annotate dead locals merely to silence warnings.
- Do not restore COMPQUIET or add equivalent warning-suppression macros.
- Use standard assert() for internal invariants and _Static_assert() for
  compile-time checks. Never rely on assertions for validation of external
  input, required side effects or recoverable runtime errors.
- Prefer small, focused commits. Do not mix mechanical cleanup with changes
  to synchronization, algorithms or persistent data structures.
- Checked-in C headers and generated sources are authoritative. Edit them
  directly, including src/dbinc_auto/. Do not regenerate them from old
  PUBLIC/EXTERN comments or upstream scripts.

## Working state (2026-12-14, end of session)

Repository: bjornaugestad/libdb
Branch: lts
Last remotely verified commit: b427e10aa0b94bb629ecfefe233fda879bae07df
Commit subject: Enable code by default

Always resolve the current branch tip before examining code or producing a
patch. Do not use the GitHub default branch as a substitute for `lts`.

Completed or in progress:

- Direct GNU Make build, using separate compiler/mode build directories.
- Large-scale K&R-to-ANSI conversion; signature/order audits found no
  detected reordered arguments among the successfully matched definitions.
  Some conversion defects were fixed manually. Inactive platform branches
  still contain old-style definitions; the entire tree is not certified.
- COMPQUIET removal and subsequent compiler-warning cleanup. The last
  supplied GCC/debug warning list contained 150 unused parameters, down
  from roughly 405 warnings earlier. More edits have landed since that
  list; the current warning count is not verified.
- Removed DB_WIN32 branches (a867bf1), remaining Windows conditionals
  (6560faa), and a group of obsolete OS-specific branches (9eed1c28)
  using unifdef. Residual comments, files, build entries and platform
  macros may remain. The latest full build/test status is not known.
- A page-offset cleanup was prepared to avoid null-pointer arithmetic in
  P_OVERHEAD and to use offsetof in the old header template. Verify its
  presence in the current tree rather than applying an old patch blindly.

### Progress since the initial manifest

- Native atomics are a mandatory platform capability, not a feature switch.
  Removed mutex emulation and non-atomic fallbacks (93b8f3b4), the legacy
  GCC __sync backend (3aaed0f3), and all remaining alternative backends and
  duplicate prototypes (907e8622).
- The maintainer verified that __os_atomic_cas_ptr and __os_atomic_cas_64
  had no callers in the checkout. Four historical coverage runs also
  recorded zero calls. Both definitions and active prototypes are gone at
  the current tip. Do not reintroduce or modernize these dead functions.
- os_atomic.c has shrunk from 2,417 to 124 lines, with 11 remaining
  functions. The active GCC/Clang __atomic implementation is unchanged
  in substance. It still uses db_atomic_t's volatile int value member
  and unnecessary ENV arguments. The actual C11 migration is pending.
- db_config.h has shrunk from 699 to 93 lines (141 original active macro
  definitions before the cleanup). Autoconf boilerplate and numerous
  mandatory C/POSIX facility switches are gone. Some standard-library,
  platform and mutex flags remain, as do the database feature flags.
- Removing HAVE_EXECINFO_H exposed a missing include. The maintainer
  added an explicit execinfo.h include and reported a successful build.
  No fresh full test matrix or current warning count has been supplied.
- Some HAVE_SYSTEM_INCLUDE_FILES and STDC_HEADERS cleanup was discussed
  and performed locally. At the verified remote tip both definitions
  remain in db_config.h, and Tcl sources still have guarded includes.
  Check the current checkout before removing the definitions.

## Next steps

1. Establish the current build/test baseline.
   - Resolve the current branch tip, inspect local changes and obtain the
     latest GCC/Clang build and test results. Fix regressions before
     behavioral changes. The full sanitizer matrix is not yet green or
     verified at this revision.

2. Complete the C11 atomic migration in three focused commits.
   - Remove ENV from the six remaining modification functions (inc, dec,
     cas, add, fetch_add, exchange), their prototypes, macro wrappers and
     all callers. Check for argument evaluation side effects and newly
     unused locals/parameters. Preserve return conventions.
   - Replace db_atomic_t with _Atomic int and use <stdatomic.h>. Rename
     conflicting legacy macros, notably atomic_init and
     atomic_compare_exchange, before including the standard header.
     Distinguish initial construction from subsequent atomic stores.
     Audit direct .value accesses, aggregate copies/initialization and
     all shared-region allocation and alignment assumptions.
   - Preserve ordering: initialization/store-reset relaxed, read acquire,
     read_relaxed relaxed, store release, inc/dec acq_rel, CAS/add/
     fetch_add/exchange/fence seq_cst. CAS returns success and takes the
     expected value by value. inc/dec/add return the new value; fetch_add
     and exchange return the old value. Preserve signed wraparound without
     introducing signed overflow outside the atomic operation.
   - Require ATOMIC_INT_LOCK_FREE == 2; verify process-shared behavior,
     alignment, lifetime and initialization on the supported Linux targets.
     Lock freedom by itself does not prove process-sharing correctness.
   - Replace obsolete wrappers with direct standard operations or minimal
     static inline helpers that preserve the existing return semantics.
     Delete os_atomic.c, its remaining prototypes and its build entry once
     all callers have migrated. Search the tree for stale symbol aliases.
   - Two draft local tools were supplied: atomic-env-cleanup.py and
     atomic-c11-cleanup.py (stages 2 and 3). They are not verified against
     the full current checkout. The stage 3 script explicitly expects
     the two now-deleted CAS functions; it MUST be revised before use to
     allow deleting os_atomic.c instead. Revalidate both scripts against
     the latest sources before applying any generated patches.

3. Audit memory pool synchronization after the atomic migration.
   - src/dbinc/mp.h documents races as acceptable because mutexes are
     costly. Review actual readers and writers, not merely the comments.
     Candidates include nreg, nbuckets, pages, put_counter, deadfile,
     priority, file_written, no_backing_file, unlink_on_close and stats.
   - Use relaxed atomics for independent counters where appropriate.
     Where fields form an invariant, use a suitable synchronization
     protocol rather than merely making each field atomic.
   - Review BH.wired, BH.gen, the optimistic-read protocol and the
     asynchronous completion fields io_ret/done. Volatile and fences
     alone do not make concurrent plain accesses race-free in C.
     Widening the generation counter may reduce ABA risk but is not a
     complete correctness fix. Audit the page-byte access protocol too.
   - Replace function-like macros with typed functions where justified,
     including MP_GET_BUCKET; prefer standard compile-time assertions.

4. Finish platform and configuration cleanup.
   - Resolve mandatory platform switches to their supported branches
     before deleting their definitions. A grep restricted to the first
     line of #if directives misses continuations, ordinary macro use,
     build-system use and some templates. A successful build alone does
     not prove that the correct branches were retained.
   - Use explicit system includes where needed. Tcl's tcl.h is an external
     dependency, not a standard system header. Preserve its inclusion in
     any retained Tcl binding sources.
   - Inventory obsolete templates (including src/dbinc/db_int.in and
     src/dbinc_auto/int_def.in), source files, platform macros and build
     entries. Verify that nothing still consumes them before removal.
   - Preserve real database features and optional facilities such as
     io_uring until separately decided. Reduce db_config.h to real choices.

5. Simplify mutexes and shared-memory support.
   - Prefer POSIX pthreads. Preserve process-shared synchronization,
     recovery behavior and required mutex/latch semantics.
   - Review the currently enabled hybrid/assembly mutex implementation
     before replacing it. This is a separate behavioral change.

6. Replace DB_ASSERT with standard assert().
   - The old macro uses DIAGNOSTIC rather than NDEBUG and accepts ENV.
     Its custom global assertion callback can return after a failure.
   - Audit call sites for side effects, expression-context use and callback
     dependencies. Replace the macro, remove the custom assertion handler,
     db_env_set_func_assert and j_assert if no longer needed.
   - Keep __os_abort where it serves other legitimate purposes.

7. Finish warnings and test failures.
   - Repeat warning cleanup on all supported compiler/build combinations.
   - Make warnings errors once the build is clean.
   - Resolve outstanding runtime failures before declaring the library
     stable. Do not confuse successful compilation with successful tests.

## Tcl and test infrastructure: decision pending

The direct Makefile builds the C/CuTest suite, not the Tcl bindings or
Tcl tests. The historical Tcl suite is substantial and worth preserving
while synchronization and recovery code are changing. test/MANIFEST
lists a five-test Tcl CI subset (lock001, txn001, test001, ssi001, ssi002)
and mentions roughly 400 tests in the extended suite. test/tcl/test.tcl
loads the Tcl extension via tcllib. Existing test/tcl/include.tcl still
contains old build-system substitutions.

Proposal: retain Tcl bindings as test infrastructure, regardless of
whether Tcl is offered as a supported public language binding. Consider
adding a separate check-tcl target to GNU Make with explicit dependencies
and a generated test configuration appropriate for the new build system.
The maintainer has deferred this decision. Do not remove the Tcl suite,
claim it is covered by make check, or implement a new build target without
agreement.

## Known test issues to recheck

Earlier test runs reported the following. They are historical observations,
not verified failures at the current tip:

- TestDbTuner: ASan read beyond a test buffer in store_db; the requested
  DBT size can exceed the allocated data buffer. The same test also had
  substantial leaks. Review key-buffer sizing and cleanup as well.
- TestDbHotBackup: leaks involving directory lists and other allocations.
- UBSan: null source pointer in a zero-length memcpy in __db_pitem_nolog
  (src/db/db_dup.c). Empty DBTs must remain valid where allowed.
- UBSan: null-pointer offset arithmetic through P_OVERHEAD in B-tree open.
  A corrective patch was prepared; verify current state.
- TestChannel: repmgr_start failures with return code -30975, and timeout
  in one debug run. Diagnose from a fresh run.
- TSan: replication statistics race between st_msgs_sent updates and a
  whole-struct copy of statistics. Review synchronization and recovery
  constraints before selecting a fix.

## Longer-term cleanup

- Replace overly general cursor-walk callback signatures with a minimal
  signature and operation-specific context where appropriate. A void *
  context or a tagged union is preferable to a union of unrelated arguments.
- Reconsider the manual virtual-method and callback abstractions where they
  add complexity without a real need for polymorphism.
- Remove application identifiers using reserved double-underscore prefixes.
  Distinguish public API, library-internal functions and static functions.
- Simplify page-layout macros and historical format structures; explicitly
  check any required layouts and invariants.

## Practical workflow

The maintainer works in a local checkout, supplies compiler/test logs and
pushes changes. Agents should read the latest remote source and provide
small reviewable patches for local application, unless instructed otherwise.
Do not overwrite concurrent maintainer edits. Do not claim a full build or
patch validation that was not actually performed.

Useful commands (from the repository root):

```sh
git status --short
git log -1 --oneline
git diff --check
make gcc_debug
make check-gcc_debug
make check-clang_debug
make check-gcc_release
make check-clang_release
```

The current Makefile also supports asan, ubsan, lsan, tsan and san for both
compilers. Recheck the Makefile if targets have changed.

For mechanical platform cleanup, use unifdef with explicitly selected
macros, excluding src/db_config.h from the transformation. Inspect the diff,
check for remaining references, and compile after each batch. Do not pass
all legacy config definitions to unifdef indiscriminately. Multiline
preprocessor conditions may require manual cleanup. When using numbered
sed ranges, first verify the exact file revision. Write generated changes
to a temporary file and replace the original only after success.

When resuming in a new session, read AGENTS.md and this file, resolve the
current `lts` tip, and obtain the latest build/test results. Start with the
three-stage C11 atomic migration unless the maintainer has already applied
it locally. The dead pointer/64-bit CAS functions have been removed; do
not spend time implementing them. Leave the Tcl policy decision open.
