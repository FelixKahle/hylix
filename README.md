# hylix

[![CI](https://github.com/FelixKahle/hylix/actions/workflows/ci.yml/badge.svg)](https://github.com/FelixKahle/hylix/actions/workflows/ci.yml)

hylix is a C++23 library for writing linear and mixed-integer programs and solving them with the
[HiGHS](https://highs.dev) solver. A model is written with operators, sums and arrays and maps of variables,
the compiler holds what it can (a continuous variable cannot enter a logic constraint, a solution cannot be
read from a run that found none), and HiGHS stays behind one pointer: no header of it reaches your code.

**State:** version 0.1.0, no release tagged yet; while the version is 0.x a new minor version may change the
interface. Built and tested on every change on Linux, macOS and Windows: GCC and Clang on Linux and macOS,
clang-cl with Microsoft's standard library on Windows. Microsoft's own compiler is not supported. HiGHS is the
only solver.

## A first look

A workshop makes doors and windows, worth 3 and 5 each, with three crews of 4, 12 and 18 hours. The model,
solved and its answer read, from [`examples/first_model.cc`](examples/first_model.cc):

```cpp
hylix::Model model;

model.set(hylix::LogSettings::kOutput, false);
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});

const hylix::Variable doors = model.add_variable("doors");
const hylix::Variable windows = model.add_variable("windows");

model.add_constraint(doors <= 4, "first_crew");
model.add_constraint(2 * windows <= 12, "second_crew");
model.add_constraint(3 * doors + 2 * windows <= 18, "third_crew");

model.maximize(3 * doors + 5 * windows);

const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
if (!result)
{
    std::cerr << "the solver failed: " << result.error() << '\n';
    return 1;
}

const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
if (!optimal)
{
    std::cerr << "the run ended " << result->outcome << ", with no optimum\n";
    return 1;
}

std::cout << "worth " << optimal->solution.objective() << ": " << optimal->solution[doors] << " doors and "
          << optimal->solution[windows] << " windows\n";
```

It prints:

```text
worth 36: 2 doors and 6 windows
```

A larger model reads the same way: [`examples/transport.cc`](examples/transport.cc) writes a transport problem
with an array of shipments, a constraint per plant and per market over a row or a column of it, and costs
given as a table in the array's own shape.

## Getting it

```sh
git clone https://github.com/FelixKahle/hylix.git external/hylix
```

then, in your `CMakeLists.txt`:

```cmake
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(external/hylix)

add_executable(first_model first_model.cc)
target_link_libraries(first_model PRIVATE hylix::hylix)
```

and `#include "hylix/hylix.h"`, the one header you include. You need CMake 3.30 or later and a compiler with
C++23's `<mdspan>`, `std::expected` and the subscript of several arguments; the library is built and tested
with GCC 16, Clang 22, Apple Clang 21 and clang-cl 22. The first configure fetches Abseil and HiGHS 1.16.0 at pinned versions and
compiles them, which takes minutes. [Getting started](docs/getting-started.md) builds the first model step by
step; [Getting hylix into a project](docs/guides/installing.md) shows every route, `FetchContent` and an
install among them.

## Documentation

| page | for |
|---|---|
| [Getting started](docs/getting-started.md) | write, build and run a first model, step by step |
| [Getting hylix into a project](docs/guides/installing.md) | the three ways in, the options, what is required |
| [Guides](docs/README.md#guides) | one task each: modelling, arrays and maps, logic, solving, stopping, threads, settings, the log, warm starts, editing, diagnosing a model, the matrix, files |
| [Preconditions](docs/reference/preconditions.md) | what is checked, when, and why to develop against a build with assertions |
| [Design](docs/explanation/design.md) and [HiGHS](docs/explanation/highs.md) | how the library is built and why, and what it does about HiGHS |
| [Examples](examples/README.md) | fourteen complete programs, each run as a test |
| [Contributing](docs/contributing.md) | building, testing, the checks and the style |

The full index is [`docs/README.md`](docs/README.md). The API reference is built from the headers with Doxygen
([how](docs/reference/api.md)).

## What it does not do

No quadratic objective, no semi-continuous variables, no lazy constraints or user cuts, and no solver but
HiGHS, among others: the full list is in [Design](docs/explanation/design.md#what-is-not-supported).

## Licence

MIT or Apache-2.0, at your choice: [`LICENSE-MIT`](LICENSE-MIT), [`LICENSE-APACHE`](LICENSE-APACHE).
