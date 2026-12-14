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

## Working state (2026-12-14)

Repository: bjornaugestad/libdb
Branch: lts
Last remotely verified commit: 9eed1c2821680f779a0cb0c30d129306f04a0293
Commit subject: removed support for other obscure OS-es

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

## Next steps

1. Finish platform cleanup.
   - Verify the latest unifdef changes and compile before proceeding.
   - Inventory remaining preprocessor macros, platform-specific sources,
     obsolete declarations, comments and build entries.
   - Eliminate conditional support for mandatory C/POSIX facilities such as
     memcpy, snprintf, standard headers, pread, pwrite and pthreads.
   - Preserve optional Linux facilities (e.g. io_uring) and database feature
     switches until a separate decision has been made.
   - Treat db_config.h as a legacy Autoconf output. Gradually reduce it to
     real configuration choices, moving appropriate choices to Makefile.
   - Do not blindly define every HAVE_* macro or resolve every currently
     undefined macro: some represent meaningful features or build modes.

2. Replace the atomic abstraction with standard C atomics.
   - At the reviewed pre-cleanup revision, __os_atomic_inc had nine
     identical declarations and nine platform-dependent implementations.
     os_atomic.c was about 2,417 lines. Only mutex emulation needed ENV.
   - The goal is a minimal _Atomic int-based implementation (or other
     explicitly chosen standard atomic types) using <stdatomic.h>.
   - Require ATOMIC_INT_LOCK_FREE == 2 for the int-based shared atomics.
     Verify alignment, lock freedom, object lifetime, initialization and
     inter-process behavior on supported Linux targets. The C macro alone
     does not establish process-sharing correctness.
   - Audit all .value accesses, 64-bit and pointer atomics, compare/exchange
     return conventions, signedness/overflow, initialization and every
     memory-ordering contract. Retain the existing ordering guarantees
     unless a change is separately justified. Do not implement signed
     post-add arithmetic that can overflow outside the atomic operation.
   - Remove obsolete assembler, compiler-version probes, duplicate
     declarations, mutex emulation and unnecessary ENV arguments once
     their replacements are validated. Avoid names that collide with
     standard <stdatomic.h> macros.

3. Simplify mutexes and shared-memory support.
   - Prefer POSIX pthreads. Preserve process-shared synchronization,
     recovery behavior and required mutex/latch semantics.
   - Review the currently enabled hybrid/assembly mutex implementation
     before replacing it. This is a separate behavioral change.

4. Replace DB_ASSERT with standard assert().
   - The old macro uses DIAGNOSTIC rather than NDEBUG and accepts ENV.
     Its custom global assertion callback can return after a failure.
   - Audit call sites for side effects, expression-context use and callback
     dependencies. Replace the macro, remove the custom assertion handler,
     db_env_set_func_assert and j_assert if no longer needed.
   - Keep __os_abort where it serves other legitimate purposes.

5. Finish warnings and test failures.
   - Repeat warning cleanup on all supported compiler/build combinations.
   - Make warnings errors once the build is clean.
   - Resolve outstanding runtime failures before declaring the library
     stable. Do not confuse successful compilation with successful tests.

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
all legacy config definitions to unifdef indiscriminately.

When resuming in a new session, read AGENTS.md and this file, resolve the
current `lts` tip, and obtain the latest build/test results. Start with the
remaining mandatory C/POSIX compatibility branches, unless the maintainer
has already completed that step.
