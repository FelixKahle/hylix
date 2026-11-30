# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

# `HYLIX_BUILD_CHECKS`: the checks of the repository that no compiler makes, each registered as a test with the
# label `hylix_check` and run from the root of the sources:
#
# - `hylix_check_format`: every C++ source is laid out as `.clang-format` lays it out;
# - `hylix_check_tools_format`, `hylix_check_tools_lint`, `hylix_check_tools_tests`: the Python tools under `tools/`
#   are formatted, pass their linter and pass their own tests;
# - `hylix_check_sources`: the rules of the sources that `tools/check_sources.py` holds;
# - `hylix_check_snippets`: every piece of C++ a page of the documentation shows is a run of lines of a program
#   under `examples/`, which `tools/check_snippets.py` holds;
# - `hylix_check_documentation`: Doxygen builds the reference from the headers, and a warning fails.
#
# They read the sources and not the build, so one build tree runs them: the preset `lint` sets the option, and
# `ctest --preset lint` runs them and nothing else. They need `clang-format`, `uv` and `doxygen` on the path.

option(HYLIX_BUILD_CHECKS "Register the checks of the sources and of the documentation as tests" OFF)

if(HYLIX_BUILD_CHECKS)
    find_program(HYLIX_CLANG_FORMAT NAMES clang-format REQUIRED
        DOC "The clang-format that checks the layout of hylix's sources")
    find_program(HYLIX_UV NAMES uv REQUIRED
        DOC "uv, which runs the Python tools of hylix: see https://docs.astral.sh/uv/")
    find_program(HYLIX_DOXYGEN NAMES doxygen REQUIRED
        DOC "The Doxygen that builds the reference of hylix")

    enable_testing()

    # Every C++ source of the project, by its path from the root. A new file is seen at the next configure, which
    # the line that adds it to the build brings about.
    file(GLOB_RECURSE hylix_cpp_sources RELATIVE "${PROJECT_SOURCE_DIR}" CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/hylix/*.h" "${PROJECT_SOURCE_DIR}/hylix/*.cc"
        "${PROJECT_SOURCE_DIR}/examples/*.cc" "${PROJECT_SOURCE_DIR}/benchmarks/*.cc")

    add_test(NAME hylix_check_format
        COMMAND "${HYLIX_CLANG_FORMAT}" --dry-run -Werror ${hylix_cpp_sources}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME hylix_check_tools_format
        COMMAND "${HYLIX_UV}" run --locked ruff format --check tools
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME hylix_check_tools_lint
        COMMAND "${HYLIX_UV}" run --locked ruff check tools
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME hylix_check_tools_tests
        COMMAND "${HYLIX_UV}" run --locked pytest
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME hylix_check_sources
        COMMAND "${HYLIX_UV}" run --locked python -m tools.check_sources
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME hylix_check_snippets
        COMMAND "${HYLIX_UV}" run --locked python -m tools.check_snippets
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME hylix_check_documentation
        COMMAND "${HYLIX_DOXYGEN}" docs/Doxyfile
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

    set(hylix_checks
        hylix_check_format
        hylix_check_tools_format
        hylix_check_tools_lint
        hylix_check_tools_tests
        hylix_check_sources
        hylix_check_snippets
        hylix_check_documentation)
    set_tests_properties(${hylix_checks} PROPERTIES LABELS hylix_check TIMEOUT 600)
    # The checks that uv runs share its environment, which the first of them makes: one at a time.
    set_tests_properties(
        hylix_check_tools_format
        hylix_check_tools_lint
        hylix_check_tools_tests
        hylix_check_sources
        hylix_check_snippets
        PROPERTIES RESOURCE_LOCK hylix_uv_environment)
endif()
