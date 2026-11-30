// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Facility location. Three depots, north, south and east, may be opened, at a cost of 10, 11 and 6, to serve four
// customers, 0 to 3. Serving a customer from the north costs 1, 1, 7, 7; from the south 6, 6, 1, 1; from the east 3 to
// each. With open[d] and serve[d, k] binary:
//
//     minimise    sum of open cost[d] open[d] + sum of serve cost[d, k] serve[d, k] + 4 both + 2 either
//     subject to  each customer is served by exactly one depot
//                 a depot serves a customer only where it is open:      serve[d, k] implies open[d]
//                 exactly two depots are open, for the staff there is
//                 the south is a backup, never open with the north:     open[south] implies not open[north]
//                 the east cannot serve both customer 0 and customer 1
//                 customers 2 and 3 share a delivery from the east:     serve[east, 2] equivalent to serve[east, 3]
//                 an open east serves at most two customers:            open[east] => sum over k of serve[east, k] <= 2
//                 both is 1 exactly where north and south are open:     both = open[north] and open[south]
//                 either is 1 exactly where north or south is open:     either = open[north] or open[south]
//
// Two depots are open, and north with south is forbidden, so the pair is north and east or south and east.
//
// - North and east cost 10 + 6 to open and 2 for either: 18. The east serves 2 and 3 together or neither. With 2 and 3
//   from the east and 0 and 1 from the north, serving costs 3 + 3 + 1 + 1 = 8, 26 in all. With none from the east,
//   1 + 1 + 7 + 7 = 16, 34 in all. With 0 or 1 alone from the east, 3 + 1 + 7 + 7 = 18, 36 in all.
// - South and east cost 11 + 6 to open and 2 for either: 19. The east serves at most one of 0 and 1, and 2 and 3
//   together or neither, at most two in all. With 0 from the east and 1, 2 and 3 from the south, serving costs
//   3 + 6 + 1 + 1 = 11, 30 in all. With 2 and 3 from the east, 3 + 3 + 6 + 6 = 18, 37 in all.
//
// The optimum is 26: north serves 0 and 1, east serves 2 and 3.
//
// It shows binary variables keyed by a type of the user's own, which prints through its `std::formatter` and so names
// the variables, `open[east]`, and by every pair of two ranges, `product`; a map's `select` and its subscript of a key
// in parts; `dot` of a map with a function of its keys; the logic helpers over a range and over arguments,
// `exactly_one`, `exactly`, `at_most_one`, `implies` with the negation `!` and `equivalent`; an indicator; the and of
// two binaries made a new binary, and the or of two made into a binary the model holds; and binaries read as truths.

#include <array>
#include <chrono>
#include <cmath>
#include <concepts>
#include <expected>
#include <format>
#include <iostream>
#include <optional>
#include <string_view>
#include <tuple>

#include "hylix/hylix.h"

namespace
{
    enum class Depot
    {
        kNorth,
        kSouth,
        kEast,
    };

    constexpr std::string_view word_of(const Depot depot)
    {
        switch (depot)
        {
        case Depot::kNorth:
            return "north";
        case Depot::kSouth:
            return "south";
        case Depot::kEast:
            return "east";
        }
        return "?";
    }
} // namespace

// Writes a depot as its word, so that its variables are named by it, `open[east]` and `serve[east,2]`, and so that the
// program prints a depot: `std::format("{}", depot)`.
template<>
struct std::formatter<Depot>
{
public:
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return words_.parse(context);
    }

    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    typename FormatContext::iterator format(const Depot depot, FormatContext& context) const
    {
        return words_.format(word_of(depot), context);
    }

private:
    std::formatter<std::string_view> words_;
};

namespace
{
    // A depot and a customer it may serve.
    using Service = std::tuple<Depot, int>;

    constexpr std::array<Depot, 3> kDepots = {Depot::kNorth, Depot::kSouth, Depot::kEast};
    constexpr std::array<int, 4> kCustomers = {0, 1, 2, 3};
    constexpr double kOptimum = 26.0;

    constexpr double opening_cost(const Depot depot)
    {
        switch (depot)
        {
        case Depot::kNorth:
            return 10.0;
        case Depot::kSouth:
            return 11.0;
        case Depot::kEast:
            return 6.0;
        }
        return 0.0;
    }

