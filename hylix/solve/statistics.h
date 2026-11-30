// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a run did: `SolveStatistics`, and the progress of a tree search, `MipProgress`, which a polled function
/// reads during a run and the statistics report after it, with its summary, `MipStatistics`.
///
/// Each is plain data, every member documented with its unit. `MipProgress` is the one type the progress of a run
/// and the report after it share, so a rule written against a run in progress reads the same fields as a report
/// written after it.
///
/// The file uses `limit.h` of the library, for `Seconds`. The outcomes and the stop conditions use it.

#ifndef HYLIX_SOLVE_STATISTICS_H_38EA4D0B_B9E9_4861_9D1B_9CE264AE291F
#define HYLIX_SOLVE_STATISTICS_H_38EA4D0B_B9E9_4861_9D1B_9CE264AE291F

#include <cstdint>
#include <optional>

#include "hylix/solve/limit.h"

namespace hylix
{
    /// How far the tree search of a mixed-integer model has come. Plain data.
    struct MipProgress
    {
        /// The nodes of the search explored so far, the root among them; 0 for a model presolve solves whole, which
        /// is never searched, though the incumbent handler is still told its point.
        std::int64_t nodes = 0;
        /// The best bound on the objective the search has proved, in the objective's own sense: no feasible point
        /// is better.
        double dual_bound = 0.0;
        /// HiGHS's relative gap between the best feasible point and the dual bound, as a fraction, not a percentage;
        /// infinite where no feasible point exists.
        double gap = 0.0;

        /// Whether two progresses hold the same values.
        [[nodiscard]] friend bool operator==(const MipProgress&, const MipProgress&) = default;
    };

    /// What the tree search of a mixed-integer model reports when it ends. Plain data.
    struct MipStatistics
    {
        /// Where the search ended.
        MipProgress progress;
        /// HiGHS's primal-dual integral: the gap integrated over the search's time, a measure of how soon the gap
        /// closed, in seconds.
        double primal_dual_integral = 0.0;

        /// Whether two summaries hold the same values.
        [[nodiscard]] friend bool operator==(const MipStatistics&, const MipStatistics&) = default;
    };

    /// What a run did. Plain data.
    struct SolveStatistics
    {
        /// The wall time of the run, as HiGHS counts it; zero for a solve that ended before HiGHS ran.
        Seconds run_time{0.0};
        /// The iterations of the simplex method, those of the relaxations of a tree search included; zero where it
        /// did not run.
        std::int64_t simplex_iterations = 0;
        /// The iterations of the barrier method; zero where it did not run.
        std::int64_t barrier_iterations = 0;
        /// The iterations of the crossover after the barrier method; zero where it did not run.
        std::int64_t crossover_iterations = 0;
        /// The iterations of the first-order method; zero where it did not run.
        std::int64_t first_order_iterations = 0;
        /// What the tree search reports; absent for a continuous model, and for a run that did not reach the search.
        /// A mixed-integer model presolve solves whole reaches it and reports it, with no node.
        std::optional<MipStatistics> mip;

        /// Whether two reports hold the same values.
        [[nodiscard]] friend bool operator==(const SolveStatistics&, const SolveStatistics&) = default;
    };
} // namespace hylix

#endif // HYLIX_SOLVE_STATISTICS_H_38EA4D0B_B9E9_4861_9D1B_9CE264AE291F
