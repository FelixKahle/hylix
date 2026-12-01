# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

# hylix: a typed C++23 wrapper around the HiGHS solver. The one target is `hylix::hylix`, a library with two
# halves: headers of templates and small inline classes, which a user's compiler reads, and a few compiled files,
# which alone know HiGHS. HiGHS is linked privately: no header of hylix includes one of HiGHS, and no include
# directory of HiGHS reaches a project that uses hylix.
#
# A project takes it by `add_subdirectory`, by `FetchContent`, or by `find_package(hylix CONFIG)` after an install.
# The tests, on where this is the top-level project, stand beside the files they test, as `hylix/<name>_test.cc`.
#
# Configure through the presets of `CMakePresets.json`. Each has a workflow that configures, builds and tests it,
# `cmake --workflow --preset <name>`; the preset `lint` reads every source with clang-tidy and runs the checks no
# compiler makes.

# 3.30: `FILE_SET HEADERS` with `VERIFY_INTERFACE_HEADER_SETS` (3.24), `block()` (3.25), `EXCLUDE_FROM_ALL` and
# `SYSTEM` on a fetched dependency (3.28, 3.25), and the policies of a current CMake up to the newest this file was
# run with.
cmake_minimum_required(VERSION 3.30...4.5)

project(hylix
    VERSION 0.1.0
    DESCRIPTION "A typed C++23 wrapper around the HiGHS solver"
    LANGUAGES CXX)

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
    message(FATAL_ERROR "hylix: build in a directory of its own, as the presets do: cmake --preset <name>")
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

option(HYLIX_BUILD_TESTS "Build the tests and register them with CTest" ${PROJECT_IS_TOP_LEVEL})
option(HYLIX_BUILD_EXAMPLES "Build the examples and run them as tests" ${PROJECT_IS_TOP_LEVEL})
option(HYLIX_BUILD_BENCHMARKS "Build the benchmarks and run each, small, as a test" ${PROJECT_IS_TOP_LEVEL})
option(HYLIX_INSTALL "Add the install rules of the library" ${PROJECT_IS_TOP_LEVEL})
option(HYLIX_SANITIZE "Build everything under AddressSanitizer, and hylix's own code under UndefinedBehaviorSanitizer"
    OFF)

# The standard of everything this build compiles that does not set its own: Abseil's types depend on it, so the
# library and Abseil must agree. A project that takes hylix as a subdirectory sets its own.
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_CXX_STANDARD 23)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    # No source of this project or of its dependencies imports a module, so none is scanned for imports, and CMake
    # builds no module of the standard library for them. With GCC that module is otherwise compiled with this
    # project's warnings, which its sources do not pass.
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
endif()

# AddressSanitizer is a flag of the whole build, set before the dependencies are fetched, so that HiGHS is
# instrumented too: hylix hands containers to HiGHS and reads HiGHS's, and a container grown by code that does not
# keep the sanitizer's annotations and read by code that does is reported as an overflow that is not one.
# UndefinedBehaviorSanitizer is hylix's own and is a flag of `hylix_development`.
if(HYLIX_SANITIZE)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()

include(HylixDependencies)
include(HylixDevelopment)
include(HylixLint)

# Static unless `BUILD_SHARED_LIBS` is on.
add_library(hylix)
add_library(hylix::hylix ALIAS hylix)

