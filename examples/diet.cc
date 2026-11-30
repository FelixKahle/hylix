// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A diet. Three foods are bought by the serving, between 0 and 10 of each, to meet three needs at the least cost:
//
//     minimise    2 oats + 3 milk + 1 apple
//     subject to  4 oats + 8 milk            >= 16    protein
//                 3 oats          + 2 apple  >= 6     fibre
//                 1 oats + 5 milk + 1 apple  <= 12    sugar
//                 0 <= oats, milk, apple <= 10
//
// Milk is the cheapest protein and oats the only food with both needs in it. The optimum is 7, at 2 oats and 1 milk:
// the duals 3/8 of protein and 1/6 of fibre price oats at 2 and milk at 3, exactly their costs, and apples at 1/3,
// below their cost of 1, so no apple is bought.
//
// Then at most one serving of oats is allowed, and the model is solved again. With oats held at 1, milk and apples
// make up the rest: 1.5 of each, at the cost 2 + 4.5 + 1.5 = 8, and 10 grams of sugar, within the 12 allowed.
//
// It shows a map of variables keyed by a type of the user's own, an `enum class` that prints through `AbslStringify`,
// its sink a `hylix::StringifySink`, so that the variables are named by it, a map of constraints made from a range of
// keys in one call, each within the `Bounds` the data gives by `within`, `dot` of a map with a function of its keys,
// the map walked as its handles and, with its keys, by `entries()`, finding a variable by its name, the duals of named
// constraints, the upper bound of a variable and of a constraint changed, and the model solved again.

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
    enum class Food
    {
        kOats,
        kMilk,
        kApple,
    };

    enum class Nutrient
    {
        kProtein,
        kFibre,
        kSugar,
    };

    // Prints a food as its word, so that the variable of a food is named by it: `buy[oats]`.
    template<typename Sink>
        requires(hylix::StringifySink<Sink>)
    void AbslStringify(Sink& sink, const Food food)
    {
        switch (food)
        {
        case Food::kOats:
            sink.Append("oats");
            return;
        case Food::kMilk:
            sink.Append("milk");
            return;
        case Food::kApple:
            sink.Append("apple");
            return;
        }
    }

    // Prints a nutrient as its word, so that the constraint of a nutrient is named by it: `need[protein]`.
    template<typename Sink>
        requires(hylix::StringifySink<Sink>)
    void AbslStringify(Sink& sink, const Nutrient nutrient)
    {
        switch (nutrient)
        {
        case Nutrient::kProtein:
            sink.Append("protein");
            return;
        case Nutrient::kFibre:
            sink.Append("fibre");
            return;
        case Nutrient::kSugar:
            sink.Append("sugar");
            return;
        }
    }

    constexpr std::array<Food, 3> kFoods = {Food::kOats, Food::kMilk, Food::kApple};
    constexpr std::array<Nutrient, 3> kNutrients = {Nutrient::kProtein, Nutrient::kFibre, Nutrient::kSugar};

    // The price of a serving.
    constexpr double cost_of(const Food food)
    {
        switch (food)
        {
        case Food::kOats:
            return 2.0;
        case Food::kMilk:
            return 3.0;
        case Food::kApple:
            return 1.0;
        }
        return 0.0;
    }

    // The grams of a nutrient in a serving of a food.
    constexpr double grams_of(const Nutrient nutrient, const Food food)
    {
        switch (nutrient)
        {
        case Nutrient::kProtein:
            return food == Food::kOats ? 4.0 : food == Food::kMilk ? 8.0 : 0.0;
        case Nutrient::kFibre:
            return food == Food::kOats ? 3.0 : food == Food::kApple ? 2.0 : 0.0;
        case Nutrient::kSugar:
            return food == Food::kMilk ? 5.0 : 1.0;
        }
        return 0.0;
    }

    // How many grams of a nutrient a day's food holds.
    constexpr hylix::Bounds need_of(const Nutrient nutrient)
    {
        switch (nutrient)
        {
        case Nutrient::kProtein:
            return hylix::Bounds::at_least(16.0);
        case Nutrient::kFibre:
            return hylix::Bounds::at_least(6.0);
        case Nutrient::kSugar:
            return hylix::Bounds::at_most(12.0);
        }
        return hylix::Bounds::free();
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

    const hylix::VariableMap<Food> buy =
        model.add_variables(kFoods, hylix::VariableSpec{.bounds = hylix::Bounds::between(0.0, 10.0)}, "buy");
    const hylix::ConstraintMap<Nutrient> need = model.add_constraints_by_key(kNutrients, [&](const Nutrient nutrient)
    {
        const auto grams_in = [nutrient](const Food food)
        {
            return grams_of(nutrient, food);
        };
        return hylix::within(hylix::dot(grams_in, buy), need_of(nutrient));
    }, "need");
    model.minimize(hylix::dot(cost_of, buy));

    const std::expected<hylix::SolveResult, hylix::SolveError> first = model.solve();
    if (!first)
    {
        std::cerr << "the solver failed: " << first.error() << '\n';
        return 1;
    }
    const std::optional<hylix::Optimal> cheapest = hylix::optimal_of(first->outcome);
    if (!cheapest.has_value() || !cheapest->duals.has_value())
    {
        std::cerr << "wrong answer: the diet has an optimum, and its duals\n";
        return 1;
    }
    const hylix::DualSolution& duals = *cheapest->duals;

    std::cout << "least cost: " << cheapest->solution.objective() << '\n';
    for (const hylix::Variable variable : buy)
    {
        std::cout << "  " << model.name(variable).value_or("?") << " = " << cheapest->solution[variable] << '\n';
    }
    for (const Nutrient nutrient : kNutrients)
    {
        std::cout << "  the dual of " << model.name(need[nutrient]).value_or("?") << " is " << duals[need[nutrient]]
                  << '\n';
    }

    bool correct = expect(is_near(cheapest->solution.objective(), 7.0), "the least cost should be 7");
    correct =
        expect(is_near(cheapest->solution[buy[Food::kOats]], 2.0), "2 servings of oats should be bought") && correct;
    correct =
        expect(is_near(cheapest->solution[buy[Food::kMilk]], 1.0), "1 serving of milk should be bought") && correct;
    correct =
        expect(is_near(duals[need[Nutrient::kProtein]], 3.0 / 8.0), "a gram of protein should be worth 3/8") && correct;
    correct =
        expect(is_near(duals[need[Nutrient::kFibre]], 1.0 / 6.0), "a gram of fibre should be worth 1/6") && correct;

    const std::optional<hylix::Variable> oats = model.find_variable("buy[oats]");
    if (!oats.has_value())
    {
        std::cerr << "wrong answer: the variable of oats should be named buy[oats]\n";
        return 1;
    }
    model.set_upper(*oats, 1.0);
    // The sugar allowed is raised too, which binds nothing: 10 grams are eaten either way.
    model.set_upper(need[Nutrient::kSugar], 15.0);

    const std::expected<hylix::SolveResult, hylix::SolveError> second = model.solve();
    if (!second)
    {
        std::cerr << "the solver failed: " << second.error() << '\n';
        return 1;
    }
    const std::optional<hylix::Optimal> with_less_oats = hylix::optimal_of(second->outcome);
    if (!with_less_oats.has_value())
    {
        std::cerr << "wrong answer: the diet with at most one serving of oats still has an optimum\n";
        return 1;
    }

    std::cout << "with at most one serving of oats: " << with_less_oats->solution.objective() << '\n';
    std::cout << "  sugar: " << with_less_oats->solution.activity(need[Nutrient::kSugar]) << " grams\n";

    correct = expect(is_near(with_less_oats->solution.objective(), 8.0), "the least cost should then be 8") && correct;
    for (const auto& [food, variable] : buy.entries())
    {
        std::cout << "  " << model.name(variable).value_or("?") << " = " << with_less_oats->solution[variable] << '\n';
        const double expected = food == Food::kOats ? 1.0 : 1.5;
        correct = expect(is_near(with_less_oats->solution[variable], expected),
                         "1 serving of oats, 1.5 of milk and 1.5 of apples should be bought") &&
            correct;
    }

    return correct ? 0 : 1;
}
