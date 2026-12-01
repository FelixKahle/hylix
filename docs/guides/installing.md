# Getting hylix into a project

How to make the target `hylix::hylix` available to a CMake project, by each of the three routes, what a
machine and a compiler must have, and the options the build reads. Whichever route you take, link
`hylix::hylix` and include `hylix/hylix.h`, the one header you include. No include directory of HiGHS reaches
your code, and you need none.

The code is at `https://github.com/FelixKahle/hylix`. No release is tagged yet; pin a commit.

## What is required

- **CMake 3.30 or later.** The presets of the repository build with Ninja.
- **A C++23 compiler and standard library** that have `<mdspan>`, `std::expected` and the subscript operator
  of several arguments (`x[i, j]`), all of which the headers use. Many toolchains that call themselves C++23
  lack `std::mdspan`. The library is built and tested with GCC 16, Clang 22, Apple Clang 21 and clang-cl 22,
  and those are the versions to take as the least.
- **Linux, macOS or Windows.** On Windows the compiler is clang-cl, which builds for Microsoft's ABI against
  Microsoft's standard library. Microsoft's own compiler is not supported: the library's own code is built with
  GCC, Clang or clang-cl only, and its build stops with any other compiler.
- **A network connection the first time a build is configured.** CMake fetches Abseil and HiGHS 1.16.0 (and,
  for hylix's own tests, GoogleTest), each an archive pinned by its SHA-256, and compiles them with your
  compiler. No copy installed on the machine is used. The first build compiles HiGHS and takes a few minutes.

## Route 1: a copy inside your project

Put the repository in your project, as a clone or a Git submodule:

```sh
git submodule add https://github.com/FelixKahle/hylix.git external/hylix
```

and add it:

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

Added this way, hylix builds neither its tests nor its examples, installs nothing, and builds only the parts
of Abseil and HiGHS it uses. The library is built with your build type, so a `Debug` build of yours checks
every precondition of the library, in its headers and in its compiled files alike
([Preconditions](../reference/preconditions.md)). [Getting started](../getting-started.md) uses this route.

## Route 2: `FetchContent`

CMake fetches the repository at configure time and adds it as a subdirectory, so everything said of route 1
holds:

```cmake
cmake_minimum_required(VERSION 3.30)
project(first_model LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(hylix
    GIT_REPOSITORY https://github.com/FelixKahle/hylix.git
    GIT_TAG <the commit you pin>)
FetchContent_MakeAvailable(hylix)

add_executable(first_model first_model.cc)
target_link_libraries(first_model PRIVATE hylix::hylix)
```

Put the full hash of a commit in `GIT_TAG`: a branch name would give a different library on another day.

## Route 3: an install and `find_package`

Build hylix on its own and install it. The install carries Abseil and HiGHS beside the library. From a
checkout of the repository:

```sh
cmake --preset clang-release
cmake --build --preset clang-release
cmake --install build/clang-release --prefix "$HOME/opt/hylix"
```

and find it from your project:

```cmake
cmake_minimum_required(VERSION 3.30)
project(first_model LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(hylix 0.1 CONFIG REQUIRED)

add_executable(first_model first_model.cc)
target_link_libraries(first_model PRIVATE hylix::hylix)
```

configured with the prefix on the search path:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH="$HOME/opt/hylix"
```

Build your project with the compiler, the standard library and the C++ standard the install was built with.
While the version is 0.x, a new minor version may change the interface, so `find_package` accepts only the
same minor version. The library is installed as it was built: a release install checks no precondition in its
compiled files, though the checks in its headers follow your build type.

## Which routes are tested

The install route is held by a test of hylix's own build: `hylix_install_check` installs the library into a
prefix inside the build tree, and configures, builds and runs
[`examples/first_model.cc`](../../examples/first_model.cc) as a project of its own against that prefix alone,
every other place `find_package` looks switched off. The other two routes are not held by a test.

## The C++ standard

The target `hylix::hylix` passes on `cxx_std_23`: anything that links it is compiled as C++23 at least. That
is not enough to agree with Abseil, whose types depend on the standard they are compiled with, and whose
headers the library's headers include. So:

- **Added as a subdirectory or fetched,** Abseil is compiled with your project's standard. Set
  `CMAKE_CXX_STANDARD` to 23 before hylix is added, as above, so that the library, Abseil and your code agree.
- **Installed,** Abseil was compiled with the standard of the install's build, C++23 where hylix was the
  top-level project. Build your code as C++23 too; a project that builds as C++26 compiles Abseil's headers
  under another standard than the installed Abseil was built with.

## A project that already has Abseil, HiGHS or GoogleTest

Where your project defines the targets `absl::check`, `highs::highs` or `GTest::gmock_main` before it adds
hylix, by a `FetchContent` or an `add_subdirectory` of its own, hylix uses yours and fetches nothing of that
dependency. Yours must then be built with the same C++ standard. A HiGHS of yours must be built with 32-bit
indices, which the library asserts when it is compiled, and should be the pinned version, 1.16.0: the
library's tests of HiGHS's behaviour are run against that version, not against yours.

## Which HiGHS a program holds

`hylix::linked_highs_version()` gives the version of the HiGHS the library was built with, a `HighsVersion` of
three numbers, `major`, `minor` and `patch`. Versions compare as versions do, the major number first, so a
program can refuse to run with one older than it was written for:
`if (hylix::linked_highs_version() < hylix::HighsVersion{.major = 1, .minor = 16, .patch = 0})`. A version
prints as `1.16.0`, through `absl::StrCat`, `std::format` and `<<`, and hashes, so it can be a key of a table.

## The options

| option | default | what it does |
|---|---|---|
| `HYLIX_BUILD_TESTS` | on where hylix is the top-level project | build the tests and register them with CTest |
| `HYLIX_BUILD_EXAMPLES` | the same | build the examples and run them as tests |
| `HYLIX_BUILD_BENCHMARKS` | the same | build the programs under `benchmarks/` and run each, small, as a test |
| `HYLIX_INSTALL` | the same | add the install rules, with Abseil's and HiGHS's beside them |
| `HYLIX_SANITIZE` | off; on in the debug presets | build hylix and its dependencies under AddressSanitizer, and hylix's own code under UndefinedBehaviorSanitizer; meant for hylix's own build |
| `HYLIX_LINT` | off; on in the `lint` preset | run clang-tidy over every source of hylix as it is compiled; a finding fails the build. For working on hylix |
| `HYLIX_BUILD_CHECKS` | off; on in the `lint` preset | register the checks no compiler makes as tests. For working on hylix |
| `BUILD_SHARED_LIBS` | off | build hylix as a shared library. HiGHS is linked into it either way |

## The calls

| to | write |
|---|---|
| get the code | `git clone https://github.com/FelixKahle/hylix.git external/hylix`, or `git submodule add ...` |
| add a copy | `add_subdirectory(external/hylix)` |
| fetch it | `FetchContent_Declare(hylix GIT_REPOSITORY ... GIT_TAG <commit>)`, `FetchContent_MakeAvailable(hylix)` |
| install it | `cmake --install build/clang-release --prefix <prefix>` |
| find an install | `find_package(hylix 0.1 CONFIG REQUIRED)`, with `CMAKE_PREFIX_PATH` |
| use it | `target_link_libraries(<target> PRIVATE hylix::hylix)`, `#include "hylix/hylix.h"` |
| ask which HiGHS | `hylix::linked_highs_version()`, a `HighsVersion` |
