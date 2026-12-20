# RFC 0016: Type and header decomposition

- **Status:** Draft
- **Type:** Prospective
- **Date:** 2026-12-20
- **Tracking:** [TODO.md](../TODO.md)
- **Source baseline:** `68eee2b129bcb8852fbcc282f7fdc1318da98e82` (lts)

## Summary

Decompose libdb into explicit, independently understandable C types and
modules. Every independently used named struct has one native struct
tag, one owning header, and one associated implementation file. Remove
struct typedef aliases, the central forward-declaration list, artificial
header dependencies and runtime megamacros. Use a hybrid migration:
extract low-dependency foundations and value types first, then complete
individual subsystems vertically.

This is a structural refactoring. It does not propose a new access method,
transaction model, disk format, logging protocol or synchronization design.

## Motivation

The source baseline contains 2,731 lines in src/db.h, 733 in
src/db_int.h, 1,141 in src/dbinc/db_page.h, 1,157 in src/dbinc/rep.h
and 955 in src/dbinc/mp.h. src/dbinc/db_forwards.h contains 54
struct typedef aliases. Other headers and translation units depend on
these files for definitions that often have no connection to their
actual responsibilities.

Existing efforts have introduced db_dbt.h/.c, db_lsn.h/.c,
db_msgbuf.h/.c and db_env.h/.c. Some definitions, however, are still
in db.h or depend on db_forwards.h. These are useful pilot modules,
not yet the final architecture.

The practical costs are:

- large recompilation fan-out for small changes;
- aliases that make the identity and users of types harder to find;
- hidden dependencies created by macros and umbrella includes;
- unclear ownership of object state, invariants and functions;
- difficulty testing small components without large parts of the engine.

## North-star check

Preserve embedded/no-server operation, transactions and ACID guarantees,
all existing access methods, crash recovery and multi-process behavior.
Keep the current on-disk, log, wire and shared-region representations
unchanged by default. Current modernization policy need not preserve
historical Oracle/BDB compatibility indefinitely, but this RFC does not
authorize any implicit change to a current representation or published
release line.

Public source API names may need a deliberate migration when struct
aliases are removed. Document affected consumers, including Tcl/C++ and
tools; require approval for public API changes. Binary ABI and layout
must not change merely because a file or declaration moved. Any intended
format, layout, exported symbol-set or source API break requires separate
review and evidence. New functions extracted from macros/inlines can add
symbols; include these explicitly in the expected ABI delta.

## Design

### 1. Ownership and naming

An independently used type has one canonical name. For example
`struct db_lsn`, not `struct __db_lsn` plus `DB_LSN`.

A type owns:
- its complete definition and public-to-module declarations in its header;
- natural operations, initialization and cleanup in its associated .c;
- field invariants, ownership and synchronization documentation;
- any directly type-dependent compile-time layout expressions.

Every independently used named struct gets a .h/.c pair, even when the
definition is small. A pure data record does not justify invented
accessors or dummy functions; its .c may initially contain only its owning
header. Named nested or implementation-local aggregates are kept local if
they are genuinely not independent types. Track that exception rather
than silently creating duplicate or anonymous replacements.

An operation that coordinates multiple types belongs in the appropriate
algorithm/subsystem module. A single type's .c is not a requirement to
consolidate thousands of lines of unrelated cross-subsystem algorithms.

Use the same basename for the type's files unless the maintainer approves
a clear naming exception. Do not merge similarly named but distinct
objects (public DB_ENV versus private ENV; per-process DB_REP versus
shared REP). Choose their final names before renaming.

### 2. Header contracts and dependencies

Headers include all standard and project declarations they require,
directly. They compile in isolation with the supported language and
feature configuration. No header relies on include order or includes a
large umbrella merely for one type. An implementation includes its own
header and its actual dependency headers.

By-value members, sizeof/alignof/offsetof, and member dereference need
complete type definitions. Pointer members do not. A pointer-only tag
can be introduced by its declaration in a file-scope struct definition;
use an explicit local forward declaration when a prototype would
otherwise introduce a prototype-scope tag or when C requires it.

Example of the desired distinction (illustrative names):

