// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Cutting stock, by column generation. Rolls 10 wide are cut into pieces 3, 4 and 5 wide, of which 6, 4 and 2 are
// wanted. A pattern says how many pieces of each width one roll is cut into; the fewest rolls are sought:
//
//     minimise    sum over patterns p of rolls[p]
//     subject to  sum over p of pieces[p][i] rolls[p] >= demand[i]    for each width i
//
// There are too many patterns to write down in general, so the continuous form of this master problem starts with a
// pattern per width, (3, 0, 0), (0, 2, 0) and (0, 0, 2), and grows: the duals of the demands price each width, and a
// second model, a knapsack, finds the pattern of greatest price that fits a roll. Where that price passes 1, the cost
// of a roll, the pattern lowers the master's optimum and is added as a column; otherwise no pattern can, and the
// master's optimum is that of every pattern.
//
// The first master cuts 2, 2 and 1 rolls; its duals are 1/3, 1/2 and 1/2, and the pattern (2, 1, 0) is worth 7/6. The
// second master cuts 3 rolls of (2, 1, 0), half a roll of (0, 2, 0) and one of (0, 0, 2), 4.5 rolls; its duals are 1/4,
// 1/2 and 1/2, under which no pattern is worth more than 1, and the generation ends. Taken whole, the rolls of the
// four patterns are at least 5, and 5 suffice: 3 of (2, 1, 0), 1 of (0, 2, 0) and 1 of (0, 0, 2).
//
// It shows constraints with no variable yet, a variable added with its column, the duals that price it, an objective
// set again on every round, the warm solve that follows an added column, the basis a run leaves, continuous variables
// made integer, and `sum` of the program's own range with a projection, a pointer to a member. The loop of the
// generation is bounded: past its rounds it fails.

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <iostream>
#include <optional>
#include <string_view>
#include <vector>

#include "hylix/hylix.h"

namespace
{
    constexpr std::size_t kWidths = 3;
    constexpr double kRollWidth = 10.0;
    constexpr std::array<double, kWidths> kWidth = {3.0, 4.0, 5.0};
    constexpr std::array<double, kWidths> kDemand = {6.0, 4.0, 2.0};
    // More rounds than patterns of pieces that fit a roll: a generation that has not ended by then never will.
    constexpr std::size_t kRoundLimit = 20;

    // A pattern: the pieces of each width a roll is cut into, and the variable of the rolls cut so.
    struct Pattern
    {
        std::array<std::int64_t, kWidths> pieces;
        hylix::Variable rolls;
    };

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

    // Adds `pieces` to the master as the column of a new variable of cost 1, a roll.
    Pattern add_pattern(hylix::Model& master, const std::array<hylix::ConstraintId, kWidths>& demand,
                        const std::array<std::int64_t, kWidths>& pieces)
    {
        std::vector<hylix::Entry<hylix::ConstraintId>> column;
        for (std::size_t width = 0; width < kWidths; ++width)
        {
            if (pieces[width] > 0)
            {
                column.push_back(hylix::Entry<hylix::ConstraintId>{
                    .id = demand[width],
                    // Exact: a count of pieces in a roll is far below the integers a double holds.
                    .value = static_cast<double>(pieces[width]),
                });
            }
        }
        return Pattern{
            .pieces = pieces,
            .rolls = master.add_variable(hylix::VariableSpec{.objective = 1.0}, column),
        };
    }
} // namespace

