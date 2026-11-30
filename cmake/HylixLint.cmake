# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

# `HYLIX_LINT`: clang-tidy reads every source of hylix as it is compiled, with the checks of `.clang-tidy`, and a
# finding fails the build. A header is read through the sources that include it. Included after the dependencies
# are fetched and before the first target of hylix is made, so that the library, its tests, its examples and its
# benchmarks are read, and Abseil, HiGHS and GoogleTest are not.
#
# The preset `lint` sets it. A build tree lints only what it compiles, so a later build reads what changed and what
# includes it, and nothing else.

option(HYLIX_LINT "Run clang-tidy on every source of hylix as it is compiled; a finding fails the build" OFF)

if(HYLIX_LINT)
    # Homebrew keeps LLVM's tools off the path, in the directory named last.
    find_program(HYLIX_CLANG_TIDY
        NAMES clang-tidy
        PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin
        DOC "The clang-tidy that reads hylix's sources where HYLIX_LINT is on"
        REQUIRED)
    set(CMAKE_CXX_CLANG_TIDY "${HYLIX_CLANG_TIDY};--quiet")
endif()