~~~c
struct db_env {
    struct db_env_impl *env;
};

struct db_env_impl {
    struct db_env *dbenv;
};
~~~

These are two independent pointer relationships, not a requirement
that their headers include each other. Implementation files that
dereference the pointers include the complete definitions. The present
ENV and DB_ENV types have this relationship. A mechanical ban on every
forward declaration would force unnecessary representation changes or
fragile include ordering; the ban is on artificial shared catalogs and
unnecessary declarations. If a complete-type dependency cycle appears,
inspect the type model rather than cover it with include guards.

The public db.h may remain a conventional umbrella for client programs,
containing public includes and genuinely API-level declarations only.
Install the complete set of required public headers. Internal code
includes the actual owning header, not the public umbrella by default.
db_int.h becomes a temporary shim and is then deleted. db_forwards.h
loses entries as types move and is then deleted.

### 3. Scalar types and constants

src/dbinc/db_types.h contains primitive domain types (e.g. db_pgno_t,
db_recno_t, db_indx_t, db_timeout_t, roff_t and db_mutex_t). It may include
standard/POSIX type headers, never another libdb object header. Eliminate
redundant standard-type aliases in separately reviewed changes.

src/dbinc/db_limits.h contains independent named compile-time constants:
numeric limits, sizes, defaults, units, flags, error/status codes and
format/protocol identifiers, grouped by responsibility. Keep their values
and types stable. Do not use static const as a blanket replacement for
C17 integer constant expressions. Enum members stay with their owning
enum; expressions needing a complete struct remain with that struct.
Build/configuration flags, guards and required preprocessor constructs
are not runtime constants. Neither leaf header may depend on a libdb
object header. These rules prevent a new central dependency monster.

### 4. Function and macro policy

Runtime behavior belongs in typed C functions. Extract standalone
general-purpose families (flag words, alignment, byte order, time and
numerics) into small focused .h/.c pairs, reusing suitable existing
modules. Do not create a miscellaneous utility umbrella.

Prioritize macro-generated types and macros that capture caller locals,
hide jumps or return, modify state or disguise synchronization. Preserve
argument evaluation count and order, implicit branches, return codes,
resource cleanup, and lock ownership. Shared queues in particular depend
on region-relative offsets, layout and sentinel semantics. Convert each
concrete queue type with tests before deleting the corresponding macro.

Prefer normal external functions. Small typed static inline helpers are
permitted in their owning header only when justified by a measured hot
path or language requirement, not as a new blanket convention. Keep
compile-time facilities needed for C17 semantics.

### 5. Contracts

Internal pointers are non-NULL by default. A genuinely optional pointer
has documented semantics. Lack of a literal NULL caller is a useful
candidate signal, not proof about runtime values or indirect calls.
Introduce assertions for programmer errors in separately reviewable
commits; verify calling and lifetime contracts. NDEBUG is the standard
assertion switch; diagnostic switches with other purposes are separate.

Never rely on assertions alone for recoverable errors or untrusted input.
Keep necessary side effects outside assertion expressions. In particular,
assertions do not provide synchronization or process-shared safety.

## Migration strategy

0. **Baseline:** record build/test and warning/sanitizer state, size/
   alignment/offset/ABI evidence, recovery and multi-process behavior.
   Implement standalone header and installed-consumer checks. Measure
   include fan-out with existing dependency files.
1. **Foundations:** complete db_types.h, create db_limits.h, split
   general-purpose functions, replace type-generating and control-flow
   macros that obstruct the type inventory. Keep old includes as shims.
2. **Inventory:** use clang compilation database and AST, supplemented by
   source search and build/configuration inventory, to derive canonical
   types, complete-type dependencies, pointer-only relations, uses and
   storage/lifetime classes. Find strongly connected components; order
   complete-type dependencies from leaves toward users. Do not mistake
   one configuration's AST for the entire codebase.
3. **Pilot:** finish LSN first, then DBT and message buffer. Verify the
   definition, declarations, implementation, aliases, direct consumers,
   build/installation, focused tests and unchanged layout. Refine the
   pattern before scaling.
