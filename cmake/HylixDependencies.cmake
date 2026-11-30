# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

# The dependencies of hylix, fetched as sources at a pinned version and built by this build with its compiler:
# Abseil, which the library's headers use; HiGHS, the solver, which the library's compiled files use and no header
# does; and GoogleTest, which the tests use. Everything comes through CMake: no `find_package` looks for a copy a
# package manager put on the machine, since a library built elsewhere may have been built with another standard
# library or another language standard, and Abseil's types depend on both.
#
# A project that already defines the targets, by its own `FetchContent` or `add_subdirectory` before it adds hylix,
# keeps its own: nothing is fetched twice.
#
# Each archive is pinned by its SHA-256. To move a version: change the version and the hash together, and run the
# gates. For HiGHS the tests under `hylix/backend/` then say which behaviour the library rests on has changed.

include(FetchContent)

# A static hylix names Abseil and HiGHS in its link interface, so an install of hylix installs both beside it, by their
# own install rules. A dependency fetched with `EXCLUDE_FROM_ALL` builds only what hylix uses and runs none of its
# install rules; one that is installed is built whole, so that every file its rules install exists. Where hylix is not
# installed, as a subdirectory of another project, nothing of its dependencies is built but what it uses.
if(HYLIX_INSTALL)
    set(hylix_installed_dependency "")
else()
    set(hylix_installed_dependency EXCLUDE_FROM_ALL)
endif()

if(NOT TARGET absl::check)
    # Abseil follows the standard this build sets, and adds its install rules so that an install of hylix can name
    # it as a dependency.
    set(ABSL_PROPAGATE_CXX_STD ON)
    set(ABSL_ENABLE_INSTALL ON)
    set(ABSL_BUILD_TESTING OFF)

    FetchContent_Declare(absl
        URL https://github.com/abseil/abseil-cpp/releases/download/20260817.0/abseil-cpp-20260817.0.tar.gz
        URL_HASH SHA256=f7e05179df39c45434cad433f5783840bb3788ef322976f9138bc6b72b3a107d
        ${hylix_installed_dependency}
        SYSTEM)
    FetchContent_MakeAvailable(absl)
endif()

if(NOT TARGET highs::highs)
    FetchContent_Declare(highs
        URL https://github.com/ERGO-Code/HiGHS/archive/refs/tags/v1.16.0.tar.gz
        URL_HASH SHA256=0fa9da512955fb08c6cca7bfb274ca12e8a0e8a12e44189bd6e0c355ce7701bc
        ${hylix_installed_dependency}
        SYSTEM)

    # HiGHS's own options, set for its directories alone: what is set inside the block is gone after it, so that
    # `BUILD_TESTING` and `BUILD_SHARED_LIBS` here say nothing about hylix.
    block()
        # Its tests, its examples and its executable are not ours.
        set(BUILD_TESTING OFF)
        set(BUILD_EXAMPLES OFF)
        set(BUILD_CXX_EXE OFF)
        # HiGHS is linked into hylix, whatever kind of library hylix itself is. On Unix HiGHS would build shared.
        set(BUILD_SHARED_LIBS OFF)
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        # On, HiGHS builds its extras as a second shared library that it loads at run time; off, it links them in.
        # A library that hides HiGHS cannot ask its user to ship a file to be found at run time.
        set(BUILD_SHARED_EXTRAS_LIB OFF)
        # On, HiGHS looks for a zlib on the machine. The cost of off: no reading of compressed model files.
        set(ZLIB OFF)
        # Each of these would need a library that CMake does not fetch.
        set(HIPO OFF)
        set(CUPDLP_GPU OFF)
        # The library's compiled files assert that an index of HiGHS has 32 bits.
        set(HIGHSINT64 OFF)

        FetchContent_MakeAvailable(highs)
    endblock()
endif()

if(HYLIX_BUILD_TESTS AND NOT TARGET GTest::gmock_main)
    set(INSTALL_GTEST OFF)
    set(BUILD_GMOCK ON)

    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
        URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
        EXCLUDE_FROM_ALL
        SYSTEM)
    FetchContent_MakeAvailable(googletest)
endif()
