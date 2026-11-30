# Getting started

This page takes you from an empty folder to a small program that builds a model, solves it and prints the
answer. Type what it shows, in order, and at the end the program runs. It uses one way of getting the library,
as a copy inside your project; [Getting hylix into a project](guides/installing.md) has the others.

## What you need

- CMake 3.30 or later, Ninja, and Git.
- GCC 16, Clang 22, Apple Clang 21 or clang-cl 22, the compilers the library is built and tested with; see
  [Getting hylix into a project](guides/installing.md#what-is-required) for what a compiler must have.
- A network connection the first time the project is configured: CMake fetches Abseil and HiGHS 1.16.0 at
  pinned versions and compiles them, which takes a few minutes. Later builds compile only what changed.

## The problem

A workshop makes doors and windows, worth 3 and 5 each. Three crews have 4, 12 and 18 hours, and the most
valuable plan is sought:

```text
maximise    3 doors + 5 windows
subject to  doors                <= 4
            2 windows            <= 12
            3 doors + 2 windows  <= 18
            doors, windows >= 0
```

The program you will write is [`examples/first_model.cc`](../examples/first_model.cc).

## Step 0: a project

Make a folder for the project, and put a copy of hylix inside it, at `external/hylix`:

```sh
mkdir workshop
cd workshop
git clone https://github.com/FelixKahle/hylix.git external/hylix
```

In the folder, write `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.30)
project(first_model LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(external/hylix)

add_executable(first_model first_model.cc)
target_link_libraries(first_model PRIVATE hylix::hylix)
```

The standard is set before hylix is added, since the library and Abseil, which it uses, must be built with the
same one. Then open `first_model.cc` beside it; the steps below fill it.

## Step 1: the include

`hylix/hylix.h` is the one header of the library. The rest are the standard's:

```cpp
#include <chrono>
#include <cmath>
#include <expected>
#include <iostream>
#include <optional>

#include "hylix/hylix.h"
```

## Step 2: a model

A `hylix::Model` holds the variables, the constraints and the objective; HiGHS holds them for it. A new model
is empty and minimises until told otherwise:

```cpp
int main()
{
    hylix::Model model;
```

## Step 3: its settings

A new model has every one of HiGHS's defaults, and HiGHS logs to the console by default. The program turns the
log off, and sets a time limit far above what so small a model needs:

```cpp
model.set(hylix::LogSettings::kOutput, false);
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
```

Every setting is a typed constant of a family such as `RunSettings`; [Settings](guides/settings.md) lists
them.

## Step 4: the variables

`add_variable` adds one variable and gives a `hylix::Variable`, the handle you write expressions with. With a
name alone, it is continuous and at least 0:

```cpp
const hylix::Variable doors = model.add_variable("doors");
const hylix::Variable windows = model.add_variable("windows");
```

## Step 5: the constraints

A constraint is an expression compared with a number. `add_constraint` adds it, with an optional name:

```cpp
model.add_constraint(doors <= 4, "first_crew");
model.add_constraint(2 * windows <= 12, "second_crew");
model.add_constraint(3 * doors + 2 * windows <= 18, "third_crew");
```

Each call gives the constraint's id, a `hylix::ConstraintId`; a program that reads a constraint again keeps
it, and this one drops it.

## Step 6: the objective

```cpp
model.maximize(3 * doors + 5 * windows);
```

## Step 7: solving

`solve` runs HiGHS and gives a `std::expected`. The error side is a solver that could not do its work; an
infeasible model is not an error but an answer:

```cpp
const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
if (!result)
{
    std::cerr << "the solver failed: " << result.error() << '\n';
    return 1;
}
```

## Step 8: the outcome

How the run ended is one of five types: `Optimal`, `Stopped`, `Infeasible`, `Unbounded` and
`InfeasibleOrUnbounded`. Only the first two can hold a point, so a solution cannot be read where there is
none. `optimal_of` gives the `Optimal` where the run found the optimum, and an outcome prints as a word:

```cpp
const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
if (!optimal)
{
    std::cerr << "the run ended " << result->outcome << ", with no optimum\n";
    return 1;
}
```

## Step 9: the answer

`solution.objective()` is the objective at the optimum, and `solution[x]` the value of a variable:

```cpp
std::cout << "worth " << optimal->solution.objective() << ": " << optimal->solution[doors] << " doors and "
          << optimal->solution[windows] << " windows\n";
```

## Step 10: the end

The program checks its answer against the optimum worked by hand, 36, and says so in its exit code:

```cpp
    return std::abs(optimal->solution.objective() - 36.0) < 1e-6 ? 0 : 1;
}
```


## Step 11: build and run

From the project folder:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/first_model
```

The first configure fetches Abseil and HiGHS, and the first build compiles them, which takes a few minutes.
The program prints:

```text
worth 36: 2 doors and 6 windows
```

While you develop, build with `-DCMAKE_BUILD_TYPE=Debug` in a second build folder as well: there the library
checks every precondition and stops with a message where one is broken.
[Preconditions](reference/preconditions.md) says what that catches and what it costs.

## Next: arrays, sums and duals

[`examples/transport.cc`](../examples/transport.cc) is the next program to read: a transport problem written
with an array of variables, a constraint per plant and per market over a row or a column of it, a cost given
as a table in the array's own shape, and the duals of the optimum read as prices. Its model reads:

```cpp
const hylix::VariableArray<2> ship = model.add_variables(hylix::Extents{kPlants, kMarkets}, "ship");
const hylix::ConstraintArray<1> capacity =
    model.add_constraints(hylix::Extents{kPlants}, [&](const std::size_t plant)
{
    return hylix::sum(ship[plant, hylix::kAll]) <= kCapacity[plant];
}, "capacity");
const hylix::ConstraintArray<1> demand =
    model.add_constraints(hylix::Extents{kMarkets}, [&](const std::size_t market)
{
    return hylix::sum(ship[hylix::kAll, market]) == kDemand[market];
}, "demand");
model.minimize(hylix::dot(kCost, ship));
```

[Arrays and maps](guides/arrays-and-maps.md) explains each part of it.

## Where to go next

- [Modelling](guides/modelling.md): variables, expressions, constraints and the objective in all their forms.
- [Solving](guides/solving.md): the outcomes, and everything a solution reads.
- [Preconditions](reference/preconditions.md): why you should develop against a debug build.
- The [index](README.md) of every page, and the [examples](../examples/README.md), each a complete program.