4. **Subsystems:** extract the remaining small types, then finish
   subsystems in dependency-informed vertical batches. Page, region,
   lock, log, txn, mpool, access methods and rep are candidate groups,
   not a verified fixed order. Move central DB/DBC and public/private
   environment objects as their dependencies become explicit.
5. **Retire shims:** remove obsolete typedefs and forward entries
   incrementally, remove db_int.h from translation units one at a time,
   and delete unused aggregate headers after checking all consumers.
   Keep the public umbrella if desired. Check actual include graphs,
   not merely the line count of db_int.h.

Each type extraction is a reviewable commit or small series. Do not
pack a namespace migration, macro behavior change and layout change into
one diff. Temporary aggregator includes may support staged builds but
must not introduce new dependence on the old monster.

## Verification

Required per extraction: diff review, no unexpected layout/API changes,
standalone-header check, successful relevant compiler builds and focused
tests. Periodically perform clean GCC/Clang debug and optimized release
checks, ASan/UBSan/LSan/TSan, crash-recovery, multi-process checks, public
consumer install tests and Tcl/binding checks where supported.

Do not run shared-port TestChannel instances concurrently. Record known
existing TSan failures rather than claiming a green baseline. An atomic
change to a single field is not proof of a correct multi-field protocol.
Measure performance for hot-path macro-to-function conversions with a
controlled before/after workload. No arbitrary inline/out-of-line
optimization solely to eliminate warnings.

Use the source-controlled Makefile and authoritative checked-in sources,
including dbinc_auto. Do not regenerate or change old release branches.
Maintain tests for all existing features. Increase coverage with focused
C tests, using existing Tcl tests as behavioral specifications where useful.

## Alternatives considered

**Horizontal extraction throughout the entire tree.** Establish the
foundations, isolate every struct in dependency order, finish macros,
then remove all umbrella headers. Consistent but broad in change scope;
it delays completion of useful, independent subsystems.

**Vertical extraction subsystem by subsystem.** Finish every part of
one subsystem, then move to the next. Produces smaller coherent milestones
and tests, but current db.h/db_int.h coupling and cyclic handle pointers
make it difficult to begin without a common foundation.

**Chosen hybrid.** Establish leaf headers and macro/type inventory first;
pilot small value types, then finish subsystems vertically and retire
shims incrementally. This avoids requiring a complete understanding of
the whole engine before making progress, while keeping dependencies
and correctness gates visible.

## Risks and open questions

- Public structs contain private data, callback tables and layout
  dependencies. Do not introduce opaque handles or split layouts as
  part of a simple extraction.
- Generated log arguments, nested queue heads and on-disk records may
  need special handling; preserve their representations. Do not create
  empty placeholder accessor APIs simply to enforce a file count.
- New public header files must be installed, and the public API migration
  communicated to Highlander/beep and other consumers.
- The universal constants header can cause unnecessary rebuilds; keep
  it a stable leaf, measure fan-out, and revisit ownership only if
  evidence warrants it.
- Existing races and undefined behavior may be exposed by refactoring.
  Maintain a separate correctness backlog; determine provenance, and
  fix independently where practical. Never hide defects by changing
  warnings, assertions or sanitizer settings.
- A prospective header/type diagram is not evidence of a verified
  dependency graph; build the actual inventory before ordering the
  major extractions.

## Completion criteria

- Each independent named struct has one tag and one .h/.c owner.
- No struct typedef aliases or central forward-declaration catalog.
- No cyclic includes, accidental transitive type dependencies or internal
  dependency on db_int.h; the obsolete aggregate header is removed.
- All relevant headers compile independently under supported configurations;
  installed public headers build and link real client code.
- Runtime megamacros are replaced; compile-time exceptions documented.
- Domain scalar types and independent constants are in their leaf headers.
- No unexplained ABI/layout/format changes or feature regression in the
  agreed test matrix. Known preexisting failures are explicitly tracked.
- Rebuild fan-out and baseline measurements are repeated and reported.

## Decision

The maintainer agreed to the hybrid direction on 2026-12-20 in discussion.
This written RFC remains Draft until the maintainer reviews and records
the decision and any conditions here. No code, representation or release
policy changes are approved by this document alone.