# The compiled files, each of which may include HiGHS, and the headers, in two sets, each in the order of its layers.
# A header that is listed in neither set is not installed and not verified to compile on its own.
#
# - `HEADERS`, the lent set: the map `hylix/hylix.h` and the headers of what it lends. This is the interface: what a
#   user includes and what the documentation of the interface is built from.
# - `implementation`, the private set: every other header a lent header includes. A template's body must reach the
#   compiler of a user, so they are installed beside the lent set; that they are a set of their own is what says
#   they are no interface.
#
# The headers under `hylix/backend/`, which include HiGHS, and those under `hylix/testing/`, which only tests use,
# belong to neither set and are never installed.
target_sources(hylix
    PRIVATE
        hylix/highs_version.cc
        hylix/backend/backend.cc
        hylix/backend/thread_scheduler.cc
        hylix/solve/thread_count.cc
        hylix/model/model.cc
        hylix/model/model_settings.cc
        hylix/model/model_solve.cc
        hylix/model/model_matrix.cc
        hylix/model/model_remove.cc
        hylix/model/model_start.cc
        hylix/model/model_analysis.cc
        hylix/model/model_file.cc
        hylix/model/model_logic.cc
    PUBLIC
        FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}"
        FILES
            hylix/hylix.h
            hylix/foundation/printing.h
            hylix/foundation/number.h
            hylix/foundation/typed_index.h
            hylix/foundation/id_block.h
            hylix/expression/linear_expression.h
            hylix/expression/variable.h
            hylix/expression/literal.h
            hylix/expression/term.h
            hylix/expression/lin_expr.h
            hylix/expression/arithmetic.h
            hylix/expression/summation.h
            hylix/expression/weighted_sum.h
            hylix/expression/evaluation.h
            hylix/constraint/bounds.h
            hylix/constraint/linear_constraint.h
            hylix/constraint/comparison.h
            hylix/constraint/logic.h
            hylix/collection/handle.h
            hylix/collection/extents.h
            hylix/collection/grid.h
            hylix/collection/shaped_coefficients.h
            hylix/collection/keyed.h
            hylix/collection/product.h
            hylix/collection/collections.h
            hylix/matrix/positions.h
            hylix/matrix/entry.h
            hylix/matrix/id_positions.h
            hylix/matrix/compressed_matrix.h
            hylix/matrix/vector_entries.h
            hylix/matrix/rowwise_matrix.h
            hylix/matrix/columnwise_matrix.h
            hylix/solve/thread_count.h
            hylix/solve/limit.h
            hylix/solve/flags.h
            hylix/solve/method.h
            hylix/solve/on_off_choose.h
            hylix/solve/setting.h
            hylix/solve/settings/run.h
            hylix/solve/settings/log.h
            hylix/solve/settings/mip.h
            hylix/solve/settings/tolerances.h
            hylix/solve/settings/model_limits.h
            hylix/solve/settings/simplex.h
            hylix/solve/settings/barrier.h
            hylix/solve/settings/first_order.h
            hylix/solve/settings/presolve.h
            hylix/solve/settings/iis.h
            hylix/solve/events.h
            hylix/solve/statistics.h
            hylix/solve/stop_conditions.h
            hylix/solve/solve_error.h
            hylix/solve/assignment.h
            hylix/solve/solution.h
            hylix/solve/basis.h
            hylix/solve/ray.h
            hylix/solve/ranging.h
            hylix/solve/iis.h
            hylix/solve/point_assessment.h
            hylix/solve/incumbent.h
            hylix/solve/outcome.h
            hylix/model/variable_spec.h
            hylix/model/objective_sense.h
            hylix/model/indicator_refusal.h
            hylix/model/file_error.h
            hylix/model/model.h
            hylix/highs_version.h
        FILE_SET implementation
        TYPE HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}"
        FILES
            hylix/foundation/attributes.h
            hylix/expression/term_sink.h
            hylix/expression/nodes.h
            hylix/expression/operands.h
            hylix/expression/walk.h
            hylix/expression/expression_text.h
            hylix/constraint/sides.h
            hylix/constraint/literal_sum.h
            hylix/collection/position_iterator.h
            hylix/collection/grid_subscript.h
            hylix/collection/key_pattern.h
            hylix/collection/keyed_readers.h
            hylix/collection/held_predicate.h
            hylix/collection/product_parts.h
            hylix/matrix/repeated_index.h
            hylix/matrix/matrix_arrays.h
            hylix/solve/setting_words.h
            hylix/solve/setting_codes.h
            hylix/solve/setting_codecs.h
            hylix/solve/run_positions.h
            hylix/solve/id_table.h
            hylix/solve/element_handle.h
            hylix/model/row_buffer.h
            hylix/model/live_handles.h
            hylix/model/block_names.h
            hylix/model/projections.h
            hylix/model/model_adds.h
            hylix/model/model_edits.h
            hylix/model/model_logic.h
            hylix/model/model_matrix.h
            hylix/model/model_settings.h
            hylix/model/model_solve.h)

# The process the code runs in, asked of the system: `getpid` where it has one, and a constant where it has none, as
# there is no fork there. Each is a compiled file of its own, so that no source asks which system it is on.
if(UNIX)
    target_sources(hylix PRIVATE hylix/backend/this_process_posix.cc)
