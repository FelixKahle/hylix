// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A knapsack. Five items, each taken whole or left, have weights 12, 2, 1, 1, 4 and values 4, 2, 1, 2, 10; the
// knapsack holds 15. The most valuable load is sought:
//
//     maximise    4 take[0] + 2 take[1] + 1 take[2] + 2 take[3] + 10 take[4]
//     subject to  12 take[0] + 2 take[1] + 1 take[2] + 1 take[3] + 4 take[4] <= 15
//                 at least three items are taken, so that the load sits still
//                 take[i] in {0, 1}
//
// Items 1 to 4 weigh 8 together and are worth 15. A load with item 0 weighs at least 12, leaves room for 3 more, and
// is worth at most 4 + 2 + 2 = 8. The optimum is 15: every item but the first.
//
// It shows an array of binary variables, `dot`, `at_least` over a range, the thread count of a run, the settings of a
// tree search, a relative gap and a node limit, the handler of the better points the search finds, each read as truths
// and with the progress of the search when it was found, and the summary of the search after the run.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <expected>
#include <iostream>
#include <optional>
#include <string_view>
#include <vector>

#include "hylix/hylix.h"

namespace
{
    constexpr std::size_t kItems = 5;
    constexpr std::array<double, kItems> kWeight = {12.0, 2.0, 1.0, 1.0, 4.0};
    constexpr std::array<double, kItems> kValue = {4.0, 2.0, 1.0, 2.0, 10.0};
    constexpr double kCapacity = 15.0;
    constexpr double kOptimum = 15.0;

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

    // What the search had found and proved when it handed on a better point.
    struct Found
    {
        double objective;
        std::size_t items;
        hylix::MipProgress progress;
    };
} // namespace

int main()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    // One thread: the search then takes the same path on every machine, and hands on the same points.
    model.set(hylix::RunSettings::kThreads, hylix::ThreadCount::one());
    model.set(hylix::MipSettings::kNodeLimit, 10'000);
    model.set(hylix::MipSettings::kRelativeGap, 0.0);

    const hylix::BinaryArray<1> take = model.add_binaries(hylix::Extents{kItems}, "take");
    model.add_constraint(hylix::dot(kWeight, take) <= kCapacity, "capacity");
    model.add_constraint(hylix::at_least(3, take), "three_items");
    model.maximize(hylix::dot(kValue, take));

    // The handler runs on this thread, inside the search, and keeps what each better point says.
    std::vector<Found> found;
    model.on_incumbent([&found, take](const hylix::Incumbent& incumbent)
    {
        found.push_back(Found{
            .objective = incumbent.objective(),
            // A count of items is never negative.
            .items = static_cast<std::size_t>(std::ranges::count_if(take,
                                                                    [&incumbent](const hylix::BinaryVariable item)
        {
            return incumbent.is_true(item);
        })),
            .progress = incumbent.progress(),
        });
    });

    const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
    if (!result)
    {
        std::cerr << "the solver failed: " << result.error() << '\n';
        return 1;
    }
    const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
    if (!optimal.has_value())
    {
        std::cerr << "wrong answer: a knapsack has an optimum\n";
        return 1;
    }

    std::cout << "most valuable load: " << optimal->solution.objective() << '\n';
    std::cout << "taken:";
    for (std::size_t item = 0; item < kItems; ++item)
    {
        if (optimal->solution.is_true(take[item]))
        {
            std::cout << ' ' << item;
        }
    }
    std::cout << '\n';

    bool correct = expect(is_near(optimal->solution.objective(), kOptimum), "the most valuable load should be 15");
    for (std::size_t item = 0; item < kItems; ++item)
    {
        const double expected = item == 0 ? 0.0 : 1.0;
        correct =
            expect(is_near(optimal->solution[take[item]], expected), "every item but the first should be taken") &&
            correct;
    }

    std::cout << "better points handed on: " << found.size() << '\n';
    for (const Found& point : found)
    {
        std::cout << "  worth " << point.objective << ", " << point.items << " items, with " << point.progress.nodes
                  << " nodes explored\n";
    }
    correct = expect(!found.empty(), "the search should hand on the point it ends at") && correct;
    if (!found.empty())
    {
        correct = expect(is_near(found.back().objective, kOptimum) && found.back().items == 4,
                         "the last point handed on should be the optimum, of four items") &&
            correct;
        for (std::size_t place = 1; place < found.size(); ++place)
        {
            correct = expect(found[place].objective > found[place - 1].objective,
                             "each point handed on should be better than the one before") &&
                correct;
        }
    }

    if (!result->statistics.mip.has_value())
    {
        std::cerr << "wrong answer: a run of a mixed-integer model reports its search\n";
        return 1;
    }
    const hylix::MipProgress& progress = result->statistics.mip->progress;
    std::cout << "proved bound: " << progress.dual_bound << ", gap: " << progress.gap << '\n';
    correct =
        expect(is_near(progress.dual_bound, kOptimum), "the search should prove no load is worth more") && correct;
    correct = expect(is_near(progress.gap, 0.0), "the search should close its gap") && correct;

    return correct ? 0 : 1;
}
