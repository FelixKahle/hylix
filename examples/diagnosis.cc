// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Why a model has no answer, and how firm an answer is. Four small models:
//
// An infeasible one. With x >= 0, y free and z >= 0, the rows `total`, x + y >= 10, and `budget`, 2x + y <= 6, cannot
// both hold: subtracting the first from the second gives x <= -4, which x >= 0 forbids. The row `spare`, z <= 5, has
// nothing to do with it. Neither row alone breaks the bounds of its variables, so HiGHS's light test finds nothing,
// and the search for a subsystem is set to solve an elastic form of the model and reduce what it finds. Its
// irreducible infeasible subsystem is `total` by its lower bound, `budget` by its upper and x by its lower; drop any
// one and the rest have a point. Its dual ray, Farkas's proof, puts 1 on `total`, -1 on `budget` and nothing on
// `spare`, and the program checks the proof from the model's own data: the rows so summed give -x, which reaches at
// most 0 for x >= 0, while their bounds ask it to reach 10 - 6 = 4.
//
// An unbounded one. Minimising -x within x - y <= 1, x, y >= 0, the objective falls without end along the direction
// (1, 1), which keeps the row as it is and lowers -x.
//
// An optimal one, to be ranged. Minimising 2x + 3y within x + y >= 4 and x - y <= 2, the optimum is 9 at x = 3, y = 1,
// where both rows hold with equality: the cost (cx, 3) is optimal there while it is u (1, 1) + v (-1, 1) with u and v
// not negative, so while -3 <= cx <= 3. The cost of x ranges from -3 to 3. The cost of y ranges from 2 up without end.
//
// One that has no optimum, without saying why. Minimising -x + y within y >= 1, with x >= 0 in no row, the objective
// falls without end as x grows, and presolve sees that before it asks whether the rows have a point. Where
// `RunSettings::kAllowInfeasibleOrUnbounded` is on, HiGHS answers there: infeasible or unbounded. Where it is off, as
// by default, HiGHS solves on to tell the two apart, and this model would be unbounded.
//
// The outcome of the last is also met by a visit, which gives in code, for every outcome a run can end on, what a
// program does next.
//
// It shows the outcomes `Infeasible`, `Unbounded`, `Optimal` and `InfeasibleOrUnbounded`, each met in code and
// printed (`stopping.cc` meets `Stopped`), the settings that make the simplex method do the work, `compute_iis` and its
// members, `dual_ray` and `primal_ray` checked as the certificates they are, and `ranging` of an optimal basis, with an
// end that is absent where the cost rises without limit.

