// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A transport problem. Two plants ship one good to three markets. Plant p makes at most capacity[p] units, market m
// takes exactly demand[m], and a unit shipped from p to m costs cost[p][m]. The plan of least cost is sought:
//
//     minimise    sum over p, m of cost[p][m] * ship[p, m]
//     subject to  sum over m of ship[p, m] <= capacity[p]    for each plant p
//                 sum over p of ship[p, m] == demand[m]      for each market m
//                 ship[p, m] >= 0
//
// The capacities are 20 and 30, the demands 10, 25 and 15, and the costs (8, 6, 10) from plant 0 and (9, 12, 13) from
// plant 1. Supply equals demand, so plant 1 ships demand[m] - ship[0, m] to each market and the cost is
// 585 - ship[0, 0] - 6 ship[0, 1] - 3 ship[0, 2], with the 20 units of plant 0 to place: all of them go to market 1,
// where each saves most. The optimum is 465: plant 0 ships (0, 20, 0) and plant 1 ships (10, 5, 15).
//
// The emissions of a unit on each route, (2, 1, 3) from plant 0 and (1, 2, 2) from plant 1, arrive flat, row after row,
// as another program hands them over, and are given their shape by a `std::mdspan`. The plan emits
// 20 * 1 + 10 * 1 + 5 * 2 + 15 * 2 = 70.
//
// It shows an array of variables with its rows and columns cut by `kAll`, `sum` over a slice, `dot`
// of an array and a table of costs in its own shape, an array of arrays or a `std::mdspan` over flat data, constraints
// made over the indices of an array in one call, the outcome of a solve, the values of the point, one by one and as a
// range, the value of an expression, the slack of a row and the duals. The duals are checked as a certificate: every
// variable sits at a bound of 0, so the duals times the bounds of their rows sum to the optimum.

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <expected>
#include <iostream>
#include <mdspan>
#include <optional>
#include <string_view>

#include "hylix/hylix.h"

namespace
{
    constexpr std::size_t kPlants = 2;
    constexpr std::size_t kMarkets = 3;
    constexpr std::array<double, kPlants> kCapacity = {20.0, 30.0};
    constexpr std::array<double, kMarkets> kDemand = {10.0, 25.0, 15.0};
    // The cost of a unit from each plant, a row, to each market, a column: of the shape of `ship`.
    constexpr std::array<std::array<double, kMarkets>, kPlants> kCost = {{
        {8.0, 6.0, 10.0},
        {9.0, 12.0, 13.0},
    }};
    constexpr double kOptimum = 465.0;
    // The emissions of a unit on each route, as they arrive: flat, plant after plant.
    constexpr std::array<double, kPlants * kMarkets> kEmissions = {2.0, 1.0, 3.0, 1.0, 2.0, 2.0};
    constexpr std::array<std::array<double, kMarkets>, kPlants> kOptimalPlan = {{
        {0.0, 20.0, 0.0},
        {10.0, 5.0, 15.0},
    }};

    // Whether `value` is `expected`, within what a solver's tolerances leave.
    bool is_near(const double value, const double expected)
    {
        return std::abs(value - expected) <= 1e-6 * (1.0 + std::abs(expected));
    }

    // Says where the answer is wrong, and passes on whether it is right.
    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }
} // namespace

int main()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set_name("transport");
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});

    const hylix::VariableArray<2> ship = model.add_variables(hylix::Extents{kPlants, kMarkets}, "ship");
    const hylix::ConstraintArray<1> capacity =
        model.add_constraints(hylix::Extents{kPlants}, [&](const std::size_t plant)
    {
        return hylix::sum(ship[plant, hylix::kAll]) <= kCapacity[plant];
    }, "capacity");
    const hylix::ConstraintArray<1> demand =
        model.add_constraints(hylix::Extents{kMarkets}, [&](const std::size_t market)
    {
        return hylix::sum(ship[hylix::kAll, market]) == kDemand[market];
    }, "demand");
    model.minimize(hylix::dot(kCost, ship));

    const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
    if (!result)
    {
        std::cerr << "the solver failed: " << result.error() << '\n';
        return 1;
    }
    const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
    if (!optimal.has_value())
    {
        std::cerr << "wrong answer: a transport problem whose supply meets its demand has an optimum\n";
        return 1;
    }
    const hylix::Solution& solution = optimal->solution;

    std::cout << "least cost: " << solution.objective() << '\n';
    for (std::size_t plant = 0; plant < kPlants; ++plant)
    {
        std::cout << "plant " << plant << " ships";
        for (const double shipped : solution.values(ship[plant, hylix::kAll]))
        {
            std::cout << ' ' << std::round(shipped);
        }
        std::cout << '\n';
    }

    bool correct = expect(is_near(solution.objective(), kOptimum), "the least cost should be 465");
    for (std::size_t plant = 0; plant < kPlants; ++plant)
    {
        for (std::size_t market = 0; market < kMarkets; ++market)
        {
            correct = expect(is_near(solution[ship[plant, market]], kOptimalPlan[plant][market]),
                             "the plan should be (0, 20, 0), (10, 5, 15)") &&
                correct;
        }
    }
    correct = expect(is_near(solution.value(hylix::sum(ship)), 50.0), "every unit made should be shipped") && correct;

    const std::mdspan emissions(kEmissions.data(), kPlants, kMarkets);
    const double emitted = solution.value(hylix::dot(emissions, ship));
    std::cout << "emissions of the plan: " << emitted << '\n';
    correct = expect(is_near(emitted, 70.0), "the plan should emit 70") && correct;
    for (const hylix::ConstraintId row : capacity)
    {
        correct = expect(is_near(solution.slack(row), 0.0), "every plant should ship all it makes") && correct;
    }

    if (!optimal->duals.has_value())
    {
        std::cerr << "wrong answer: a continuous model's optimum has duals\n";
        return 1;
    }
    const hylix::DualSolution& duals = *optimal->duals;
    double dual_objective = 0.0;
    for (std::size_t plant = 0; plant < kPlants; ++plant)
    {
        dual_objective += duals[capacity[plant]] * kCapacity[plant];
    }
    for (std::size_t market = 0; market < kMarkets; ++market)
    {
        dual_objective += duals[demand[market]] * kDemand[market];
    }
    std::cout << "the duals times the bounds of their rows: " << dual_objective << '\n';
    correct = expect(is_near(dual_objective, kOptimum), "the duals should prove the optimum") && correct;
    correct =
        expect(duals.reduced_cost(ship[0, 0]) >= -1e-9, "a variable at its lower bound should not gain by rising") &&
        correct;

    return correct ? 0 : 1;
}
