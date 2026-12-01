# CLAUDE.md — hylix

hylix is a typed C++23 wrapper around the HiGHS solver: gurobipy's way of writing a model, held by the type
system, with HiGHS hidden behind one pointer and the fast paths a power user needs.

These rules apply to all code in this repository. Follow them by default and depart from one only when asked. If
existing code breaks a rule, raise it instead of silently working around it.

`docs/` holds what a user reads: the tutorial, the guides by task, the reference, and the explanation of the
design and of what the library does about HiGHS. Read `docs/README.md` and `docs/explanation/design.md` before the
first change. A change of what a user sees changes its page, its program under `examples/` and `CHANGELOG.md` in
the same commit. **Where a page and this file differ, this file holds.**

## Where HiGHS is read and where it is built

| what | where |
|---|---|
| HiGHS, to read | `/Users/felixkahle/Workspace/git/HiGHS` (`ERGO-Code/HiGHS`), its sources under `highs/`. Read, never built from, never changed |
| HiGHS, to build | the version `cmake/HylixDependencies.cmake` fetches and pins. It is the only HiGHS that is included or linked |
| the pattern of the build, the tools and the style | `/Users/felixkahle/Workspace/git/flowplix-cpp`, the owner's other C++23 library |

- **Everything comes through CMake.** No doc and no code points at a HiGHS, an Abseil or a GoogleTest that a
  package manager put on a machine, not even to read it.
- **Before stating what HiGHS does, read the body in the reference checkout,** not only the header. What reading
  does not settle is a probe: a small program against the pinned HiGHS, run under the guard, whose finding is
  then pinned by a test.
- **Every behaviour of HiGHS the library rests on is pinned by a test** that calls HiGHS itself
  (`hylix/backend/highs_behaviour_test.cc`), written before the code that rests on it.

## What comes first

1. **Correctness.** A wrong answer, a broken promise in a doc, undefined behaviour outside the cases this file
   accepts: nothing outranks fixing it.
2. **The type system, used in full.** An id per index space, an enum per choice, a type per outcome, a typed
   constant per setting. No string-keyed door into the solver, no `int` that means a status. Where the wrong
   call can be made not to compile, it is.
3. **Ergonomics. The bar is gurobipy.** Whatever reads well in gurobipy has a form here that reads as well.
   **The name stands in this file alone.** Nothing a user reads names it: no source, no
   comment, no example, not the `README.md` and not the guide under `docs/`. They say what the library does,
   not which product it resembles. `tools/check_sources.py` refuses the name in a source.
4. **Performance, for the power user.** An expression written inline allocates nothing; a row reaches HiGHS in
   one pass; HiGHS's own arrays are lent with no copy.
5. **Structure,** ranked with performance, never traded for it. Every file, type and function has one
   responsibility, named by its name. The folder tree shows the layers.
6. **How it reads.** Everything else in this file.

- **The cleanest design decides, not a measurement.** Measure at the end, as a record.
- **One rule, with its argument.** No dispatch on problem size, no fitted constants.

## The two halves

**A consumer never pulls a HiGHS header.** Everything of HiGHS stands behind one pointer.

- **The typed half** is headers: templates and small inline classes, read by the user's compiler.
- **The compiled half** is `.cc` files. **A `.cc` file exists for one reason: its code needs HiGHS.** Everything
  else stands in headers, `inline` and `constexpr` where it can be. The one other reason is a platform: where two
  systems need two bodies of one function, each stands in a `.cc` of its own and the build picks one, so that
  no source asks the preprocessor which system it is on.
- **Only a `.cc` file, or a file under `hylix/backend/`, includes a HiGHS header** (`"highs/…"`) or a header of
  `hylix/backend/`. The build proves it: every header of the two file sets is compiled alone, without HiGHS's
  include path.
- **No file of hylix includes a header of HiGHS's `parallel/` folder.** HiGHS's scheduler cancels a task by
  throwing and catching, in inline code of those headers. A copy of that code compiled here, without
  exceptions, cannot catch, and the linker may keep that copy for the whole program. The scheduler is reached
  through HiGHS's compiled calls alone.
- A template in a header reduces its argument to plain typed data (a span of terms, a `Bounds`) and calls a
  private, non-template member defined in a `.cc`.
