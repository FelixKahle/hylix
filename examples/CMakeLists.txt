# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

# The examples: complete small programs, each one file that a reader can copy, which between them use everything
# the library lends. Each checks its own answer, worked by hand in its file comment, and exits with 1 where the
# answer is not what the model must give, so that running it is a test. They are built and run with the tests, and
# never installed.
#
# An example is compiled with the project's own warnings as errors and without exceptions, as the library is, and
# links `hylix::hylix` alone. It runs in a directory of the build tree of its own, `example_files/`, so that a file
# it writes, which it removes again, is written there and named in what it prints without a path of this machine.

set(hylix_example_files "${PROJECT_BINARY_DIR}/example_files")
file(MAKE_DIRECTORY "${hylix_example_files}")

# Builds `examples/<name>.cc` as the program `hylix_example_<name>` and registers it as the test of that name, which
# fails where the program exits with anything but 0. Each model is tiny, and each solve carries limits far above
# what it needs; the timeout is the bound on a program that hangs.
function(hylix_add_example name)
    set(target "hylix_example_${name}")
    add_executable(${target} "${name}.cc")
    target_link_libraries(${target} PRIVATE hylix::hylix hylix_development)
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
        TIMEOUT 60
        WORKING_DIRECTORY "${hylix_example_files}")
endfunction()

hylix_add_example(first_model)
hylix_add_example(transport)
hylix_add_example(diet)
hylix_add_example(knapsack)
hylix_add_example(facility_location)
hylix_add_example(cutting_stock)
hylix_add_example(warm_start)
hylix_add_example(diagnosis)
hylix_add_example(stopping)
hylix_add_example(log)
hylix_add_example(matrix)
hylix_add_example(model_files)
hylix_add_example(editing)
hylix_add_example(two_threads)
