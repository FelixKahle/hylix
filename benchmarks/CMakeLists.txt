# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

# The benchmarks: programs that fix an amount of work and print what it cost, in time and in requests to the heap.
# They are no tests of speed: nothing fails on a number. Each is compiled with the project's own flags, as the
# library is, and is never installed. The numbers that are recorded are those of a release build, read by hand:
#
#     cmake --build --preset clang-release --target hylix_benchmark_model_building
#     build/clang-release/benchmarks/hylix_benchmark_model_building
#
# Each is also run as a test, small, so that it is held to run and to check what it builds in every build.

# Builds `benchmarks/<name>.cc` as the program `hylix_benchmark_<name>` and registers it as the test of that name,
# run with `ARGN` as its arguments: the small amount of work of the test. The program replaces the global
# `operator new` by the counting one of the tests' own library, to read what its work asks of the heap.
function(hylix_add_benchmark name)
    set(target "hylix_benchmark_${name}")
    add_executable(${target} "${name}.cc")
    # HiGHS itself is linked, with its include directories, for the way each benchmark is read against: the same
    # work handed to HiGHS by hand.
    target_link_libraries(${target} PRIVATE hylix::hylix highs::highs hylix_development)
    add_test(NAME ${target} COMMAND ${target} ${ARGN})
    set_tests_properties(${target} PROPERTIES TIMEOUT 120)
endfunction()

hylix_add_benchmark(model_building 2000)