- **No layout, no signature and no meaning of an inline function depends on whether assertions are on,** so
  code built with assertions links code built without.
- **Layers point down.** A header includes only headers of lower layers. A `.cc` file is above every header.
  Every name is in the one namespace `hylix`; the test library is `hylix::testing`. No folder is named
  `internal`, `detail`, `utils`, `helpers`, `common` or `types`.

## Language, tools and build

- **C++23**, `-std=c++23`, never the GNU dialect. Every change builds with **Clang and GCC**.
- **Heavy use of** `std::span`, `std::expected`, `std::optional`, `std::variant`, `std::ranges`, templates,
  concepts, the `<concepts>` header and type traits.
- **CMake 3.30 or later, through the presets** of `CMakePresets.json`: `clang-debug`, `clang-release`,
  `gcc-debug`, `gcc-release` and `lint`. Debug is with assertions, the standard library's own checks,
  AddressSanitizer for the whole build and UndefinedBehaviorSanitizer for hylix's own code; release is as a
  user's release build runs; `lint` is a Clang build with assertions in which `clang-tidy` reads every source of
  hylix as it is compiled, and whose tests are the checks no compiler makes. The compilers are `clang++`/`clang`
  and `g++-16`/`gcc-16`; a machine with other names writes a `CMakeUserPresets.json`.
- **The library is one target, `hylix::hylix`.** Its headers are two file sets in `CMakeLists.txt`: `HEADERS`,
  the lent set (the map `hylix/hylix.h` and the headers of what it lends), and `implementation`, the private set
  (every other header a lent header includes). A new header is added to the set it belongs to, in the order of
  its layer; a `.cc` to the sources; a test with `hylix_add_test(hylix/<path>_test.cc)`; an example with
  `hylix_add_example(<name>)` in `examples/CMakeLists.txt`; a benchmark with `hylix_add_benchmark(<name> …)` in
  `benchmarks/CMakeLists.txt`. Headers under `hylix/backend/` and `hylix/testing/` are in neither set and are
  never installed.
- **Dependencies are fetched and pinned, never taken from the machine:** Abseil, HiGHS and GoogleTest come by
  `FetchContent` in `cmake/HylixDependencies.cmake`, each the archive of a released version, pinned by its
  SHA-256. A dependency
  is added in the change that first uses it, with a comment saying what it is for, and must be widely used,
  sound and under a permissive licence.
- **Only what both standard libraries have is used.** Apple's libc++ lacks `std::views::enumerate`,
  `cartesian_product`, `chunk` and `stride`; the library writes its own view where it needs one.
  `hylix/foundation/standard_library_test.cc` uses each piece that is relied on.
- **Python tooling** (`tools/`) is declared in `pyproject.toml` and run through uv:
  `uv run python -m tools.…`.

### Every run goes through the guard

Every build, test, benchmark and script run that executes project code goes through
`~/.claude/memory-guard.sh <max megabytes> <max seconds> <command...>`:

```sh
~/.claude/memory-guard.sh 6000 900 cmake --preset clang-debug
~/.claude/memory-guard.sh 6000 1800 cmake --build --preset clang-debug --parallel 4
~/.claude/memory-guard.sh 6000 300 ctest --preset clang-debug --parallel 4
```

- Defaults are 6000 MB and 900 seconds; the first build of a preset compiles HiGHS and takes the longer limit.
  Never above 12000 MB without asking the owner.
- Give every agent brief the guard's path and this rule.
- **Never break code on purpose, and no mutation testing, in any form.** Whether a test can fail is judged by
  reading it.
- Do not run code that may not terminate: read it first. **A solve in a test carries a limit:** a time limit
  and, for a mixed-integer model, a node limit, both far above what the model needs.
- If a run is killed by the guard or by the system (exit 137), stop, find the cause by reading, and tell the
  owner before running it again.

### Done means

Each preset has a workflow that configures, builds and tests it. All five pass:

```sh
export CMAKE_BUILD_PARALLEL_LEVEL=4 CTEST_PARALLEL_LEVEL=4
~/.claude/memory-guard.sh 8000 3600 cmake --workflow --preset clang-debug
~/.claude/memory-guard.sh 8000 3600 cmake --workflow --preset clang-release
~/.claude/memory-guard.sh 8000 3600 cmake --workflow --preset gcc-debug
~/.claude/memory-guard.sh 8000 3600 cmake --workflow --preset gcc-release
~/.claude/memory-guard.sh 8000 3600 cmake --workflow --preset lint
```

