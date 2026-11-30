// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The tests that pin what HiGHS does, set up one way: a solver made quiet and bounded, `make_quiet_and_bounded`, and
/// a hand model handed to HiGHS directly, `pass_plain`.
///
/// A test that pins a behaviour of HiGHS reads it on the same hand models the tests of the library solve, written once
/// as plain data, and checks HiGHS's answer by the same certificates. The model reaches HiGHS through HiGHS's own
/// calls and through nothing of the library. The header includes nothing of HiGHS: it names HiGHS's solver by a
/// declaration, and its compiled half, `highs_hand_models.cc`, which includes HiGHS, is built into the test library.
///
/// The file uses `certificate.h` of the test library and GoogleTest. The tests under `hylix/backend/` use it.

#ifndef HYLIX_TESTING_HIGHS_HAND_MODELS_H_69C16710_1C1A_470A_A016_2BEABB81E9B6
#define HYLIX_TESTING_HIGHS_HAND_MODELS_H_69C16710_1C1A_470A_A016_2BEABB81E9B6

#include <cstdint>

#include "gtest/gtest.h"

#include "hylix/testing/certificate.h"

// HiGHS's solver, named and not included, so that the header reaches no header of HiGHS.
class Highs;

namespace hylix::testing
{
    /// Makes `highs` write nothing and stop after ten seconds, or ten thousand nodes of a tree search, both far above
    /// what a hand model needs, and solve on `threads` threads: by default two, the count of every test's runs, so
    /// that test binaries run side by side do not each start a thread per core; 1 solves on the calling thread alone;
    /// 0, HiGHS's default, takes the scheduler the calling thread has, or makes one of HiGHS's own choice.
    ///
    /// @param highs The solver.
    /// @param threads HiGHS's option `threads`.
    /// @return Success, or a failure that names the option HiGHS refused.
    [[nodiscard]] ::testing::AssertionResult make_quiet_and_bounded(Highs& highs, std::int32_t threads = 2);

    /// Hands `plain` to `highs`, made quiet and bounded first as `make_quiet_and_bounded` makes it with its default,
    /// on two threads:
    /// a column per column of the plain model, its kind where it is integer, a row per row, and the sense of the
    /// objective; its offset is left out.
    ///
    /// @param highs The solver, which holds no model.
    /// @param plain The model as the test wrote it.
    /// @return Success, or a failure that names the call HiGHS refused.
    [[nodiscard]] ::testing::AssertionResult pass_plain(Highs& highs, const PlainModel& plain);
} // namespace hylix::testing

#endif // HYLIX_TESTING_HIGHS_HAND_MODELS_H_69C16710_1C1A_470A_A016_2BEABB81E9B6
