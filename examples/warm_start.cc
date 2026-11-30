// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Warm starts. A workshop makes doors and windows, worth 3 and 5, and has three crews with 4, 12 and 18 hours:
//
//     maximise    3 doors + 5 windows
//     subject to  doors                <= 4
//                 2 windows            <= 12
//                 3 doors + 2 windows  <= 18
//
// The optimum is 36, at 2 doors and 6 windows, where the second and third crews are busy.
//
// The model is solved cold, from nothing, and the simplex method takes a few iterations. Solved again from the point
// it found, or from the basis it left, the run takes none: a start at an optimum is an optimum. That is what a start
// does to the work of a run, read in what the solver reports. A basis taken before a variable is added no longer fits
// the model, and is refused. Then the counts are made whole numbers: a partial start names the doors alone and lets
// the solver complete the windows; a full point is judged before it is handed on, and three points are judged, one
// feasible, one past a crew's hours, one with a fractional count.
//
// It shows `to_assignment`, `set_start` of a full and of a partial point, `discard_start`, `current_basis` and
// `set_basis`, the refusal of a basis that no longer fits, `make_assignment` filled by `Assignment::set` of a range,
// `assess`, `set_type`, and the iterations a run reports.

#include <array>
#include <chrono>
#include <cmath>
#include <expected>
#include <iostream>
#include <optional>
#include <string_view>

#include "hylix/hylix.h"

namespace
{
    constexpr double kOptimum = 36.0;

    bool is_near(const double value, const double expected)
    {
        return std::abs(value - expected) <= 1e-6 * (1.0 + std::abs(expected));
    }

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // What a run that ends optimal leaves: its point and what it did.
    struct OptimalRun
    {
        hylix::Solution solution;
        hylix::SolveStatistics statistics;
    };

    // The next run of `model`, where it ends optimal; it says what went wrong where it does not.
    std::optional<OptimalRun> solve_to_optimum(hylix::Model& model, const std::string_view which)
    {
        const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return std::nullopt;
        }
        const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
        if (!optimal.has_value())
        {
            std::cerr << "wrong answer: the " << which << " has an optimum, but the run ended " << result->outcome
                      << '\n';
            return std::nullopt;
        }
        return OptimalRun{
            .solution = optimal->solution,
            .statistics = result->statistics,
        };
    }
} // namespace

int main()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    model.set(hylix::MipSettings::kNodeLimit, 10'000);
    // Presolve would solve so small a model before the simplex method runs, and leave no work to compare.
    model.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);

    const hylix::Variable doors = model.add_variable("doors");
    const hylix::Variable windows = model.add_variable("windows");
    model.add_constraint(0 <= doors <= 4, "first_crew");
    model.add_constraint(2 * windows <= 12, "second_crew");
    model.add_constraint(3 * doors + 2 * windows <= 18, "third_crew");
    model.maximize(3 * doors + 5 * windows);

    const std::optional<OptimalRun> cold = solve_to_optimum(model, "workshop");
    if (!cold.has_value())
    {
        return 1;
    }
    const hylix::Assignment point = cold->solution.to_assignment();
    const std::optional<hylix::Basis> basis = model.current_basis();
    if (!basis.has_value())
    {
        std::cerr << "wrong answer: a simplex solve leaves a basis\n";
        return 1;
    }
    std::cout << "cold: " << cold->solution.objective() << ", at " << cold->solution[doors] << " doors and "
              << cold->solution[windows] << " windows, after " << cold->statistics.simplex_iterations
              << " iterations\n";
    bool correct = expect(is_near(cold->solution.objective(), kOptimum), "the optimum should be 36") &&
        expect(cold->statistics.simplex_iterations > 0, "a cold solve should take iterations");

    model.discard_start();
    model.set_start(point);
    const std::optional<OptimalRun> from_point = solve_to_optimum(model, "workshop");
    if (!from_point.has_value())
    {
        return 1;
    }
    std::cout << "from the point: " << from_point->statistics.simplex_iterations << " iterations\n";
    correct =
        expect(from_point->statistics.simplex_iterations == 0, "a start at the optimum should take no iteration") &&
        correct;

    model.discard_start();
    const std::expected<void, hylix::BasisBreach> taken = model.set_basis(*basis);
    if (!taken)
    {
        std::cerr << "wrong answer: the basis fits the model it was taken of: " << taken.error() << '\n';
        return 1;
    }
    const std::optional<OptimalRun> from_basis = solve_to_optimum(model, "workshop");
    if (!from_basis.has_value())
    {
        return 1;
    }
    std::cout << "from the basis: " << from_basis->statistics.simplex_iterations << " iterations\n";
    correct =
        expect(from_basis->statistics.simplex_iterations == 0, "a basis at the optimum should take no iteration") &&
        correct;

    const hylix::Variable gates = model.add_variable("gates");
    const std::expected<void, hylix::BasisBreach> stale = model.set_basis(*basis);
    if (stale.has_value())
    {
        std::cerr << "wrong answer: a basis taken before a variable was added should be refused\n";
        return 1;
    }
    std::cout << "the old basis after a variable was added is refused: " << stale.error() << '\n';
    model.remove(gates);

    model.set_type(doors, hylix::VariableType::kInteger);
    model.set_type(windows, hylix::VariableType::kInteger);

    hylix::PartialAssignment some_doors;
    some_doors.set(doors, 2.0);
    model.set_start(some_doors);
    const std::optional<OptimalRun> from_part = solve_to_optimum(model, "workshop in whole numbers");
    if (!from_part.has_value())
    {
        return 1;
    }
    std::cout << "whole numbers, from 2 doors alone: " << from_part->solution.objective() << '\n';
    correct = expect(is_near(from_part->solution.objective(), kOptimum), "the optimum in whole numbers should be 36") &&
        correct;

    const std::array<hylix::Variable, 2> counts = {doors, windows};
    hylix::Assignment whole = model.make_assignment(0.0);
    whole.set(counts, std::array{2.0, 6.0});
    hylix::Assignment too_busy = model.make_assignment(0.0);
    too_busy.set(counts, std::array{3.0, 5.0});
    hylix::Assignment fractional = model.make_assignment(0.0);
    fractional.set(counts, std::array{2.5, 5.0});
    const hylix::PointAssessment of_whole = model.assess(whole);
    const hylix::PointAssessment of_too_busy = model.assess(too_busy);
    const hylix::PointAssessment of_fractional = model.assess(fractional);
    std::cout << "2 doors and 6 windows: " << of_whole << '\n';
    std::cout << "3 doors and 5 windows: " << of_too_busy << '\n';
    std::cout << "2.5 doors and 5 windows: " << of_fractional << '\n';
    correct = expect(of_whole == hylix::PointAssessment::kFeasible, "2 doors and 6 windows should be feasible") &&
        expect(of_too_busy == hylix::PointAssessment::kInfeasible, "3 doors and 5 windows take 19 hours of 18") &&
        expect(of_fractional == hylix::PointAssessment::kFractional, "2.5 doors is no whole number") && correct;

    model.set_start(whole);
    const std::optional<OptimalRun> from_whole = solve_to_optimum(model, "workshop in whole numbers");
    if (!from_whole.has_value())
    {
        return 1;
    }
    std::cout << "whole numbers, from the full point: " << from_whole->solution.objective() << '\n';
    correct = expect(is_near(from_whole->solution.objective(), kOptimum), "a start at the optimum should end at it") &&
        correct;

    return correct ? 0 : 1;
}