The first four build the library, every header compiled alone, the tests, the examples and the benchmarks, and
run the tests. `lint` builds the same sources with `clang-tidy` reading each, where a finding fails the build
(`cmake/HylixLint.cmake`), and its tests are the checks no compiler makes (`cmake/HylixChecks.cmake`):
`clang-format --dry-run -Werror` over every source; the tools' own format, lints and tests; the source check
`tools/check_sources.py`; the check `tools/check_snippets.py` that the C++ a page shows is code of a program under
`examples/`; Doxygen, where a warning fails. The two variables bound the jobs of a build and of a test run.

**The five are run once per piece of work, at its end, before its commit. Not while work is in progress, and
not by every hand that touches it.** They build everything five times and take a quarter of an hour. Until the
work is finished, one preset is built and tested, `clang-debug`, which has the assertions and the sanitizers,
and of it only what the change touches; and the `lint` tree, which reads and checks only what changed:

```sh
~/.claude/memory-guard.sh 6000 1800 cmake --build --preset clang-debug --parallel 4
~/.claude/memory-guard.sh 6000 300 ctest --preset clang-debug --parallel 4 -R '<the tests of what changed>'
~/.claude/memory-guard.sh 6000 1800 cmake --build --preset lint --parallel 4
~/.claude/memory-guard.sh 6000 600 ctest --preset lint
```

A build of the `lint` tree reads each source that changed and each that includes a header that changed, and
nothing else, so the lint of a change takes seconds a file; what it finds is otherwise found at the end alone.
One check alone is `ctest --preset lint -R hylix_check_format`. `clang-tidy` is found on the path or in
Homebrew's `llvm` directory; elsewhere a `CMakeUserPresets.json` sets `HYLIX_CLANG_TIDY`.

## Style

**The Google C++ Style Guide for the forms of the code; the owner's own rules for names and for the layout.**
Names follow one line: **what is a type is `UpperCamelCase`, what is called or read is `snake_case`.**
`.clang-format` decides the layout (braces on lines of their own, four spaces, 120 columns, everything in a
namespace indented) and is not changed without the owner. Format before every commit: `clang-format -i <files>`.

| thing | form | example |
|---|---|---|
| type, concept, template parameter | `UpperCamelCase` | `LinExpr`, `LinearExpression`, `Handle` |
| value template parameter | `kUpperCamelCase` | `Grid<Handle, kRank>` |
| function, member or free | `snake_case` | `add_constraint()`, `sum()`, `lower()`, `is_free()` |
| variable, parameter | `snake_case` | `first_variable` |
| data member of a class | `snake_case_` | `backend_` |
| member of a plain struct | `snake_case` | `simplex_iterations` |
| constant, enumerator | `kUpperCamelCase` | `kInfinity`, `VariableType::kInteger` |
| macro | `HYLIX_UPPER_CASE` | only where nothing else does it |
| file | `snake_case.h`, `snake_case.cc`, `snake_case_test.cc` | `lin_expr.h` |
| iterator type | ends in `Iterator` | `GridIterator` |

- **Every function is `snake_case`,** a member or a free one, a maker, a property or an action:
  `model.add_constraint(...)`, `hylix::sum(x)`, `Bounds::between(0, 10)`, `bounds.lower()`, `bounds.is_free()`.
  Types, concepts and template parameters are `UpperCamelCase`. So a function never hides a type: a
  constraint's `bounds()` gives a `Bounds`. And the names the standard dictates (`begin`, `size`, `empty`,
  `format`) are no exception to anything.
  - A question starts with `is_` or `has_`: `is_free()`, `is_empty()`, `is_negated()`.
  - A property is a noun and costs what reading a field costs: `lower()`, `variable_count()`. A noun that
    would cost more gets a verb: `count_nonzeros()`.
  - The only names in another case are the ones a dependency dictates: `AbslStringify`, `AbslHashValue`,
    `AbslFormatFlush`, the `Append` of an Abseil sink, and GoogleTest's `SetUp`, `TearDown` and `GetName`.
    The name of a test, `TEST(BoundsTest, AnEmptyIntervalContainsNothing)`, is a name of a type and a
    sentence, and stays as it is.
  - A free function and a local variable can now share a name. Name the local for what it holds:
    `const LinExpr load = sum(weights);`, not `sum`.
