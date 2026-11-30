# Contributing

How to build and test hylix, how its checks are run, the style its code is written in, and how a change is
made. The rules in full are in [`CLAUDE.md`](../CLAUDE.md) at the repository root; this page is the short
form, and where the two differ, that file holds.

## What you need

- CMake 3.30 or later and Ninja.
- Clang and GCC, both: every change builds with each. The presets call them `clang++` and `clang`, and
  `g++-16` and `gcc-16`; a machine with other names writes a `CMakeUserPresets.json` with presets of its own.
- For the `lint` preset: `clang-tidy` (found on the path or in Homebrew's `llvm` directory, otherwise given as
  `-DHYLIX_CLANG_TIDY=<path>`), `clang-format`, [uv](https://docs.astral.sh/uv/), which runs the Python tools
  under `tools/`, and Doxygen.

On Windows the compiler is clang-cl, from a shell with Visual Studio's tools, named on the command line as
`cmake --preset clang-debug -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_C_COMPILER=clang-cl -DHYLIX_SANITIZE=OFF`: the
sanitizers are left out there. A debug build for the tests is configured with `CXXFLAGS=-D_ITERATOR_DEBUG_LEVEL=0`
in the environment: Microsoft's iterator debugging gives each container a block of its own on the heap, which the
tests that count allocations would count. Microsoft's own compiler is not supported.

Continuous integration (`.github/workflows/ci.yml`) runs the four compiling presets on Linux and macOS, the two
Clang presets with clang-cl on Windows, and `lint` on macOS, for every push to `main` and every pull request.

## The presets

Five configurations, each a build directory under `build/`:

| preset | compiler | build |
|---|---|---|
| `clang-debug` | Clang | assertions on, the standard library's own checks, AddressSanitizer for everything and UndefinedBehaviorSanitizer for hylix's own code |
| `clang-release` | Clang | as a user's release build runs |
| `gcc-debug` | GCC | as `clang-debug` |
| `gcc-release` | GCC | as `clang-release` |
| `lint` | Clang | a debug build without sanitizers, in which clang-tidy reads every source of hylix as it is compiled and a finding fails the build (`HYLIX_LINT`); its tests are the checks no compiler makes (`HYLIX_BUILD_CHECKS`) |

The first build of a preset fetches and compiles its dependencies, HiGHS among them, which takes minutes. A
build preset also compiles every installed header on its own, without HiGHS's include directories, which is
how the build proves that no header reaches HiGHS. The jobs of a build and of a test run are bounded with the
standard variables `CMAKE_BUILD_PARALLEL_LEVEL` and `CTEST_PARALLEL_LEVEL`.

## While you work

Build `clang-debug`, which has the assertions and the sanitizers, and run the tests of what changed. A test's
name is its GoogleTest name, its suite and its case, so a suite is selected by its name; the examples are the
tests named `hylix_example_...`:

```sh
cmake --build --preset clang-debug
ctest --preset clang-debug -R BoundsTest
ctest --preset clang-debug -R hylix_example
```

Each test binary is one file, `hylix/<path>_test.cc`, built as the target of its path,
`hylix_foundation_attributes_test`.

Then lint what changed, and run the source checks:

```sh
cmake --build --preset lint
ctest --preset lint
ctest --preset lint -R hylix_check_format
```

The build of `lint` lints what changed and what includes it. Its tests, labelled `hylix_check`, are:

| test | holds |
|---|---|
| `hylix_check_format` | `clang-format`: braces on lines of their own, four spaces, 120 columns, everything in a namespace indented, includes in three blocks. Format a file with `clang-format -i <files>` |
| `hylix_check_tools_format`, `hylix_check_tools_lint`, `hylix_check_tools_tests` | the Python tools' own format and lints (ruff) and tests (pytest), through uv |
| `hylix_check_sources` | the rules no compiler holds: the licence lines, header guards, include paths, that only compiled files include HiGHS, a `requires` on every template, trailing commas, no `std::vector<bool>`, no exceptions, no banner comments, every header listed in `CMakeLists.txt`, and more; the docstring of `tools/check_sources.py` lists them |
| `hylix_check_snippets` | every C++ block of a page is a run of lines of a program under `examples/` |
| `hylix_check_documentation` | Doxygen over the headers: every item documented, every parameter described; a warning fails |

## Running every check

The whole verification is five workflow presets, each of which configures, builds and tests:

```sh
cmake --workflow --preset clang-debug
cmake --workflow --preset clang-release
cmake --workflow --preset gcc-debug
cmake --workflow --preset gcc-release
cmake --workflow --preset lint
```

A finished change passes all five. They build everything five times, so they are run once a change is
finished, not while it is in progress.

The test `hylix_install_check`, in each of the four build presets, installs the library into a prefix inside
the build tree and configures, builds and runs `examples/first_model.cc` as a project of its own against that
prefix alone.

## Benchmarks

`benchmarks/model_building.cc` is built as `hylix_benchmark_model_building`. Each benchmark is also run,
small, as a test, so that it keeps working; its numbers are read by hand, in a release build:

```sh
build/clang-release/benchmarks/hylix_benchmark_model_building
```

Nothing fails on a number. The numbers of one run, and what they say, are recorded in
[What building a model costs](explanation/performance.md); a change that moves them updates that page.

## The style, in brief

The forms of the code follow the Google C++ Style Guide; the names and the layout are the project's own.

| thing | form | example |
|---|---|---|
| a type, a concept, a template parameter | `UpperCamelCase` | `LinExpr`, `LinearExpression` |
| a function, member or free; a variable; a parameter | `snake_case` | `add_constraint()`, `first_variable` |
| a data member of a class | `snake_case_` | `backend_` |
| a constant, an enumerator | `kUpperCamelCase` | `kInfinity`, `VariableType::kInteger` |
| a macro | `HYLIX_UPPER_CASE` | `HYLIX_ASSERTIONS_ON` |
| a file | `snake_case.h`, `snake_case.cc`, `snake_case_test.cc` | `lin_expr.h` |

And, among the rest:

- **C++23**, never the GNU dialect; only what both Clang's and GCC's standard libraries have.
- **No exceptions, no RTTI.** A call that can be refused gives a `std::expected`; an answer that may be absent
  a `std::optional`. Both are `[[nodiscard]]`; an add, which most callers drop, is not.
- **A precondition is a `DCHECK`, documented as `@pre`,** with the offending values in its message: ``called
  `Model::set_bounds` with variable 7, which was removed``. Every index is checked before it is read.
- **Every template has a `requires` clause.** A concept states what the body uses and no more.
- **What is not changed is `const`,** a parameter passed by value included, in the definition.
- **Every file starts with the two licence lines.** An include is a path from the root, `"hylix/..."`, and
  includes stand in three blocks: the standard's, a dependency's, the library's.
- **A header's guard carries a hash,** made once with
  `uv run python -m tools.new_header_guard hylix/<path>.h`.
- **Every public item has a `///` comment:** the guarantee in one sentence, the cost where a caller cares,
  then `@tparam`, `@param`, `@return`, `@pre`. A `//` comment says why, never what.
- **Every attribute is a macro of `hylix/foundation/attributes.h`.** Code never spells a compiler extension.
- **A type that prints has `AbslStringify`,** and a `std::formatter` and an `operator<<` that delegate to it;
  all three are `HYLIX_NOINLINE`.

## Where things go

- **A `.cc` file exists only where its code calls HiGHS.** Everything else is in a header. Only a compiled
  file, or a file under `hylix/backend/`, includes a header of HiGHS; no file includes one of HiGHS's
  `parallel/` folder.
- **The folders are the layers,** and a header includes only headers of layers below it: `foundation`,
  `expression`, `constraint`, `collection`, `matrix`, `solve`, `model`; `backend` is private, and `testing` is
  for tests alone.
- **A new header** goes into one of the two file sets of `CMakeLists.txt`, in the order of its layer:
  `HEADERS`, where `hylix/hylix.h` includes it, or `implementation`, where only other headers do. A compiled
  file goes among the sources, a test into a `hylix_add_test(hylix/<path>_test.cc)` line.
- **A dependency** comes through `FetchContent` in `cmake/HylixDependencies.cmake`, an archive pinned by its
  SHA-256, never from the machine.

## How a change is made

- **A test first.** A test is written before the step it tests and seen to fail because the step does not
  exist yet. A bug is fixed red first, in its own commit with its test.
- **A test must be able to fail.** One that would pass with the code under test deleted says nothing; whether
  a test can fail is judged by reading it and the code it covers.
- **A precondition has a death test,** inside `#if HYLIX_ASSERTIONS_ON`, that breaks it and reads the message.
- **What must not compile is tested too,** through a concept and a `static_assert` that a type does not model
  it.
- **An answer is checked by certificate,** from the model's data alone, with no code shared with the library:
  `hylix::testing` holds the checks of an optimum, a ray and a subsystem.
- **A behaviour of HiGHS the library rests on is pinned by a test that calls HiGHS itself,** in
  `hylix/backend/*_behaviour_test.cc`, written before the code that rests on it.
- **A solve in a test carries limits:** a time limit and, for a mixed-integer model, a node limit, both far
  above what the model needs.
- **A move is only a move,** and a split of a file is a commit of its own.
- **A commit message** is plain prose saying what is now true.

## The examples and the documentation

The examples under `examples/` are complete programs, each one file. Each states its model in its first
comment with the answer worked by hand, solves it, prints what it found and checks it, and exits with 1 where
the answer is wrong. The build runs each as a test, so an example that stops compiling or stops being right
fails the build.

The documentation shows no C++ of its own. Every C++ block of `README.md` and of the pages under `docs/` and
`examples/` is a run of consecutive lines of one of those programs, and `tools.check_snippets` fails on any
block that is not. So a page cannot show code that does not compile, or that compiled once. A change that
alters what an example shows alters the page that quotes it in the same change; a feature a page should show
gets the lines in an example first. Output a page shows is what the program prints.

The API reference is the headers' documentation, built by Doxygen ([The API reference](reference/api.md)).