#include <chrono>
#include <cmath>
#include <expected>
#include <iostream>
#include <optional>
#include <string_view>
#include <variant>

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

    // A model whose log is off, whose runs are bounded, and whose runs leave a ray where there is one: the simplex
    // method on the model as given, since presolve finds most such models without a basis and leaves none.
    hylix::Model quiet_simplex_model()
    {
        hylix::Model model;
        model.set(hylix::LogSettings::kOutput, false);
        model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
        model.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);
        model.set(hylix::RunSettings::kMethod, hylix::Method::kSimplex);
        return model;
    }

    // Whether `ray` proves `model` infeasible, as Farkas's lemma reads it. Summed with the ray's multipliers, the rows
    // give one row, whose coefficient of a variable is the sum of each multiplier times that variable's coefficient in
    // its row. Every point of the model makes that row at least the sum of each multiplier times the bound of its row
    // it uses, the lower bound where the multiplier is positive and the upper where it is negative. Where the greatest
    // value the row takes within the bounds of the variables falls short of that, no point can exist. Everything is
    // read from the model's own data.
    bool proves_infeasible(const hylix::Model& model, const hylix::DualRay& ray)
    {
        double asked = 0.0;
        for (const hylix::ConstraintId row : model.constraints())
        {
            const double multiplier = ray[row];
            if (multiplier > 0.0)
            {
                asked += multiplier * model.bounds(row).lower();
            }
            else if (multiplier < 0.0)
            {
                asked += multiplier * model.bounds(row).upper();
            }
        }

        double greatest = 0.0;
        for (const hylix::Variable variable : model.variables())
        {
            double coefficient = 0.0;
            for (const hylix::ConstraintId row : model.constraints())
            {
                coefficient += ray[row] * model.coefficient(row, variable);
            }
            if (coefficient > 0.0)
            {
                greatest += coefficient * model.bounds(variable).upper();
            }
            else if (coefficient < 0.0)
            {
                greatest += coefficient * model.bounds(variable).lower();
            }
        }
        std::cout << "  the rows summed by the ray reach at most " << greatest << " and must reach " << asked << '\n';
        return greatest < asked - 1e-9;
    }

    bool diagnose_infeasible()
    {
        hylix::Model model = quiet_simplex_model();
        const hylix::Variable x = model.add_variable("x");
        const hylix::Variable y = model.add_variable({.bounds = hylix::Bounds::free()}, "y");
        const hylix::Variable z = model.add_variable("z");
        const hylix::ConstraintId total = model.add_constraint(x + y >= 10, "total");
        const hylix::ConstraintId budget = model.add_constraint(2 * x + y <= 6, "budget");
        const hylix::ConstraintId spare = model.add_constraint(z <= 5, "spare");
        model.minimize(x + y + z);

        const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        std::cout << "the first model is " << result->outcome << '\n';
        if (!std::holds_alternative<hylix::Infeasible>(result->outcome))
        {
            std::cerr << "wrong answer: x + y cannot reach 10 within the budget\n";
            return false;
        }

        const std::optional<hylix::DualRay> ray = model.dual_ray();
        if (!ray.has_value())
        {
            std::cerr << "wrong answer: a simplex run that finds a model infeasible leaves a dual ray\n";
            return false;
        }
        std::cout << "  dual ray: total " << (*ray)[total] << ", budget " << (*ray)[budget] << ", spare "
                  << (*ray)[spare] << '\n';
        bool correct = expect(proves_infeasible(model, *ray), "the dual ray should prove the model infeasible");

        // No row alone breaks the bounds of its variables, so HiGHS's light test finds nothing: the search solves an
        // elastic form of the model for the rows, and reduces what it finds until no member can be dropped.
        model.set(hylix::IisSettings::kStrategy, {hylix::IisStrategy::kFromLp, hylix::IisStrategy::kIrreducible});
        const std::expected<std::optional<hylix::Iis>, hylix::IisError> found = model.compute_iis();
        if (!found)
        {
            std::cerr << "the search for an infeasible subsystem failed: " << found.error() << '\n';
            return false;
        }
        if (!found->has_value())
        {
            std::cerr << "wrong answer: the model is infeasible, so it has an infeasible subsystem\n";
            return false;
        }
        const hylix::Iis& iis = **found;
        std::cout << "  infeasible subsystem, " << iis.reduction() << ":\n";
        for (const hylix::IisMember<hylix::ConstraintId>& member : iis.constraints())
        {
            std::cout << "    " << model.name(member.handle).value_or("?") << ", its " << member.bound << " bound\n";
        }
        for (const hylix::IisMember<hylix::Variable>& member : iis.variables())
        {
            std::cout << "    " << model.name(member.handle).value_or("?") << ", its " << member.bound << " bound\n";
        }
        correct = expect(iis.reduction() == hylix::IisReduction::kIrreducible, "the subsystem should be irreducible") &&
            expect(iis.bound(total) == hylix::IisBound::kLower, "total should be in it by its lower bound") &&
            expect(iis.bound(budget) == hylix::IisBound::kUpper, "budget should be in it by its upper bound") &&
            expect(!iis.bound(spare).has_value(), "spare should not be in it") &&
            expect(iis.bound(x) == hylix::IisBound::kLower, "x should be in it by its lower bound") &&
            expect(!iis.bound(y).has_value(), "y should not be in it") &&
            expect(!iis.bound(z).has_value(), "z should not be in it") && correct;
        return correct;
    }

    bool diagnose_unbounded()
    {
        hylix::Model model = quiet_simplex_model();
        const hylix::Variable x = model.add_variable("x");
        const hylix::Variable y = model.add_variable();
        model.add_constraint(x - y <= 1);
        model.minimize(-x);

        const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        std::cout << "the second model is " << result->outcome << '\n';
        if (!std::holds_alternative<hylix::Unbounded>(result->outcome))
        {
            std::cerr << "wrong answer: -x falls without end\n";
            return false;
        }

        const std::optional<hylix::PrimalRay> ray = model.primal_ray();
        if (!ray.has_value())
        {
            std::cerr << "wrong answer: a simplex run that finds a model unbounded leaves a primal ray\n";
            return false;
        }
        const double step_x = (*ray)[x];
        const double step_y = (*ray)[y];
        std::cout << "  primal ray: x " << step_x << ", y " << step_y << '\n';
        // A step along the ray keeps every bound and every row, and lowers the objective.
        return expect(step_x >= 0.0 && step_y >= 0.0, "a step along the ray should keep x and y non-negative") &&
            expect(step_x - step_y <= 1e-9, "a step along the ray should keep x - y <= 1") &&
            expect(-step_x < 0.0, "a step along the ray should lower the objective");
    }

    bool range_optimal()
    {
        hylix::Model model = quiet_simplex_model();
        const hylix::Variable x = model.add_variable("x");
        const hylix::Variable y = model.add_variable("y");
        model.add_constraint(x + y >= 4);
        model.add_constraint(x - y <= 2);
        model.minimize(2 * x + 3 * y);

        const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        std::cout << "the third model is " << result->outcome << '\n';
        const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
        if (!optimal.has_value())
        {
            std::cerr << "wrong answer: the third model has an optimum\n";
            return false;
        }
        bool correct = expect(is_near(optimal->solution.objective(), 9.0), "the optimum should be 9");

        const std::optional<hylix::Ranging> ranging = model.ranging();
        if (!ranging.has_value())
        {
            std::cerr << "wrong answer: a simplex solve that ends optimal can be ranged\n";
            return false;
        }
        const hylix::RangingInterval& cost_of_x = (*ranging)[x].cost;
        const hylix::RangingInterval& cost_of_y = (*ranging)[y].cost;
        if (!cost_of_x.down.has_value() || !cost_of_x.up.has_value() || !cost_of_y.down.has_value())
        {
            std::cerr << "wrong answer: the cost of x has two ends, that of y a lower one\n";
            return false;
        }
        std::cout << "  the cost of x may move from " << cost_of_x.down->value << " to " << cost_of_x.up->value << '\n';
        std::cout << "  the cost of y may move from " << cost_of_y.down->value << " up "
                  << (cost_of_y.up.has_value() ? "to a limit" : "without limit") << '\n';
        correct = expect(is_near(cost_of_x.down->value, -3.0), "the cost of x should fall as far as -3") &&
            expect(is_near(cost_of_x.up->value, 3.0), "the cost of x should rise as far as 3") &&
            expect(is_near(cost_of_y.down->value, 2.0), "the cost of y should fall as far as 2") &&
            expect(!cost_of_y.up.has_value(), "the cost of y should rise without limit") && correct;
        return correct;
    }
    // What a program does next, for every outcome a run can end on: the exhaustive way, one function per case.
    struct NextStep
    {
        std::string_view operator()(const hylix::Optimal& /*optimal*/) const
        {
            return "read the solution";
        }

        std::string_view operator()(const hylix::Stopped& /*stopped*/) const
        {
            return "raise the limit that stopped it, or read its incumbent";
        }

        std::string_view operator()(const hylix::Infeasible& /*infeasible*/) const
        {
            return "compute an infeasible subsystem";
        }

        std::string_view operator()(const hylix::Unbounded& /*unbounded*/) const
        {
            return "read the primal ray";
        }

        std::string_view operator()(const hylix::InfeasibleOrUnbounded& /*either*/) const
        {
            return "solve again with kAllowInfeasibleOrUnbounded off, to tell the two apart";
        }
    };

    bool diagnose_either()
    {
        hylix::Model model;
        model.set(hylix::LogSettings::kOutput, false);
        model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
        model.set(hylix::RunSettings::kAllowInfeasibleOrUnbounded, true);
        const hylix::Variable x = model.add_variable("x");
        const hylix::Variable y = model.add_variable("y");
        model.add_constraint(y >= 1);
        model.minimize(-x + y);

        const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        std::cout << "the fourth model is " << result->outcome << "; next: " << std::visit(NextStep{}, result->outcome)
                  << '\n';
        return expect(std::holds_alternative<hylix::InfeasibleOrUnbounded>(result->outcome),
                      "presolve should find the objective falls without end, and not say whether a point exists");
    }
} // namespace

int main()
{
    const bool infeasible = diagnose_infeasible();
    const bool unbounded = diagnose_unbounded();
    const bool ranged = range_optimal();
    const bool either = diagnose_either();
    return infeasible && unbounded && ranged && either ? 0 : 1;
}