- Full domain names: no `idx`, `tmp`, `cnt` or `pos`, and no `Manager`, `Helper`, `Util`, `Data`, `Info` or
  `Impl`. `LinExpr` is the one borrowed short name, gurobipy's.
- **Trailing commas.** A braced list of named members ends its last member with a comma, and so does every
  braced list that stands over several lines; the formatter then keeps one element per line. A short list of
  plain values may stand on one line without one.

  ```cpp
  const HighsVersion base{
      .major = 1,
      .minor = 16,
      .patch = 0,
  };
  ```

- Constructors of one argument are `explicit`, but these: one from a `std::initializer_list`, which is how a
  braced list of elements is written, and `Limit<T>`'s two, from its value and from `kNoLimit`, which is how
  a limit is written, as an optional is written as its value or as `std::nullopt`. A class says whether it is copyable, movable or neither.
- **What is not changed is `const`, a parameter passed by value included.** In a definition, a parameter the
  body does not change is written `const`, as a local is: `at_most(const double upper)`,
  `at(const std::size_t place)`, a lambda's parameters too, and a pointer as `const double* const`. A
  parameter that is moved from, stepped or written to is not. A declaration that is not the definition leaves
  the `const` out, since there it says nothing to a caller; `.clang-tidy` refuses it there.
- **`[[nodiscard]]` marks a result whose loss is a mistake:** a refusal or an answer that may be absent
  (`std::expected`, `std::optional`), a read, a maker, a value worked out for its own sake. **It is never put
  on a call made for its effect that also hands back a handle.** `add_constraint` and every other add give an
  id or a collection that most callers never look at again, as in gurobipy: a model adds hundreds of
  constraints and keeps none. No call of the library needs a `static_cast<void>` in ordinary use, and none
  is written where the result may simply be dropped, in a test either.
- No RTTI, no C++20 modules, no `using namespace`, no object of static or thread storage with a non-trivial
  destructor. The one exception is the object of thread storage in the compiled half that ends HiGHS's
  scheduler when a thread that solved ends (`hylix/backend/thread_scheduler.cc`, which carries the proof, and
  `docs/explanation/highs.md`): the order in which it is
  made is what makes its destruction safe, and it is pinned by a test.
- No inheritance, but a view from `std::ranges::view_interface`.
- A cast is written as what it is: a `static_cast` with the bound that makes it exact stated beside it.
  `-Wconversion` and `-Wsign-conversion` are errors.
- Indices and counts are `std::size_t` wherever they are computed with or passed. The 32-bit index of HiGHS
  exists only in the compiled files and in the columns they lend.

### Files

- **Every file starts with the two licence lines,** before anything else:

  ```cpp
  // Copyright 2026 Felix Kahle
  // SPDX-License-Identifier: MIT OR Apache-2.0
  ```

- **An include is a path from the root, never one beside the file:** `#include "hylix/expression/term.h"`, from
  every file, its own folder's included; `"absl/..."`, `"highs/..."`, `"gtest/..."`, `"gmock/..."` for a
  dependency.
- **Includes stand in three blocks, a blank line between them:** the standard's headers; then those of a
  dependency, Abseil, HiGHS, GoogleTest; then the library's own. This holds in a header, in a compiled file and
  in a test alike, and no include is lifted above the blocks: the header a file tests or defines is one of the
  library's own and stands among them. `.clang-format` orders and groups them so, and the gate fails on any
  other order.

  ```cpp
  #include <cmath>
  #include <string>

  #include "absl/strings/str_format.h"
  #include "gtest/gtest.h"

  #include "hylix/constraint/bounds.h"
  #include "hylix/foundation/number.h"
  ```

- **A header's guard carries a hash:** `HYLIX_<PATH>_H_<HASH>`, the path in upper case and a UUID drawn once,
  when the header is made, and kept for good. Make one with
  `uv run python -m tools.new_header_guard hylix/<path>.h`. No `#pragma once`.
- **The interface is written once, in the map.** `hylix/hylix.h` includes the lent headers and nothing else; a
  header is interface exactly where the map includes it, and a user includes that one header.

## Templates

