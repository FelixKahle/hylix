// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Three models on three threads, besides the main thread, which waits for them. Two of the threads each build and
// solve a model of their own, at the same time:
//
// - the workshop: maximise 3 doors + 5 windows within doors <= 4, 2 windows <= 12, 3 doors + 2 windows <= 18; its
//   optimum is 36, at 2 doors and 6 windows;
// - the knapsack: items of weights 12, 2, 1, 1, 4 and values 4, 2, 1, 2, 10, in a knapsack that holds 15; its optimum
//   is 15, every item but the first.
//
// A third model, built on the main thread, is moved to a thread of its own and solved there: a model is used by one
// thread at a time, and need not be used by the thread that made it. It is the diet of oats, milk and apples,
// minimise 2 oats + 3 milk + apple within 4 oats + 8 milk >= 16 and 3 oats + 2 apple >= 6, whose optimum is 7.
//
// Each thread writes its answer into a place of its own, and the main thread reads them once the threads are joined.
//
// Each model says how many threads its runs use: one for the workshop, two for the knapsack's search. The diet says
// none, `std::nullopt`: a model with no count runs on what its thread already has, and the thread it is solved on has
// nothing yet, so HiGHS makes what it makes untold.
//
// It shows models made, solved and moved across threads, with `std::jthread`, which joins on every path, and the thread
// count of each model's runs.

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <expected>
#include <iostream>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>

#include "hylix/hylix.h"

namespace
{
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

    // A model whose log is off, whose runs are bounded far above what a small model needs, and whose runs use `threads`
    // threads of the thread that solves it, or HiGHS's own choice where that is absent.
    hylix::Model quiet_model(const std::optional<hylix::ThreadCount> threads)
    {
        hylix::Model model;
        model.set(hylix::RunSettings::kThreads, threads);
        model.set(hylix::LogSettings::kOutput, false);
        model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
        model.set(hylix::MipSettings::kNodeLimit, 10'000);
        return model;
    }

    // The optimum of the next run of `model`; absent where the run fails, which it says, or finds none.
    std::optional<double> optimum_of(hylix::Model& model)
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
            return std::nullopt;
        }
        return optimal->solution.objective();
    }

    std::optional<double> solve_workshop()
    {
        hylix::Model model = quiet_model(hylix::ThreadCount::one());
        const hylix::Variable doors = model.add_variable("doors");
        const hylix::Variable windows = model.add_variable("windows");
        model.add_constraint(doors <= 4);
        model.add_constraint(2 * windows <= 12);
        model.add_constraint(3 * doors + 2 * windows <= 18);
        model.maximize(3 * doors + 5 * windows);
        return optimum_of(model);
    }

    std::optional<double> solve_knapsack()
    {
        constexpr std::array<double, 5> kWeight = {12.0, 2.0, 1.0, 1.0, 4.0};
        constexpr std::array<double, 5> kValue = {4.0, 2.0, 1.0, 2.0, 10.0};

        hylix::Model model = quiet_model(hylix::ThreadCount::of(2));
        const hylix::BinaryArray<1> take = model.add_binaries(hylix::Extents{kWeight.size()});
        model.add_constraint(hylix::dot(kWeight, take) <= 15);
        model.maximize(hylix::dot(kValue, take));
        return optimum_of(model);
    }

    hylix::Model diet_model()
    {
        hylix::Model model = quiet_model(std::nullopt);
        const hylix::Variable oats = model.add_variable("oats");
        const hylix::Variable milk = model.add_variable("milk");
        const hylix::Variable apple = model.add_variable("apple");
        model.add_constraint(4 * oats + 8 * milk >= 16);
        model.add_constraint(3 * oats + 2 * apple >= 6);
        model.minimize(2 * oats + 3 * milk + apple);
        return model;
    }
} // namespace

int main()
{
    std::optional<double> workshop;
    std::optional<double> knapsack;
    std::optional<double> diet;
    {
        hylix::Model built_here = diet_model();
        const std::jthread first([&workshop]
        {
            workshop = solve_workshop();
        });
        const std::jthread second([&knapsack]
        {
            knapsack = solve_knapsack();
        });
        const std::jthread third([&diet, model = std::move(built_here)]() mutable
        {
            diet = optimum_of(model);
        });
        // The threads are joined here, at the end of their scope, whichever way it is left.
    }

    std::cout << "the workshop, on one thread: " << workshop.value_or(std::nan("")) << '\n';
    std::cout << "the knapsack, on another: " << knapsack.value_or(std::nan("")) << '\n';
    std::cout << "the diet, built here and solved on a third: " << diet.value_or(std::nan("")) << '\n';
    const bool correct = expect(workshop.has_value() && is_near(*workshop, 36.0), "the workshop's optimum is 36") &&
        expect(knapsack.has_value() && is_near(*knapsack, 15.0), "the knapsack's optimum is 15") &&
        expect(diet.has_value() && is_near(*diet, 7.0), "the diet's optimum is 7");
    return correct ? 0 : 1;
}