int main()
{
    hylix::Model master;
    master.set(hylix::LogSettings::kOutput, false);
    master.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    master.set(hylix::MipSettings::kNodeLimit, 10'000);
    // The simplex method on the model as it is, so that each round starts from the basis the last one left.
    master.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);

    // A row per width, with no variable yet: the patterns bring their columns.
    std::array<hylix::ConstraintId, kWidths> demand{};
    for (std::size_t width = 0; width < kWidths; ++width)
    {
        demand[width] =
            master.add_constraint(hylix::Bounds::at_least(kDemand[width]), std::format("demand[{}]", kWidth[width]));
    }
    std::vector<Pattern> patterns;
    for (std::size_t width = 0; width < kWidths; ++width)
    {
        std::array<std::int64_t, kWidths> pieces{};
        pieces[width] = std::llround(std::floor(kRollWidth / kWidth[width]));
        patterns.push_back(add_pattern(master, demand, pieces));
    }

    hylix::Model pricing;
    pricing.set(hylix::LogSettings::kOutput, false);
    pricing.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    pricing.set(hylix::MipSettings::kNodeLimit, 10'000);
    const hylix::VariableArray<1> cut = pricing.add_variables(
        hylix::Extents{kWidths},
        hylix::VariableSpec{.bounds = hylix::Bounds::between(0.0, kRollWidth), .type = hylix::VariableType::kInteger});
    pricing.add_constraint(hylix::dot(kWidth, cut) <= kRollWidth);

    std::vector<std::int64_t> iterations;
    double fewest_rolls = 0.0;
    bool ended = false;
    for (std::size_t round = 0; round < kRoundLimit && !ended; ++round)
    {
        const std::expected<hylix::SolveResult, hylix::SolveError> result = master.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return 1;
        }
        const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
        if (!optimal.has_value() || !optimal->duals.has_value())
        {
            std::cerr << "wrong answer: the master has an optimum, and its duals\n";
            return 1;
        }
        const hylix::DualSolution& duals = *optimal->duals;
        iterations.push_back(result->statistics.simplex_iterations);
        fewest_rolls = optimal->solution.objective();

        // The duals are copied out: the master's solution ends with the next edit.
        std::array<double, kWidths> prices{};
        for (std::size_t width = 0; width < kWidths; ++width)
        {
            prices[width] = duals[demand[width]];
        }
        std::cout << "round " << round << ": " << fewest_rolls << " rolls, prices " << prices[0] << ' ' << prices[1]
                  << ' ' << prices[2] << '\n';

        pricing.maximize(hylix::dot(prices, cut));
        const std::expected<hylix::SolveResult, hylix::SolveError> priced = pricing.solve();
        if (!priced)
        {
            std::cerr << "the solver failed: " << priced.error() << '\n';
            return 1;
        }
        const std::optional<hylix::Optimal> best = hylix::optimal_of(priced->outcome);
        if (!best.has_value())
        {
            std::cerr << "wrong answer: a knapsack has an optimum\n";
            return 1;
        }
        if (best->solution.objective() <= 1.0 + 1e-9)
        {
            ended = true;
            continue;
        }
        std::array<std::int64_t, kWidths> pieces{};
        for (std::size_t width = 0; width < kWidths; ++width)
        {
            pieces[width] = std::llround(best->solution[cut[width]]);
        }
        std::cout << "  adds the pattern " << pieces[0] << ' ' << pieces[1] << ' ' << pieces[2] << ", worth "
                  << best->solution.objective() << '\n';
        patterns.push_back(add_pattern(master, demand, pieces));
    }
    if (!ended)
    {
        std::cerr << "wrong answer: the generation should end within " << kRoundLimit << " rounds\n";
        return 1;
    }

    bool correct = expect(patterns.size() == 4, "one pattern should have been added") &&
        expect(is_near(fewest_rolls, 4.5), "the continuous optimum should be 4.5 rolls");
    correct = expect(iterations.size() == 2 && iterations[1] < iterations[0],
                     "the solve after the added column should start from the basis before it") &&
        correct;

    const std::optional<hylix::Basis> basis = master.current_basis();
    if (!basis.has_value())
    {
        std::cerr << "wrong answer: a simplex solve leaves a basis\n";
        return 1;
    }
    for (const Pattern& pattern : patterns)
    {
        std::cout << "pattern " << pattern.pieces[0] << ' ' << pattern.pieces[1] << ' ' << pattern.pieces[2] << ": "
                  << (*basis)[pattern.rolls] << '\n';
    }
    correct = expect((*basis)[patterns[0].rolls] != hylix::BasisStatus::kBasic,
                     "the pattern (3, 0, 0) should leave the basis") &&
        correct;

    for (const Pattern& pattern : patterns)
    {
        master.set_type(pattern.rolls, hylix::VariableType::kInteger);
    }
    const std::expected<hylix::SolveResult, hylix::SolveError> whole = master.solve();
    if (!whole)
    {
        std::cerr << "the solver failed: " << whole.error() << '\n';
        return 1;
    }
    const std::optional<hylix::Optimal> integral = hylix::optimal_of(whole->outcome);
    if (!integral.has_value())
    {
        std::cerr << "wrong answer: the rolls taken whole have an optimum\n";
        return 1;
    }
    std::cout << "rolls taken whole: " << integral->solution.objective() << '\n';
    const double rolls_cut = integral->solution.value(hylix::sum(patterns, &Pattern::rolls));
    correct = expect(is_near(integral->solution.objective(), 5.0), "5 whole rolls should suffice") &&
        expect(is_near(rolls_cut, 5.0), "the rolls of every pattern should add up to the objective") && correct;

    return correct ? 0 : 1;
}
