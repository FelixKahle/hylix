// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The body of the `main` of a test binary that solves on its main thread and has death tests:
/// `run_with_threadsafe_death_tests`, which runs every test of the binary with each death test in a fresh process.
///
/// A solve leaves its thread's scheduler of HiGHS in place, its workers waiting for work, until the thread ends. A
/// death test of GoogleTest's default style forks the process, and the child has the scheduler without its workers:
/// a solve in the child hands work to a worker that is not there and waits for it. In the style `threadsafe` the child
/// runs the binary afresh, on that one test, with no scheduler.
///
/// A test binary ends with `int main(int argc, char** argv) { return
/// hylix::testing::run_with_threadsafe_death_tests(argc, argv); }`, and is linked, as every test is, with
/// GoogleTest's own `main` in a static library, which the linker then leaves out.
///
/// The file uses nothing of the library. The tests of solving that have death tests use it.

#ifndef HYLIX_TESTING_THREADSAFE_DEATH_TESTS_H_0C478871_5F72_4EAF_8D38_AD6107A7FAA5
#define HYLIX_TESTING_THREADSAFE_DEATH_TESTS_H_0C478871_5F72_4EAF_8D38_AD6107A7FAA5

#include "gmock/gmock.h"
#include "gtest/gtest.h"

namespace hylix::testing
{
    /// Runs every test of the binary, the death tests each in a fresh process.
    ///
    /// @param argc The count of the arguments of `main`.
    /// @param argv The arguments of `main`, which GoogleTest reads its flags from.
    /// @return What `RUN_ALL_TESTS` returns: 0 where every test passed.
    inline int run_with_threadsafe_death_tests(int argc, char** argv)
    {
        ::testing::InitGoogleMock(&argc, argv);
        GTEST_FLAG_SET(death_test_style, "threadsafe");
        return RUN_ALL_TESTS();
    }
} // namespace hylix::testing

#endif // HYLIX_TESTING_THREADSAFE_DEATH_TESTS_H_0C478871_5F72_4EAF_8D38_AD6107A7FAA5
