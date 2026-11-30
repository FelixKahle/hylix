// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A model changed between solves. A bakery makes pies, bread and cakes, worth 4, 3 and 5, in an oven, with labour and
// with flour, at most 3 pies, 4 bread and 4 cakes:
//
//     maximise    4 pie + 3 bread + 5 cake
//     subject to    pie +   bread + 2 cake <= 8      oven
//                 2 pie + 2 bread +   cake <= 10     labour
//                   pie +   bread +   cake <= 5      flour
//
// Oven and flour bind: 3 cakes and 2 pies, worth 23, with bread priced at 4 by the duals 1 and 3 and worth only 3.
// Then the model is changed, and solved after each change:
//
// - pies are no longer made: 2 bread and 3 cakes, worth 21;
// - flour is no longer short: 4 bread and 2 cakes fill the oven and the labour, worth 22;
// - a cake is now worth 7: 4 cakes fill the oven, worth 28;
// - a promotion, worth 2, may be run where at least one cake is made: it is, worth 30;
// - tarts, worth 2, are added, each taking a unit of oven and 3 of labour: the oven is better used by cakes, at 3.5
//   per unit, and no tart is made: 30 still;
// - the promotion is booked, its lower bound raised to 1: it ran already, 30 still;
// - the rent of the oven, 10 a day whatever is baked, is taken from the profit as the objective's constant: 20.
//
// Every id given stays the one it was: removing the pies moves bread and cakes to other columns of the solver, but
// `make["cake"]` names the same variable before and after, and the tarts take a new id, never the pies'.
//
// It shows a map keyed by strings and looked up by literals, the text of a constraint with the model's names,
// the least and greatest value of an expression, bounds set over a range, `remove` of a variable and of a constraint,
// `is_live`, the counts, `set_objective_coefficient`, a variable made with bounds, kind and name, `as_binary`, an
// indicator on it, `add_variable` with a name alone, `set_coefficient` of a new variable, `set_lower`, and
// `find_constraint`.

#include <array>
#include <chrono>
#include <cmath>
#include <expected>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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

    // Whether the next run of `model` ends optimal at `expected`, and says so.
    bool solves_to(hylix::Model& model, const std::string_view step, const double expected)
    {
        const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
        if (!optimal.has_value())
        {
            std::cerr << "wrong answer: the bakery " << step << " has an optimum\n";
            return false;
        }
        std::cout << step << ": " << optimal->solution.objective() << '\n';
        return expect(is_near(optimal->solution.objective(), expected), step);
    }
} // namespace

int main()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    model.set(hylix::MipSettings::kNodeLimit, 10'000);

    const hylix::VariableMap<std::string> make =
        model.add_variables(std::vector<std::string>{"pie", "bread", "cake"}, "make");
    const hylix::Variable pie = make["pie"];
    const hylix::Variable bread = make["bread"];
    const hylix::Variable cake = make["cake"];

    const hylix::ConstraintId oven = model.add_constraint(pie + bread + 2 * cake <= 8, "oven");
    std::cout << "the oven: " << model.describe(oven) << '\n';
    const hylix::ConstraintId labour = model.add_constraint(2 * pie + 2 * bread + cake <= 10, "labour");
    const hylix::ConstraintId flour = model.add_constraint(hylix::sum(make) <= 5, "flour");
    model.maximize(4 * pie + 3 * bread + 5 * cake);

    const std::array<hylix::Bounds, 3> stock = {
        hylix::Bounds::between(0, 3),
        hylix::Bounds::between(0, 4),
        hylix::Bounds::between(0, 4),
    };
    model.set_bounds(make, stock);
    std::cout << "the goods made lie within " << model.activity_bounds(hylix::sum(make)) << '\n';
    bool correct = expect(model.activity_bounds(hylix::sum(make)) == hylix::Bounds::between(0, 11),
                          "3 pies, 4 bread and 4 cakes should make at most 11 in all");

    correct = solves_to(model, "as planned", 23.0) && correct;

    const hylix::VariableId cake_id = cake.id();
    std::cout << cake << " stands at " << model.column_of(cake) << '\n';
    model.remove(pie);
    std::cout << "without pies, " << cake << " stands at " << model.column_of(cake) << '\n';
    correct = expect(!model.is_live(pie) && model.variable_count() == 2, "only bread and cakes should be left") &&
        expect(make["cake"].id() == cake_id, "the cakes should keep their id") && correct;
    correct = solves_to(model, "without pies", 21.0) && correct;

    model.remove(flour);
    correct = expect(model.constraint_count() == 2 && !model.find_constraint("flour").has_value(),
                     "only the oven and the labour should be left") &&
        correct;
    correct = solves_to(model, "with flour enough", 22.0) && correct;

    model.set_objective_coefficient(cake, 7.0);
    correct = solves_to(model, "with cakes worth 7", 28.0) && correct;

    const hylix::Variable promotion = model.add_variable(
        {.bounds = hylix::Bounds::between(0, 1), .type = hylix::VariableType::kInteger, .objective = 2.0}, "promotion");
    const std::optional<hylix::BinaryVariable> runs_promotion = model.as_binary(promotion);
    if (!runs_promotion.has_value())
    {
        std::cerr << "wrong answer: an integer variable within [0, 1] is binary\n";
        return 1;
    }
    const std::expected<hylix::IdBlock<hylix::ConstraintId>, hylix::IndicatorRefusal> needs_cake =
        model.add_indicator(*runs_promotion, cake >= 1);
    if (!needs_cake)
    {
        std::cerr << "the indicator was refused: " << needs_cake.error() << '\n';
        return 1;
    }
    correct = solves_to(model, "with the promotion", 30.0) && correct;

    const hylix::Variable tart = model.add_variable("tart");
    model.set_coefficient(oven, tart, 1.0);
    model.set_coefficient(labour, tart, 3.0);
    model.set_objective_coefficient(tart, 2.0);
    std::cout << "the tarts take " << tart << '\n';
    correct =
        expect(tart.id() == hylix::VariableId{4}, "the tarts should take a new id, after the promotion's") && correct;
    correct = solves_to(model, "with tarts", 30.0) && correct;

    model.set_lower(promotion, 1.0);
    correct = solves_to(model, "with the promotion booked", 30.0) && correct;

    // The rent of the oven, 10 a day whatever is baked, is the constant of the objective.
    model.set_objective_offset(-10.0);
    correct = solves_to(model, "less the rent", 20.0) && correct;

    return correct ? 0 : 1;
}