- **Every template gets a `requires` clause.** `template<typename E> requires(LinearExpression<E>)`. No
  `typename` stands without one, private templates included, and a bare `auto` parameter is not written.
- A concept states what the body uses and no more. Concepts, the `<concepts>` header and type traits are the
  tools.
- No template parameter that no caller varies.

## Preconditions, checks and undefined behaviour

A condition is held by the first of these that fits:

1. **A design that has no precondition.** The wrong call cannot be written, or means something: a typed id
   per index space, an `enum class`, two things that must match travelling as one value, a function made total,
   a parameter not passed because the callee can read it, a move-only type, a constructor that establishes the
   invariant.
2. **A `DCHECK`, documented as `@pre`.** This is the form of every other precondition, public or private:
   checked in a build with assertions, taken as given in a release build. `CHECK`, which a release build pays
   for, exists and is strongly not preferred: it is written only with a `//` line saying why a release build
   must stop there. Each `@pre` line is one condition, and each has its `DCHECK` in the body, in the same order.
3. **A refusal, for data from outside.** A condition on a whole table of data the caller received and cannot
   hold by construction (a basis read from a file, a compressed matrix from another program) is refused with
   `std::expected`, in every build.

There are no checked and unchecked pairs: one function, one `@pre`.

**Every precondition has its `DCHECK`, always, an index included.** No access by an index is written without a
check that the index lies in range in front of it: in the accessor of every class that holds a column by id,
and equally where a view reads one of HiGHS's arrays through its data pointer, where the view that holds the
pointer holds the length too. "The loop's range proves it" is a reason the check never fires, not a reason to
leave it out. A condition stated in a doc and checked nowhere is a defect.

- **A broken precondition is a `DCHECK`, everywhere, a refused HiGHS edit included.** Decided by the owner: a
  caller who does not read a `@pre` is not paid for by every release build.
- **The check is written `DCHECK(condition) << message`,** with the offending values streamed into the message.
  The comparing forms (`DCHECK_EQ`, `DCHECK_GE`, …) are not written: they expand a compiler extension the
  warnings refuse. Never the `ABSL_`-prefixed forms.
- **Whether assertions are on is asked through `HYLIX_ASSERTIONS_ON`,** as `#if HYLIX_ASSERTIONS_ON`. Only
  `hylix/foundation/attributes.h` names `NDEBUG`.
- **HiGHS checks nowhere for NaN,** so "not NaN" is this library's own `@pre` on every number it takes, with
  nothing behind it.

**Where undefined behaviour is accepted.** Only here, each stated under `@pre` on the function it concerns:

| condition | broken in a release build |
|---|---|
| an id is one of the model's and was not removed | a read or a write out of bounds, or of another variable |
| a coefficient, a cost or a bound is not NaN; a coefficient and a cost are finite | whatever HiGHS makes of it |
| a coefficient lies below the model's `kLargeMatrixValue` in size; a lower bound lies below its `kInfiniteBound` and an upper above the negative of it | HiGHS refuses the edit. A refused change leaves the model as it was. A refused add leaves the ids one ahead of what HiGHS holds, so every later read or edit by id reaches another element, or past the last |
| the model's counts stay below `2^31` | a wrapped index inside HiGHS |
| a view is read before what it views is changed or destroyed | a stale or dangling read |
| a key handed to `Keyed::operator[]` is one of the map's; an index handed to a `Grid` lies within its extent | a read past the table, or the id of another variable |
| a `Model` that was moved from is only destroyed or assigned to | a null pointer read |
| no member of a `Model` is called from a handler of a run of that model | whatever HiGHS makes of an edit under a running solve, or a lock taken twice |
| a `Model` is used by one thread at a time | a data race in the model and inside HiGHS |
| a forked child of a thread that solved does not solve, and leaves by `_exit` or `exec` | a run on a scheduler whose threads the child does not have |
| nothing the library is handed throws: a handler, a polled function, a projection, a hook that prints or hashes a key | an exception passing through code built without them: a model in a state nothing describes, or the end of the program |
| the value of a setting is not NaN, is an enumerator of its enum, and lies within the range the setting's doc gives | HiGHS refuses the value and the setting stays as it was, or keeps it, and what a run then does is whatever HiGHS makes of a value its own code excludes |
| inside the library: a pointer marked `HYLIX_RESTRICT`, a condition under `HYLIX_ASSUME` | whatever the compiler made of a false fact |

