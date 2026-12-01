// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Small models with answers worked by hand: `HandModel` and its makers, the model built through the library,
/// `BuiltModel` and `build`, and the point of a solve read back as plain data, `read_point` and `read_duals`.
///
/// Each hand model is written as plain data, `PlainModel`, apart from the library, with its answer worked by hand in
/// its doc. A test builds it through the library, solves it, reads the answer back and holds it to its certificate
/// and to the worked answer. Every model is tiny: a solve of it takes milliseconds.
///
/// The file uses `certificate.h` and `model_history.h` of the test library, and `model.h`, `solution.h`, the settings,
/// `bounds.h`, `comparison.h`, `arithmetic.h`, `lin_expr.h` and `variable.h` of the library. The tests of solving use
/// it.

#ifndef HYLIX_TESTING_HAND_MODELS_H_12125C8B_03B8_497F_9ECA_AF365C6C0331
#define HYLIX_TESTING_HAND_MODELS_H_12125C8B_03B8_497F_9ECA_AF365C6C0331

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/mip.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/certificate.h"
#include "hylix/testing/model_history.h"

namespace hylix::testing
{
    /// A model with its answer worked by hand.
    struct HandModel
    {
        /// The model.
        PlainModel model;
        /// The optimal objective; absent where the model has none.
        std::optional<double> objective;
        /// The optimal point, where it is the only one; empty otherwise.
        std::vector<double> values;
        /// The duals at the optimum, of a continuous model with one dual point; absent otherwise.
        std::optional<PlainDuals> duals;
    };

    /// The infinity of a bound.
    inline constexpr double kNoBound = std::numeric_limits<double>::infinity();