else()
    target_sources(hylix PRIVATE hylix/backend/this_process_other.cc)
endif()

# Whether a thread that is ending can join another: it can on POSIX systems, and cannot on Windows, where a thread
# ends under the loader lock. Each answer is a compiled file of its own.
if(UNIX)
    target_sources(hylix PRIVATE hylix/backend/thread_end_posix.cc)
else()
    target_sources(hylix PRIVATE hylix/backend/thread_end_windows.cc)
endif()

target_compile_features(hylix PUBLIC cxx_std_23)

# The headers write the checks of the preconditions, with `absl::check`; the text a type prints as, with
# `absl::strings` and `absl::str_format`; the hash a type has, with `absl::hash`; and the table from key to place of a
# map of variables or constraints, with `absl::flat_hash_map`; the handler of a log line and the function a
# run polls, with `absl::any_invocable`. HiGHS is private: it is linked, and none of its include
# directories is passed on. `hylix_development`, the warnings and flags of this project's own
# code, is linked for this build alone and is no part of what an install exports.
target_link_libraries(hylix
    PUBLIC absl::any_invocable absl::check absl::flat_hash_map absl::hash absl::str_format
           absl::strings
    PRIVATE highs::highs $<BUILD_INTERFACE:hylix_development>)

# A shared hylix exports what is marked `HYLIX_API` and nothing else, so none of HiGHS. `HYLIX_BUILDING` tells
# the macro that the library itself is being compiled, `HYLIX_SHARED` that it is a shared one.
target_compile_definitions(hylix PRIVATE HYLIX_BUILDING)
if(BUILD_SHARED_LIBS)
    target_compile_definitions(hylix PUBLIC HYLIX_SHARED)
endif()
set_target_properties(hylix PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    POSITION_INDEPENDENT_CODE ON)

# Each header of the two sets is compiled alone, by the target `all_verify_interface_header_sets`, with what a user
# of hylix compiles with. HiGHS's include directories are not among that, so a header that reaches a HiGHS header,
# through however many includes, fails the build.
set_target_properties(hylix PROPERTIES VERIFY_INTERFACE_HEADER_SETS ON)

if(HYLIX_BUILD_TESTS OR HYLIX_BUILD_EXAMPLES OR HYLIX_BUILD_BENCHMARKS)
    enable_testing()
endif()