**No exceptions.** Everything of hylix is built with `-fno-exceptions`. No `throw`, `try` or `catch`.

- `std::expected<T, E>` for a call that can be refused; `std::optional<T>` for an answer that may be absent;
  both `[[nodiscard]]`. "No feasible point exists" is an outcome, never an error. No `expected` inside an
  `expected`.
- A type whose making can be refused has a static maker and no constructor that could fail.
- A failed allocation ends the program.
- HiGHS is built with exceptions and throws and catches inside itself. hylix catches nothing.

**Messages** are lower case, have no trailing full stop, and give the offending values.

| kind | form | example |
|---|---|---|
| `DCHECK` of a precondition | `` called `Type::Function` `` + the violated condition | ``called `Model::set_bounds` with variable 7, which was removed`` |
| `DCHECK` of an invariant | what should hold, with "should" | `highs should accept a row whose data was checked` |
| the text of an error value | what went wrong, no type name in front | `row 9 starts at 14, before row 8 ends at 17` |

A function never takes its caller's name, or any other text that exists only to end up in a message.

## Pointers, views and ranges

**Sequences are `std::ranges`.** Everything the library lends as a sequence, and every walk inside it, is a
range. **Iterators and ranges are implemented for everything where it makes sense.**

- A walk is a view class named for what it walks (`RowEntries`, `Selection`, `GridEntries`), derived from
  `std::ranges::view_interface`, with an iterator class named `…Iterator`.
- Each is held to the strongest concept its shape allows by a `static_assert` beside it
  (`std::ranges::random_access_range` and `sized_range` for a column or a block of ids, `forward_range` for a
  filtered selection, a sentinel type where the end is a condition), and marked `enable_borrowed_range` where
  its iterators stay valid without it.
- Where a sequence is one standard view over another, it is written with `std::views`. Algorithms are the
  `std::ranges::` ones, with projections.
- An adaptor chain stays in a hot loop only where the generated code is as tight as the loop it replaces.
- Access to a structure's parts goes through a view, never a copied-out `std::vector` and never a callback.
  An event of a run (a log line, a new incumbent) is not access to a structure and is a handler.
- The catalogue of the library's ranges is `docs/reference/ranges.md`. A new range gets its row.

**`std::vector<bool>` is banned.** A flag per variable or per constraint is a `std::uint8_t` in a private column.

**The interface speaks ids; the storage is private.** No typed table (`IdVector`, `IdSpan`) is lent. A class
that holds a value per id keeps a private `std::vector` or `std::span` and has accessors that take the id or
the handle, each with its `@pre` and its `DCHECK`.

**Pointers.** A stored pointer never owns, the one `std::unique_ptr<Backend>` of `Model` aside.

- A class that keeps a pointer states under `@invariant` what it points to, who owns that, that it is never
  null, how long it must stay alive and unchanged, and what must not be written through another path while the
  object is in use.
- A pointer is `DCHECK`ed non-null once, in the constructor.
- A parameter used only during the call is a reference. A pointer is what a class keeps.
- A function that lends such a class is marked `HYLIX_LIFETIME_BOUND`.
- A class that writes through a pointer is movable and not copyable; one that only reads is copyable.

## Attributes and compiler hints

**Every attribute the code uses is a macro of this project, defined in `hylix/foundation/attributes.h` and
nowhere else.** The code never spells a compiler extension, and it does not use Abseil's attribute macros.

| macro | means |
|---|---|
| `HYLIX_ALWAYS_INLINE`, `HYLIX_NOINLINE` | always inlined (the force inline); never inlined |
| `HYLIX_COLD` | rarely called: the building of a failure |
| `HYLIX_RESTRICT` | what this pointer points to is reached through it alone while it is in use |
| `HYLIX_LIFETIME_BOUND` | what is returned must not outlive this argument or object |
| `HYLIX_ASSUME(condition)` | the condition holds: checked with assertions on, taken as given without |
| `HYLIX_PREDICT_TRUE(x)`, `HYLIX_PREDICT_FALSE(x)` | the usual value of a branch's condition |
| `HYLIX_UNREACHABLE()` | control never comes here: checked with assertions on |
| `HYLIX_NO_UNIQUE_ADDRESS` | this member takes no room of its own where its type is empty |
| `HYLIX_API` | this class or function is part of a shared hylix's interface |
| `HYLIX_ASSERTIONS_ON` | 1 where `DCHECK` checks, 0 where it does not |

