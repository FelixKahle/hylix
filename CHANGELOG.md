# Changelog

What each version of hylix holds. While the version is 0.x, a new minor version may change the interface.

## 0.1.0, unreleased

The first version: a typed C++23 library for linear and mixed-integer programs, solved by HiGHS 1.16.0.

### Building and using

- One target, `hylix::hylix`, and one header, `hylix/hylix.h`. No header of HiGHS reaches a user, and the
  build compiles every installed header alone to prove it.
- `linked_highs_version()`, the version of the HiGHS the library holds, a `HighsVersion` that compares as a
  version does, prints as `1.16.0` and hashes.
- Added to a project by `add_subdirectory` or `FetchContent`, or found after an install by
  `find_package(hylix 0.1 CONFIG)`; an install carries Abseil and HiGHS beside it.
- Abseil, HiGHS and GoogleTest fetched by CMake at pinned versions, checked by hash, and built with the
  project's compiler. HiGHS built without zlib, without HiPO and with 32-bit indices.
- Four presets: Clang and GCC, each with assertions and sanitizers and as a release build; and `lint`, which
  runs clang-tidy and the source checks.
- Built and tested by continuous integration on every change: GCC 16 and Clang 22 on Linux, Apple Clang 21 and
  GCC 16 on macOS, each with and without assertions and sanitizers, and clang-cl 22 on Windows, for Microsoft's
  ABI and standard library, with and without assertions; and the `lint` preset. Microsoft's own compiler is not
  supported.
- The repository is `https://github.com/FelixKahle/hylix`; no release is tagged yet.

### Modelling

- `Model`: variables, linear constraints and a linear objective, held by HiGHS, with no copy kept.
- Variables continuous or integer, with bounds and an objective coefficient in a `VariableSpec`; binaries as a
  type of their own.
- Expressions with `+`, `-`, `*`, `/` by a number, `sum` and `dot`, allocating nothing where written inline;
  `LinExpr` for an expression built term by term.
- Constraints by `<=`, `>=`, `==`, the range `lower <= e <= upper`, `between` and `within`; a row with no
  variable yet; `Bounds` for every interval, with no sense anywhere.
- Arrays of any rank by `Extents`, with slices by `kAll` and `Slice`; maps by keys of any hashable type, with
  `product`, `select` and `where`; one call into HiGHS for any number of constraints.
- Names optional everywhere, made from a block's base name and each element's indices or key, through the
  key's `AbslStringify` or `std::formatter`.
- Logic over binaries: `at_least_one`, `at_most_one`, `exactly_one`, `at_least`, `at_most`, `exactly`,
  `implies`, `equivalent`, negation; indicators by big-M with a refusal where none can be written; and and or,
  into a new binary or one the model holds.
- Stable ids that removal does not move; `remove` of variables and constraints; edits of bounds, one end of
  them, kinds, costs, coefficients and rows.

### Solving

- `solve` in four forms: alone, with a stop token, with a polled function told the run's progress, or with any
  of those and a deadline together.
- Outcomes as types: `Optimal`, `Stopped` with its reason and incumbent, `Infeasible`, `Unbounded`,
  `InfeasibleOrUnbounded`; a solver's failure as a `SolveError`.
- `Solution` and `DualSolution` as views of HiGHS's arrays: values, truths of binaries, values of expressions,
  activities, slacks, duals and reduced costs. Statistics of every method and of the tree search.
- An incumbent handler for each better point of a tree search; a log handler, a log file, and the log off.
- Warm starts from a full point, a partial point or a basis, with a basis that no longer fits refused;
  `assess` of a point.
- The dual and primal rays a simplex run leaves, ranging of an optimal basis, and an infeasible subsystem.
- Threads as a setting, `RunSettings::kThreads`: the solving thread's scheduler made to fit before a run, and
  ended when the thread ends, its workers joined where the system lets a thread that ends wait for another,
  which Windows does not.

### Settings

- Every one of HiGHS's 162 options lent by a typed constant, 103 of them in ten families, or withheld with a
  written reason, 59; a test holds every option to one or the other.
- Limits written as their value or `kNoLimit`; methods, switches and strategies as enums; sets of flags as
  `Flags`.
- No default of HiGHS changed.

### The matrix

- HiGHS's arrays lent row-wise or column-wise with no copy, by id or by position.
- `CompressedRows` and `CompressedColumns`, checked whole when made from arrays; rows and columns added in
  bulk; a variable added with its column; entries set, rows replaced, rows and columns scaled.
- A model made from arrays in one call into HiGHS.

### Files

- LP and MPS written and read. A write gives a file that reads back as the same model, or refuses, naming the
  element and the reason.

### Not in this version

A quadratic objective, semi-continuous variables, lazy constraints and user cuts, and any solver but HiGHS,
among others: the full list is in [Design](docs/explanation/design.md#what-is-not-supported).