    constexpr double serving_cost(const Service& service)
    {
        const auto [depot, customer] = service;
        switch (depot)
        {
        case Depot::kNorth:
            return customer < 2 ? 1.0 : 7.0;
        case Depot::kSouth:
            return customer < 2 ? 6.0 : 1.0;
        case Depot::kEast:
            return 3.0;
        }
        return 0.0;
    }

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
} // namespace

int main()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    model.set(hylix::MipSettings::kNodeLimit, 10'000);

    const hylix::BinaryMap<Depot> open = model.add_binaries(kDepots, "open");
    const hylix::BinaryMap<Service> serve = model.add_binaries(hylix::product(kDepots, kCustomers), "serve");

    const auto served_once = [&](const int customer)
    {
        return hylix::exactly_one(serve.select(hylix::kAll, customer));
    };
    model.add_constraints(kCustomers, served_once, "served");
    const auto served_from_open = [&](const Service& service)
    {
        return hylix::implies(serve[service], open[std::get<Depot>(service)]);
    };
    model.add_constraints(serve.keys(), served_from_open);
    model.add_constraint(hylix::exactly(2, open), "two_depots");
    model.add_constraint(hylix::implies(open[Depot::kSouth], !open[Depot::kNorth]), "south_is_backup");
    model.add_constraint(hylix::at_most_one(serve[Depot::kEast, 0], serve[Depot::kEast, 1]), "east_rivals");
    model.add_constraint(hylix::equivalent(serve[Depot::kEast, 2], serve[Depot::kEast, 3]), "shared_delivery");

    const std::expected<hylix::IdBlock<hylix::ConstraintId>, hylix::IndicatorRefusal> east_load =
        model.add_indicator(open[Depot::kEast], hylix::sum(serve.select(Depot::kEast, hylix::kAll)) <= 2);
    if (!east_load)
    {
        std::cerr << "the indicator was refused: " << east_load.error() << '\n';
        return 1;
    }

    const hylix::BinaryVariable both =
        model.add_binary_and(std::array{open[Depot::kNorth], open[Depot::kSouth]}, "north_and_south");
    const hylix::BinaryVariable either = model.add_binary("north_or_south");
    model.add_or(either, open[Depot::kNorth], open[Depot::kSouth]);

    model.minimize(hylix::dot(opening_cost, open) + hylix::dot(serving_cost, serve) + 4 * both + 2 * either);

    const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
    if (!result)
    {
        std::cerr << "the solver failed: " << result.error() << '\n';
        return 1;
    }
    const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
    if (!optimal.has_value())
    {
        std::cerr << "wrong answer: the depots can serve every customer, so there is an optimum\n";
        return 1;
    }
    const hylix::Solution& solution = optimal->solution;

    std::cout << "least cost: " << solution.objective() << '\n';
    for (const Depot depot : kDepots)
    {
        if (!solution.is_true(open[depot]))
        {
            continue;
        }
        std::cout << std::format("  {} serves", depot);
        for (const int customer : kCustomers)
        {
            if (solution.is_true(serve[depot, customer]))
            {
                std::cout << ' ' << customer;
            }
        }
        std::cout << '\n';
    }

    bool correct = expect(is_near(solution.objective(), kOptimum), "the least cost should be 26");
    correct = expect(solution.is_true(open[Depot::kNorth]), "the north should be open") && correct;
    correct = expect(solution.is_true(!open[Depot::kSouth]), "the south should be closed") && correct;
    correct = expect(solution.is_true(open[Depot::kEast]), "the east should be open") && correct;
    correct = expect(solution.is_true(serve[Depot::kNorth, 0]) && solution.is_true(serve[Depot::kNorth, 1]),
                     "the north should serve customers 0 and 1") &&
        correct;
    correct = expect(solution.is_true(serve[Depot::kEast, 2]) && solution.is_true(serve[Depot::kEast, 3]),
                     "the east should serve customers 2 and 3") &&
        correct;
    correct = expect(!solution.is_true(both), "north and south should not both be open") && correct;
    correct = expect(solution.is_true(either), "north or south should be open") && correct;

    const std::string_view open_east = model.name(open[Depot::kEast]).value_or("no name");
    const std::string_view serve_east_2 = model.name(serve[Depot::kEast, 2]).value_or("no name");
    std::cout << "the variables of the east are named " << open_east << " and " << serve_east_2 << ", among others\n";
    correct = expect(open_east == "open[east]" && serve_east_2 == "serve[east,2]",
                     "the depot's formatter should name its variables") &&
        correct;

    return correct ? 0 : 1;
}