- `HYLIX_RESTRICT` stands where an invariant written on a type proves it, with a `//` line naming that
  invariant. Never on a pointer that comes from a caller of the library.
- `HYLIX_NOINLINE`, `HYLIX_ALWAYS_INLINE` and `HYLIX_COLD` each carry a comment saying why. An inlining hint is
  added at the end, where the generated code shows a call it removes.
- A new word is one more macro in that file, with its doc and its test.
- Attributes of the standard that every compiler takes under the standard's own name (`[[nodiscard]]`,
  `[[maybe_unused]]`) are written as they are. One that a compiler takes only under a name of its own is a
  macro: `[[no_unique_address]]` is `HYLIX_NO_UNIQUE_ADDRESS`, since MSVC wants `[[msvc::no_unique_address]]`.

## Abseil, printing and hashing

**Abseil is supported and used:** `DCHECK` and `CHECK`, `absl::StrCat` and `absl::Format`, `absl::Hash`,
`absl::flat_hash_map`, `absl::AnyInvocable`. Not used: `absl::Status`, `StatusOr`, `absl::optional`,
`absl::Span`, the attribute macros.

A type prints or hashes when something uses it or when it plainly makes sense, and then all that apply.

**Printing: three, the second and third delegating to the first.**

- **`AbslStringify`**, a `friend` function template in the class, is how the value prints.
- **`std::formatter`**, a specialisation that formats `absl::StrCat(value)`.
- **`operator<<`** on `std::ostream`, which streams `absl::StrCat(value)`.

**Hashing: two, the second delegating to the first.**

- **`AbslHashValue`**, a `friend` function template that combines the members `operator==` compares.
- **`std::hash`**, a specialisation that returns `absl::Hash<T>{}(value)`.

The delegating ones hold no logic. All are written out per type: no macro stamps them, no base class hides
them.

**Formatting code is never inlined.** Every function that turns a value into text is marked `HYLIX_NOINLINE`:
the `AbslStringify` hook, the formatter's `format`, `operator<<`, and any helper that writes text
(`stringify_number`). A hook inlined into its caller is code that caller carries for nothing, wherever the
caller stands. The hooks are templates over their sink, so they stay in headers; the mark is what keeps them
out of the code around them. This rule is its reason, so a printing function carries the mark without a
comment of its own.

- **Not `HYLIX_COLD`.** That mark says how often a function runs, and tells the compiler to build it for size
  and to lay out every branch that reaches it as the unlikely one. How often a value is printed is the
  caller's business: a program that writes out a model prints in its hottest loop. `HYLIX_COLD` is for what
  the library knows to be rare, the building of the message of a failed check.
- Hashing is not printing: a hash runs inside a table's loop and is left to the compiler.

## Design

- **Invalid states are unrepresentable,** by types where it pays and by `DCHECK` where it does not. No `bool`
  means "step X has run": a typestate or an enum. A decision over cases is a `std::variant` with one
  `std::visit`, or an enum and a `switch`.
- **Ids are their own types,** one per index space, `explicit` both ways, and they print and hash. An id is
  given once and never reused. Identity and expression are two types: `VariableId` compares, `Variable` builds
  constraints.
- **What differs by a word is written once.** Two classes that are the same but for a name are one class
  template and two aliases: the ids are `TypedIndex<Space, Integer, Sentinel>` over a tag per index space, not a class each, and a
  space is declared in one line by `HYLIX_DEFINE_INDEX_SPACE(Space, Index, word, ...)`, the one macro outside
  `attributes.h`. The types stay as distinct as hand-written ones. This is "one fact, one place" for types, and it holds before
  the second copy is written, not after the fourth.
- **Every setting is typed.** One constant per HiGHS option the library lends, and no function takes an
  option's name, not as an escape hatch either.
- **Every name is optional,** absent unless given, and where none is given no string is made.
- **hylix changes no default of HiGHS.** What HiGHS does untold, hylix does untold.
- **The model lives in HiGHS.** `Model` is a facade and keeps no copy of it. One fact, one place: a field
  exists only if no other field implies it; a check, a formula or a decision is written once and called.