if(HYLIX_BUILD_TESTS)
    include(GoogleTest)

    # The tests' own library: `highs_model_of`, which reads a model through HiGHS directly, so that a test reads it a
    # second way that shares no code with the model's own reads. Beside it, what the tests of the scheduler read: the
    # size of a thread's scheduler, through HiGHS's compiled calls, and the count of the process's threads, asked of
    # the system in the file of its kind. And the set-up of the tests that pin HiGHS's behaviour, which hands them a
    # hand model through HiGHS's own calls and answers GoogleTest's results. The library links HiGHS privately, and it
    # is never installed.
    add_library(hylix_testing STATIC hylix/testing/highs_model.cc hylix/testing/highs_scheduler.cc
        hylix/testing/highs_hand_models.cc)
    if(APPLE)
        target_sources(hylix_testing PRIVATE hylix/testing/process_threads_apple.cc)
    elseif(WIN32)
        target_sources(hylix_testing PRIVATE hylix/testing/process_threads_windows.cc)
    else()
        target_sources(hylix_testing PRIVATE hylix/testing/process_threads_linux.cc)
    endif()
    target_link_libraries(hylix_testing PUBLIC hylix::hylix GTest::gtest PRIVATE highs::highs hylix_development)

    # One test binary per tested file, named for its path: `hylix/foundation/attributes_test.cc` is the target
    # `hylix_foundation_attributes_test`.
    #
    # `HIGHS` links HiGHS itself and passes on its include directories, for the few tests that call HiGHS directly:
    # those that pin a behaviour of HiGHS the library rests on.
    # `TESTING` links the tests' own library, `hylix_testing`, for the tests that read a model through HiGHS directly.
    # `ENVIRONMENT` names variables each of its tests runs with, as `NAME=value`.
    function(hylix_add_test source)
        cmake_parse_arguments(PARSE_ARGV 1 test "HIGHS;TESTING" "" "ENVIRONMENT")
        string(REGEX REPLACE "\\.cc$" "" name "${source}")
        string(REPLACE "/" "_" name "${name}")

        add_executable(${name} "${source}")
        # `absl::flat_hash_map`, so that a test can hold that a type that hashes is a key of Abseil's hash table.
        target_link_libraries(${name} PRIVATE hylix::hylix hylix_development absl::flat_hash_map GTest::gmock_main)
        if(test_HIGHS)
            target_link_libraries(${name} PRIVATE highs::highs)
        endif()
        if(test_TESTING)
            target_link_libraries(${name} PRIVATE hylix_testing)
        endif()
        # Without RTTI GoogleTest prints every type parameter as `<type>`; `NO_PRETTY_TYPES` names each instance of
        # a typed test by the name its suite's name generator gives instead.
        # Each test ends within 300 seconds, far above what any needs, so that a test, a death test or a child that
        # hangs ends as a failed test.
        if(test_ENVIRONMENT)
            gtest_discover_tests(${name} DISCOVERY_MODE PRE_TEST NO_PRETTY_TYPES
                PROPERTIES TIMEOUT 300 ENVIRONMENT "${test_ENVIRONMENT}")
        else()
            gtest_discover_tests(${name} DISCOVERY_MODE PRE_TEST NO_PRETTY_TYPES PROPERTIES TIMEOUT 300)
        endif()
    endfunction()

    # The directory the tests that write files write them in: GoogleTest's temporary directory, which a test that
    # names it in its environment finds there, inside the build tree.
    set(hylix_test_files "${PROJECT_BINARY_DIR}/test_files/")
    file(MAKE_DIRECTORY "${hylix_test_files}")

    hylix_add_test(hylix/foundation/attributes_test.cc)
    hylix_add_test(hylix/foundation/standard_library_test.cc)
    hylix_add_test(hylix/foundation/comparison_rewrite_test.cc)
    hylix_add_test(hylix/foundation/printing_test.cc)
    hylix_add_test(hylix/foundation/number_test.cc)
    hylix_add_test(hylix/foundation/typed_index_test.cc)
    hylix_add_test(hylix/foundation/id_block_test.cc)
    hylix_add_test(hylix/testing/terms_of_test.cc)
    # One test asks the system for 2^62 bytes and reads that it is refused. AddressSanitizer ends the program on such
    # a request unless it is told to answer null, as the system does.
    hylix_add_test(hylix/testing/counting_new_test.cc ENVIRONMENT "ASAN_OPTIONS=allocator_may_return_null=1")
    hylix_add_test(hylix/expression/term_sink_test.cc)
    hylix_add_test(hylix/expression/linear_expression_test.cc)
    hylix_add_test(hylix/expression/variable_test.cc)
    hylix_add_test(hylix/expression/literal_test.cc)
    hylix_add_test(hylix/expression/term_test.cc)
    hylix_add_test(hylix/expression/nodes_test.cc)
    hylix_add_test(hylix/expression/lin_expr_test.cc)
    hylix_add_test(hylix/expression/operands_test.cc)
    hylix_add_test(hylix/expression/arithmetic_test.cc)
    hylix_add_test(hylix/expression/walk_test.cc)
    hylix_add_test(hylix/expression/summation_test.cc)
    hylix_add_test(hylix/expression/weighted_sum_test.cc)
    hylix_add_test(hylix/expression/evaluation_test.cc)
    hylix_add_test(hylix/expression/expression_text_test.cc)
    hylix_add_test(hylix/testing/test_point_test.cc)
    hylix_add_test(hylix/constraint/bounds_test.cc)
    hylix_add_test(hylix/constraint/linear_constraint_test.cc)
    hylix_add_test(hylix/constraint/comparison_test.cc)
    hylix_add_test(hylix/testing/truth_table_test.cc)
    hylix_add_test(hylix/constraint/logic_test.cc)
    hylix_add_test(hylix/collection/handle_test.cc)
    hylix_add_test(hylix/collection/extents_test.cc)
    hylix_add_test(hylix/collection/position_iterator_test.cc)
    hylix_add_test(hylix/collection/grid_subscript_test.cc)
    hylix_add_test(hylix/collection/grid_test.cc)
    hylix_add_test(hylix/collection/shaped_coefficients_test.cc)
    hylix_add_test(hylix/collection/key_pattern_test.cc)
    hylix_add_test(hylix/collection/keyed_readers_test.cc)
    hylix_add_test(hylix/collection/held_predicate_test.cc)
    hylix_add_test(hylix/collection/keyed_test.cc)
    hylix_add_test(hylix/collection/product_parts_test.cc)
    hylix_add_test(hylix/collection/product_test.cc)
    hylix_add_test(hylix/collection/collections_test.cc)
    hylix_add_test(hylix/matrix/positions_test.cc)
    hylix_add_test(hylix/matrix/entry_test.cc)
    hylix_add_test(hylix/matrix/repeated_index_test.cc)
    hylix_add_test(hylix/matrix/compressed_matrix_test.cc)
    hylix_add_test(hylix/matrix/vector_entries_test.cc)
    hylix_add_test(hylix/matrix/matrix_arrays_test.cc)
    hylix_add_test(hylix/matrix/id_positions_test.cc)
    hylix_add_test(hylix/matrix/rowwise_matrix_test.cc)
    hylix_add_test(hylix/matrix/columnwise_matrix_test.cc)
    hylix_add_test(hylix/model/variable_spec_test.cc)
    hylix_add_test(hylix/model/objective_sense_test.cc)
    hylix_add_test(hylix/model/row_buffer_test.cc)
    hylix_add_test(hylix/model/live_handles_test.cc)
    hylix_add_test(hylix/model/block_names_test.cc)
    hylix_add_test(hylix/model/projections_test.cc)
    hylix_add_test(hylix/model/indicator_refusal_test.cc)
    hylix_add_test(hylix/model/file_error_test.cc)
    hylix_add_test(hylix/model/model_test.cc TESTING)
    hylix_add_test(hylix/model/model_allocation_test.cc HIGHS)
    hylix_add_test(hylix/testing/highs_model_test.cc TESTING)
    hylix_add_test(hylix/solve/thread_count_test.cc)
    hylix_add_test(hylix/solve/limit_test.cc)
    hylix_add_test(hylix/solve/setting_words_test.cc)
    hylix_add_test(hylix/solve/setting_codes_test.cc)
    hylix_add_test(hylix/solve/flags_test.cc)
    hylix_add_test(hylix/solve/method_test.cc)
    hylix_add_test(hylix/solve/on_off_choose_test.cc)
    hylix_add_test(hylix/solve/setting_test.cc)
    hylix_add_test(hylix/solve/setting_codecs_test.cc)
    hylix_add_test(hylix/solve/settings/run_test.cc)
    hylix_add_test(hylix/solve/settings/log_test.cc)
    hylix_add_test(hylix/solve/settings/mip_test.cc)
    hylix_add_test(hylix/solve/settings/tolerances_test.cc)
    hylix_add_test(hylix/solve/settings/model_limits_test.cc)
    hylix_add_test(hylix/solve/settings/simplex_test.cc)
    hylix_add_test(hylix/solve/settings/barrier_test.cc)
    hylix_add_test(hylix/solve/settings/first_order_test.cc)
    hylix_add_test(hylix/solve/settings/presolve_test.cc)
    hylix_add_test(hylix/solve/settings/iis_test.cc)
    hylix_add_test(hylix/solve/run_positions_test.cc)
    hylix_add_test(hylix/solve/events_test.cc)
    hylix_add_test(hylix/solve/statistics_test.cc)
    hylix_add_test(hylix/solve/stop_conditions_test.cc)
    hylix_add_test(hylix/solve/solve_error_test.cc)
    hylix_add_test(hylix/solve/solution_test.cc)
    hylix_add_test(hylix/solve/outcome_test.cc)
    hylix_add_test(hylix/solve/incumbent_test.cc)
    hylix_add_test(hylix/model/model_settings_test.cc)
    hylix_add_test(hylix/testing/certificate_test.cc)
    hylix_add_test(hylix/model/model_solve_test.cc TESTING)
    hylix_add_test(hylix/model/model_matrix_test.cc TESTING)
    hylix_add_test(hylix/model/model_remove_test.cc TESTING)
    hylix_add_test(hylix/solve/assignment_test.cc)
    hylix_add_test(hylix/solve/basis_test.cc)
    hylix_add_test(hylix/solve/id_table_test.cc)
    hylix_add_test(hylix/solve/ray_test.cc)
    hylix_add_test(hylix/solve/ranging_test.cc)
    hylix_add_test(hylix/solve/iis_test.cc)
    hylix_add_test(hylix/solve/point_assessment_test.cc)
    hylix_add_test(hylix/model/model_start_test.cc TESTING)
    hylix_add_test(hylix/model/model_incumbent_test.cc TESTING)
    hylix_add_test(hylix/model/model_logic_test.cc TESTING)
    hylix_add_test(hylix/model/model_file_test.cc TESTING ENVIRONMENT "TEST_TMPDIR=${hylix_test_files}")
    hylix_add_test(hylix/model/model_analysis_test.cc)
    hylix_add_test(hylix/highs_version_test.cc)
    hylix_add_test(hylix/backend/highs_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_matrix_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/testing/bounded_wait_test.cc)
    hylix_add_test(hylix/testing/process_threads_test.cc TESTING)
    hylix_add_test(hylix/testing/highs_scheduler_test.cc TESTING)
    hylix_add_test(hylix/backend/highs_scheduler_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/thread_scheduler_test.cc TESTING)
    # The tests of a child process: built where a process forks. A forked child of a thread that solved lets go of a
    # scheduler whose workers it does not have, as HiGHS does, and LeakSanitizer would report that memory as lost.
    if(UNIX)
        hylix_add_test(hylix/backend/thread_scheduler_fork_test.cc TESTING ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
    endif()
    hylix_add_test(hylix/backend/highs_solve_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_start_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_ray_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_ranging_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_iis_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_assess_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_incumbent_behaviour_test.cc HIGHS TESTING)
    hylix_add_test(hylix/backend/highs_file_behaviour_test.cc HIGHS TESTING ENVIRONMENT "TEST_TMPDIR=${hylix_test_files}")
    hylix_add_test(hylix/backend/highs_options_behaviour_test.cc HIGHS)
    hylix_add_test(hylix/backend/settings_coverage_test.cc HIGHS)
    hylix_add_test(hylix/backend/conversions_test.cc HIGHS)
    hylix_add_test(hylix/backend/highs_status_test.cc HIGHS)
    hylix_add_test(hylix/backend/position_table_test.cc)
    hylix_add_test(hylix/backend/row_assembly_test.cc)
endif()

if(HYLIX_BUILD_EXAMPLES)
    # The examples of `examples/`, each a program run as a test; `examples/CMakeLists.txt` lists them.
    add_subdirectory(examples)
endif()

if(HYLIX_BUILD_BENCHMARKS)
    # The benchmarks of `benchmarks/`, each a program run small as a test; `benchmarks/CMakeLists.txt` lists them.
    add_subdirectory(benchmarks)
endif()

if(HYLIX_INSTALL)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)

    set(hylix_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/hylix")

    install(TARGETS hylix EXPORT hylix_targets FILE_SET HEADERS FILE_SET implementation)
    install(EXPORT hylix_targets
        FILE hylix-targets.cmake
        NAMESPACE hylix::
        DESTINATION "${hylix_cmake_dir}")

    configure_package_config_file(cmake/hylix-config.cmake.in hylix-config.cmake
        INSTALL_DESTINATION "${hylix_cmake_dir}")
    # While the major version is 0, a minor version may break the interface.
    write_basic_package_version_file(hylix-config-version.cmake
        COMPATIBILITY SameMinorVersion)
    install(FILES
        "${PROJECT_BINARY_DIR}/hylix-config.cmake"
        "${PROJECT_BINARY_DIR}/hylix-config-version.cmake"
        DESTINATION "${hylix_cmake_dir}")

    # The check that an installed hylix is found and used from outside the tree, as a test: this build is installed,
    # with Abseil and HiGHS beside it, into a prefix inside the build tree; a project of its own, written there, builds
    # the first example, `examples/first_model.cc`, as a user of hylix would: it finds hylix with `find_package`
    # against that prefix alone, every other place `find_package` looks switched off, links `hylix::hylix` and nothing
    # else, and is compiled with none of this project's own flags and with no include directory of HiGHS. It is built
    # and run. Where the build runs under the sanitizers, its installed libraries hold their calls, so the consumer is
    # compiled and linked with them too. Nothing is written outside `install_check/` of the build tree.
    if(HYLIX_BUILD_TESTS OR HYLIX_BUILD_EXAMPLES)
        set(hylix_install_check "${PROJECT_BINARY_DIR}/install_check")
        if(HYLIX_SANITIZE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            # GCC compiles no Abseil hash table with these three checks on, as `hylix_development` says.
            set(hylix_consumer_flags
                "-fsanitize=address -fsanitize=undefined -fno-sanitize=null,nonnull-attribute,returns-nonnull-attribute")
        elseif(HYLIX_SANITIZE)
            set(hylix_consumer_flags "-fsanitize=address -fsanitize=undefined")
        else()
            set(hylix_consumer_flags "")
        endif()
        # Without the sanitizers the consumer keeps the flags CMake starts a project with, which for clang-cl turn on
        # the exceptions Microsoft's standard library is written for.
        set(hylix_consumer_flag_arguments "")
        if(hylix_consumer_flags)
            set(hylix_consumer_flag_arguments
                "\"-DCMAKE_CXX_FLAGS=${hylix_consumer_flags}\" \"-DCMAKE_EXE_LINKER_FLAGS=${hylix_consumer_flags}\"")
        endif()
        file(CONFIGURE OUTPUT "${hylix_install_check}.cmake" @ONLY CONTENT [==[
# The check of hylix's install, written by hylix's configure and run as a test: `cmake -P` of this file.

# Runs `ARGN` as a step of the check named `step`, and ends the check where it fails.
function(hylix_check_step step)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "the install check failed to ${step} (${result}):
${output}")
    endif()
endfunction()

set(check "@hylix_install_check@")
file(REMOVE_RECURSE "${check}")
file(MAKE_DIRECTORY "${check}")

hylix_check_step("install hylix" "@CMAKE_COMMAND@" --install "@PROJECT_BINARY_DIR@" --prefix "${check}/prefix")
file(COPY "@PROJECT_SOURCE_DIR@/examples/first_model.cc" DESTINATION "${check}/consumer")
file(WRITE "${check}/consumer/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.30)
project(first_model LANGUAGES CXX)

find_package(hylix 0.1 CONFIG REQUIRED)

add_executable(first_model first_model.cc)
target_link_libraries(first_model PRIVATE hylix::hylix)
]=])
hylix_check_step("configure the consumer" "@CMAKE_COMMAND@" -S "${check}/consumer" -B "${check}/build"
    -G "@CMAKE_GENERATOR@" "-DCMAKE_MAKE_PROGRAM=@CMAKE_MAKE_PROGRAM@" "-DCMAKE_BUILD_TYPE=@CMAKE_BUILD_TYPE@"
    "-DCMAKE_CXX_COMPILER=@CMAKE_CXX_COMPILER@" @hylix_consumer_flag_arguments@ "-DCMAKE_PREFIX_PATH=${check}/prefix"
    -DCMAKE_FIND_USE_CMAKE_ENVIRONMENT_PATH=OFF -DCMAKE_FIND_USE_CMAKE_SYSTEM_PATH=OFF
    -DCMAKE_FIND_USE_SYSTEM_ENVIRONMENT_PATH=OFF -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF
    -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF -DCMAKE_FIND_USE_INSTALL_PREFIX=OFF)
hylix_check_step("build the consumer" "@CMAKE_COMMAND@" --build "${check}/build")
hylix_check_step("run the consumer" "${check}/build/first_model")
# Every step passed: the check leaves nothing behind.
file(REMOVE_RECURSE "${check}")
]==])
        add_test(NAME hylix_install_check COMMAND "${CMAKE_COMMAND}" -P "${hylix_install_check}.cmake")
        # The install copies the libraries, and the consumer is compiled and linked: seconds, far within the limit.
        set_tests_properties(hylix_install_check PROPERTIES TIMEOUT 600)
    endif()
endif()

# The checks of the sources that no compiler makes, as tests, where `HYLIX_BUILD_CHECKS` is on.
include(HylixChecks)