    /// A continuous program, solved by hand:
    ///
    ///     minimise 2x + 3y + z - w + 10
    ///     r0: x + y >= 4
    ///     r1: x - y <= 2
    ///     0 <= x <= 5, y >= 0, z >= 0, 0 <= w <= 2
    ///
    /// r0 and r1 tight give x = 3, y = 1; z rests at 0 and w at 2; the objective is 6 + 3 - 2 + 10 = 17. x and y are
    /// basic, so their reduced costs are 0: 2 = y0 + y1 and 3 = y0 - y1, so the duals are 2.5 and -0.5; z and w
    /// stand in no row, so their reduced costs are their costs, 1 and -1. Maximised with every cost negated, the
    /// point is the same, the objective is -7 + 10 = 3, and every dual and reduced cost is negated.
    ///
    /// @param sense Whether the costs are as written and minimised, or negated and maximised.
    /// @return The model and its answer.
    [[nodiscard]] inline HandModel program(const ObjectiveSense sense)
    {
        const double sign = sense == ObjectiveSense::kMinimize ? 1.0 : -1.0;
        return HandModel{
            .model =
                PlainModel{
                    .maximise = sense == ObjectiveSense::kMaximize,
                    .offset = 10.0,
                    .columns =
                        {
                            {.cost = sign * 2.0, .lower = 0.0, .upper = 5.0, .integer = false},
                            {.cost = sign * 3.0, .lower = 0.0, .upper = kNoBound, .integer = false},
                            {.cost = sign * 1.0, .lower = 0.0, .upper = kNoBound, .integer = false},
                            {.cost = sign * -1.0, .lower = 0.0, .upper = 2.0, .integer = false},
                        },
                    .rows =
                        {
                            {
                                .entries = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
                                .lower = 4.0,
                                .upper = kNoBound,
                            },
                            {
                                .entries = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = -1.0}},
                                .lower = -kNoBound,
                                .upper = 2.0,
                            },
                        },
                },
            .objective = sign * 7.0 + 10.0,
            .values = {3.0, 1.0, 0.0, 2.0},
            .duals =
                PlainDuals{
                    .row_duals = {sign * 2.5, sign * -0.5},
                    .reduced_costs = {0.0, 0.0, sign * 1.0, sign * -1.0},
                },
        };
    }

    /// A program with no feasible point: `0 <= x <= 1` and `x >= 2`.
    ///
    /// @return The model, which has no optimum.
    [[nodiscard]] inline HandModel infeasible_program()
    {
        return HandModel{
            .model =
                PlainModel{
                    .maximise = false,
                    .offset = 0.0,
                    .columns = {{.cost = 1.0, .lower = 0.0, .upper = 1.0, .integer = false}},
                    .rows = {{.entries = {{.variable = 0, .coefficient = 1.0}}, .lower = 2.0, .upper = kNoBound}},
                },
            .objective = std::nullopt,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A program of two rows that exclude each other: minimise `x + y` within `r0: x + y >= 4` and `r1: x + y <= 2`,
    /// `x, y >= 0`. The multipliers `1` and `-1` prove it infeasible: the two rows summed so give `0 >= 2`. Its
    /// irreducible infeasible subsystem is the lower bound of r0 and the upper bound of r1; no bound of a variable is
    /// needed, as the two rows exclude each other whatever x and y are.
    ///
    /// @return The model, which has no optimum.
    [[nodiscard]] inline HandModel conflicting_rows()
    {
        return HandModel{
            .model =
                PlainModel{
                    .maximise = false,
                    .offset = 0.0,
                    .columns =
                        {
                            {.cost = 1.0, .lower = 0.0, .upper = kNoBound, .integer = false},
                            {.cost = 1.0, .lower = 0.0, .upper = kNoBound, .integer = false},
                        },
                    .rows =
                        {
                            {
                                .entries = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
                                .lower = 4.0,
                                .upper = kNoBound,
                            },
                            {
                                .entries = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
                                .lower = -kNoBound,
                                .upper = 2.0,
                            },
                        },
                },
            .objective = std::nullopt,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A program with a variable whose bounds cross: minimise `x + y` within `r0: x + y <= 10`, `3 <= x <= 1`,
    /// `y >= 0`. Its irreducible infeasible subsystem is the two bounds of x.
    ///
    /// @return The model, which has no optimum.
    [[nodiscard]] inline HandModel crossing_bounds()
    {
        return HandModel{
            .model =
                PlainModel{
                    .maximise = false,
                    .offset = 0.0,
                    .columns =
                        {
                            {.cost = 1.0, .lower = 3.0, .upper = 1.0, .integer = false},
                            {.cost = 1.0, .lower = 0.0, .upper = kNoBound, .integer = false},
                        },
                    .rows =
                        {
                            {
                                .entries = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
                                .lower = -kNoBound,
                                .upper = 10.0,
                            },
                        },
                },
            .objective = std::nullopt,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A program whose objective has no bound: minimise `-x` within `x - y <= 1`, `x, y >= 0`; x and y grow together.
    ///
    /// @return The model, which has no optimum.
    [[nodiscard]] inline HandModel unbounded_program()
    {
        return HandModel{
            .model =
                PlainModel{
                    .maximise = false,
                    .offset = 0.0,
                    .columns =
                        {
                            {.cost = -1.0, .lower = 0.0, .upper = kNoBound, .integer = false},
                            {.cost = 0.0, .lower = 0.0, .upper = kNoBound, .integer = false},
                        },
                    .rows =
                        {
                            {
                                .entries = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = -1.0}},
                                .lower = -kNoBound,
                                .upper = 1.0,
                            },
                        },
                },
            .objective = std::nullopt,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A knapsack of six binaries: maximise the values 10, 13, 7, 8, 9, 4 within the weights 5, 7, 4, 5, 6, 3
    /// summing to at most 15. The best of the 64 points takes the items of weights 5, 7 and 3, of the value 27.
    ///
    /// @return The model and its answer.
    [[nodiscard]] inline HandModel knapsack()
    {
        const std::array<double, 6> values = {10.0, 13.0, 7.0, 8.0, 9.0, 4.0};
        const std::array<double, 6> weights = {5.0, 7.0, 4.0, 5.0, 6.0, 3.0};
        PlainModel model{
            .maximise = true,
            .offset = 0.0,
            .columns = {},
            .rows = {{.entries = {}, .lower = -kNoBound, .upper = 15.0}},
        };
        for (std::size_t item = 0; item < values.size(); ++item)
        {
            model.columns.push_back({.cost = values[item], .lower = 0.0, .upper = 1.0, .integer = true});
            model.rows[0].entries.push_back({.variable = item, .coefficient = weights[item]});
        }
        return HandModel{
            .model = model,
            .objective = 27.0,
            .values = {1.0, 1.0, 0.0, 0.0, 0.0, 1.0},
            .duals = std::nullopt,
        };
    }

    /// A subset sum of twelve binaries: the primes from 3 to 41, which must sum to exactly 118, half their sum, with
    /// nothing minimised. A rounding of its relaxation seldom meets the equation, so a tree search stopped before its
    /// root has looked for a point has none.
    ///
    /// @return The model, whose optimum is any point that meets the equation, of the objective 0.
    [[nodiscard]] inline HandModel subset_sum()
    {
        const std::array<double, 12> weights = {3.0, 5.0, 7.0, 11.0, 13.0, 17.0, 19.0, 23.0, 29.0, 31.0, 37.0, 41.0};
        PlainModel model{
            .maximise = false,
            .offset = 0.0,
            .columns = {},
            .rows = {{.entries = {}, .lower = 118.0, .upper = 118.0}},
        };
        for (std::size_t item = 0; item < weights.size(); ++item)
        {
            model.columns.push_back({.cost = 0.0, .lower = 0.0, .upper = 1.0, .integer = true});
            model.rows[0].entries.push_back({.variable = item, .coefficient = weights[item]});
        }
        return HandModel{
            .model = model,
            .objective = 0.0,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A knapsack of 24 binaries whose values are their weights and five more, the weights `10 + (37 i mod 41)`
    /// and the capacity half their sum: a model on which a tree search finds feasible points before it can prove
    /// the best.
    ///
    /// @return The model, whose optimum is not worked by hand.
    [[nodiscard]] inline HandModel correlated_knapsack()
    {
        PlainModel model{
            .maximise = true,
            .offset = 0.0,
            .columns = {},
            .rows = {{.entries = {}, .lower = -kNoBound, .upper = 0.0}},
        };
        double total = 0.0;
        for (std::size_t item = 0; item < 24; ++item)
        {
            // Exact: the remainder is below 41.
            const double weight = 10.0 + static_cast<double>((37 * item) % 41);
            model.columns.push_back({.cost = weight + 5.0, .lower = 0.0, .upper = 1.0, .integer = true});
            model.rows[0].entries.push_back({.variable = item, .coefficient = weight});
            total += weight;
        }
        model.rows[0].upper = std::floor(total / 2.0);
        return HandModel{
            .model = model,
            .objective = std::nullopt,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A model of no variable whose rows admit 0, `-1 <= 0 <= 1` and `0 <= 0 <= 0`, with the objective's constant 4:
    /// its optimum is the empty point, of the objective 4.
    ///
    /// @return The model and its answer.
    [[nodiscard]] inline HandModel empty_feasible()
    {
        return HandModel{
            .model =
                PlainModel{
                    .maximise = false,
                    .offset = 4.0,
                    .columns = {},
                    .rows =
                        {
                            {.entries = {}, .lower = -1.0, .upper = 1.0},
                            {.entries = {}, .lower = 0.0, .upper = 0.0},
                        },
                },
            .objective = 4.0,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A model of no variable with a row that does not admit 0, `2 <= 0 <= 3`: it has no feasible point.
    ///
    /// @return The model, which has no optimum.
    [[nodiscard]] inline HandModel empty_infeasible()
    {
        return HandModel{
            .model =
                PlainModel{
                    .maximise = false,
                    .offset = 0.0,
                    .columns = {},
                    .rows =
                        {
                            {.entries = {}, .lower = -1.0, .upper = 1.0},
                            {.entries = {}, .lower = 2.0, .upper = 3.0},
                        },
                },
            .objective = std::nullopt,
            .values = {},
            .duals = std::nullopt,
        };
    }

    /// A model built through the library from a plain one: the model, and its variables and constraints by place.
    struct BuiltModel
    {
        /// The model, quiet, on two threads, and bounded by ten seconds and ten thousand nodes.
        Model model;
        /// Its variables, by the place of their column in the plain model.
        std::vector<Variable> variables;
        /// Its constraints, by the place of their row in the plain model.
        std::vector<ConstraintId> constraints;
    };

    /// `plain` built through the library, on a model that lived through `history`: a variable per column and a
    /// constraint per row, in order, and the objective. The model logs nothing, its runs use two threads, so that
    /// test binaries run side by side do not each start a thread per core, and they stop after ten seconds, or ten
    /// thousand nodes of a tree search, both far above what a hand model needs.
    ///
    /// @param plain The model as the test wrote it.
    /// @param history What the model went through before `plain` is built on it.
    /// @return The model built.
    [[nodiscard]] inline BuiltModel build(const PlainModel& plain, const ModelHistory history = ModelHistory::kFresh)
    {
        BuiltModel built{
            .model = model_after(history),
            .variables = {},
            .constraints = {},
        };
        Model& model = built.model;
        model.set(LogSettings::kOutput, false);
        model.set(RunSettings::kThreads, ThreadCount::of(2));
        model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
        model.set(MipSettings::kNodeLimit, Limit<std::int32_t>::at(10000));
        for (const PlainColumn& column : plain.columns)
        {
            built.variables.push_back(model.add_variable(VariableSpec{
                .bounds = Bounds::between(column.lower, column.upper),
                .type = column.integer ? VariableType::kInteger : VariableType::kContinuous,
                .objective = column.cost,
            }));
        }
        for (const PlainRow& row : plain.rows)
        {
            LinExpr expression;
            for (const PlainEntry& entry : row.entries)
            {
                expression += entry.coefficient * built.variables.at(entry.variable);
            }
            built.constraints.push_back(model.add_constraint(between(row.lower, expression, row.upper)));
        }
        model.set_objective_offset(plain.offset);
        model.set_objective_sense(plain.maximise ? ObjectiveSense::kMaximize : ObjectiveSense::kMinimize);
        return built;
    }

    /// The point of `solution` as plain data, read through the library's own reads by the places of `built`.
    ///
    /// @param solution The solution of a solve of `built`.
    /// @param built The model that was solved.
    /// @return The values, the activities and the objective.
    [[nodiscard]] inline PlainPoint read_point(const Solution& solution, const BuiltModel& built)
    {
        PlainPoint point{
            .values = {},
            .activities = {},
            .objective = solution.objective(),
        };
        for (const double value : solution.values(built.variables))
        {
            point.values.push_back(value);
        }
        for (const ConstraintId constraint : built.constraints)
        {
            point.activities.push_back(solution.activity(constraint));
        }
        return point;
    }

    /// The dual point of `duals` as plain data, read through the library's own reads by the places of `built`.
    ///
    /// @param duals The dual solution of a solve of `built`.
    /// @param built The model that was solved.
    /// @return The duals and the reduced costs.
    [[nodiscard]] inline PlainDuals read_duals(const DualSolution& duals, const BuiltModel& built)
    {
        PlainDuals read;
        for (const double dual : duals.duals(built.constraints))
        {
            read.row_duals.push_back(dual);
        }
        for (const double reduced : duals.reduced_costs(built.variables))
        {
            read.reduced_costs.push_back(reduced);
        }
        return read;
    }
} // namespace hylix::testing

#endif // HYLIX_TESTING_HAND_MODELS_H_12125C8B_03B8_497F_9ECA_AF365C6C0331