- **Plain data stays plain:** a struct with public members, no getters and setters. A type with a cross-member
  invariant keeps its members private behind one checked maker.
- **Types fit exactly:** no member one path ignores. Two concepts that share one type are two types.
- **Functions are small, and helper functions, helper types and helper structs are the default tool.** A
  function does one thing at one level. Locals passed around together, and anything that would be a `std::pair`
  or `std::tuple`, are a named struct. About forty lines is the prompt to look for the seams. Splitting is not
  a goal: no wrapper whose body only calls one other function.
- **A body is set in paragraphs:** a blank line separates one step from the next, never after an opening brace
  or before a closing one.
- **Costs follow from the structure:** no pass over everything where a part changed, no allocation per row.
- **Determinism:** the same calls give the same answers after the same work. No clock, no unseeded randomness,
  and no walk in the order of a hash table. The one clock the library reads is the steady clock, for a
  `Deadline` and for `Progress::elapsed`, and only where the caller gave `solve` a deadline or a function to
  poll: a caller who asks for an answer by a time has asked for the clock.

## Documentation

- Every public item, and every private one whose name and type do not say what it guarantees, has a `///`
  comment for Doxygen: one sentence stating the guarantee, the contract in full, the cost where a caller cares,
  then `@tparam`, `@param`, `@return`, `@pre`, and `@invariant` on a type.
- A doc describes what there is: no walk through the body, no implementation detail, no proof, no history, no
  claim the code does not keep. A proof sits in a `//` comment beside the code it is about.
- A `//` comment says why, never what the next line plainly does.
- **No banner comments.** No comment draws a rule or heads a section: `// -- Operators ------` is not written,
  in a header, in a test or in a build file. A file that wants headings is asking to be looked at: for whether it is one file or
  two, and for whether its functions are grouped by what they are named. A blank line separates one group from
  the next. `tools/check_sources.py` refuses such a line.
- Within a type, document every member or none. A member's doc gives its unit, per what it is held, and what an
  absent value means.
- A header's file comment says what the file holds, what it uses of the library and what uses it.
- **A page shows only code that is built and run.** Every fence of C++ in `README.md` and under `docs/` is a run
  of consecutive lines of a program under `examples/`, and an output a page prints is what that program prints;
  `tools/check_snippets.py` refuses any other fence. A page is of one kind: the tutorial, a guide to one task,
  reference, or explanation.
- The cost of a call into the compiled half is stated: which HiGHS call it makes and what that costs, where it
  is more than `O(1)`.

## Testing

- **GoogleTest**, with GoogleMock's matchers. A test file stands beside the file it tests,
  `hylix/<path>_test.cc`, in the namespace of what it tests, and is one binary.
- **A test is written before the step it tests,** and seen to fail because the step does not exist. A bug is
  fixed red first, at once, in its own commit with its test.
- **A test must be able to fail.** One that would pass with the code under test deleted says nothing.
- **A precondition has a death test,** inside `#if HYLIX_ASSERTIONS_ON`: it calls the function with an argument
  that breaks the `@pre` and reads the message.
- **What must not compile is tested too,** through a concept: a `requires` expression inside a
  `template<…> concept`, and a `static_assert` that a type does not model it. Outside a template a requirement
  that cannot be met is an error and not an answer.
- **What a type is, is tested by `static_assert`** in its header: the range concepts, `enable_borrowed_range`,
  trivial copyability, the type each operator gives.
- **Answers are checked by certificate,** from the model's data alone, sharing no code with the wrapper. hylix
  has no second implementation to compare with.
- Test infrastructure lives in `hylix/testing/`, namespace `hylix::testing`, and is used by tests and by
  benchmarks alone.
- Benchmarks fix the amount of work, never the time. They are programs under `benchmarks/`, read by hand in a
  release build; nothing fails on a number, and each is run small as a test so that it is held to run. Their
  numbers are recorded in `docs/explanation/performance.md`.

## Changes

- A move is only a move, in a commit of its own. A split of a file is a commit of its own. A bug fix is its own
  commit with its test.
- Commit messages are plain prose saying what is now true. No attribution or co-author lines, and no names of
  tools.
- Commit or push only when the owner asks.
- Findings from a review are fixed, not argued away.
