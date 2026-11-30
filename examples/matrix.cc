// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The matrix, for the power user. The workshop of doors x and windows y is made from arrays, as a program that has
// its matrix already would make it:
//
//     maximise    3x + 5y
//     subject to  x        <= 4      row 0
//                 2y       <= 12     row 1
//                 3x + 2y  <= 18     row 2
//
// Its optimum is 36, at x = 2, y = 6. Then it is changed by its entries:
//
// - the coefficient of x in row 2 becomes 1, so row 2 reads x + 2y <= 18: x = 4, y = 6 fit, and the optimum is 42;
// - row 2 is replaced by 2x + 3y <= 18, its entries read one by one as they arrive and gathered: a window is worth
//   5/3 per unit of the row and a door 3/2, so the optimum is 30, at x = 0, y = 6;
// - a row x + y <= 5 is added from compressed arrays: the optimum is 25, at x = 0, y = 5;
// - that row is scaled by 2, which changes no point: 25 still;
// - a variable z of cost 1 is added from a compressed column, in the new row alone: a unit of z uses the row as a
//   window does and is worth less, so z stays 0 and the optimum stays 25;
// - z is counted in units of twice the size, its column and its cost doubled: it is worth as little per unit of the
//   row, and the optimum stays 25.
//
// Arrays from outside are checked on the way in: a set of starts that decreases is refused with its reason.
//
// It shows `CompressedRows::make` and its refusal, `Model::from_rows`, the matrix read by row and by column, by id and
// by position, HiGHS's three arrays walked by the program's own loop, `set_coefficient`, `replace_row` with a
// `LinExpr` gathered by `+=`, rows and columns added in bulk, `scale_row`, `scale_column`, and the positions of ids.

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iostream>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "hylix/hylix.h"

namespace
{
    // An entry of a row as it arrives from elsewhere: the column of a variable and its coefficient.
    struct ArrivingEntry
    {
        std::size_t column;
        double value;
    };

    // The new row 2, as it arrives: 2x + 3y.
    constexpr std::array<ArrivingEntry, 2> kNewRow = {{
        {.column = 0, .value = 2.0},
        {.column = 1, .value = 3.0},
    }};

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

    // The optimum of a run of `model`, where it has one.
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

    // Whether the next run of `model` ends optimal at `expected`, and says so.
    bool solves_to(hylix::Model& model, const std::string_view step, const double expected)
    {
        const std::optional<double> optimum = optimum_of(model);
        std::cout << step << ": " << (optimum.has_value() ? *optimum : std::nan("")) << '\n';
        return expect(optimum.has_value() && is_near(*optimum, expected), step);
    }
} // namespace

int main()
{
    const std::expected<hylix::CompressedRows, hylix::MatrixBreach> broken =
        hylix::CompressedRows::make({0, 2, 1, 2}, {hylix::VariableId{0}, hylix::VariableId{1}}, {1.0, 1.0});
    if (broken.has_value())
    {
        std::cerr << "wrong answer: starts that decrease are no matrix\n";
        return 1;
    }
    std::cout << "refused: " << broken.error() << '\n';

    const std::expected<hylix::CompressedRows, hylix::MatrixBreach> rows = hylix::CompressedRows::make(
        {0, 1, 2, 4}, {hylix::VariableId{0}, hylix::VariableId{1}, hylix::VariableId{0}, hylix::VariableId{1}},
        {1.0, 2.0, 3.0, 2.0});
    if (!rows)
    {
        std::cerr << "wrong answer: the rows of the workshop are a matrix: " << rows.error() << '\n';
        return 1;
    }
    const std::array<hylix::Bounds, 3> row_bounds = {
        hylix::Bounds::at_most(4.0),
        hylix::Bounds::at_most(12.0),
        hylix::Bounds::at_most(18.0),
    };
    const std::array<hylix::VariableSpec, 2> variables = {
        hylix::VariableSpec{.objective = 3.0},
        hylix::VariableSpec{.objective = 5.0},
    };
    // The model is set up before it is made from the arrays, so that nothing it does is logged.
    hylix::Model quiet;
    quiet.set(hylix::LogSettings::kOutput, false);
    quiet.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    hylix::Model model =
        hylix::Model::from_rows(*rows, row_bounds, variables, hylix::ObjectiveSense::kMaximize, 0.0, std::move(quiet));

    const hylix::Variable x = model.variables()[0];
    const hylix::Variable y = model.variables()[1];
    const hylix::ConstraintId third_crew = model.constraints()[2];

    const hylix::RowwiseMatrix by_row = model.rowwise();
    for (const hylix::ConstraintId constraint : model.constraints())
    {
        std::cout << constraint << ':';
        for (const hylix::Entry<hylix::VariableId> entry : by_row[constraint])
        {
            std::cout << "  " << entry;
        }
        std::cout << '\n';
    }

    // HiGHS's own arrays under a loop of the program's: each row's value at x = 2, y = 6.
    const std::array<double, 2> point = {2.0, 6.0};
    const std::span<const std::int32_t> starts = by_row.starts();
    const hylix::PositionColumn<hylix::Column> columns = by_row.columns();
    const std::span<const double> values = by_row.values();
    std::vector<double> activities;
    for (std::size_t row = 0; row < by_row.row_count(); ++row)
    {
        double activity = 0.0;
        for (std::int32_t entry = starts[row]; entry < starts[row + 1]; ++entry)
        {
            const auto place = static_cast<std::size_t>(entry); // a start is never negative
            activity += values[place] * point[columns[place].value()];
        }
        activities.push_back(activity);
    }
    std::cout << "the rows at x = 2, y = 6: " << activities[0] << ' ' << activities[1] << ' ' << activities[2] << '\n';
    bool correct = expect(is_near(activities[2], 18.0), "the third row should be 18 at x = 2, y = 6");

    std::cout << "the column of y:";
    for (const hylix::Entry<hylix::ConstraintId> entry : model.columnwise()[y])
    {
        std::cout << "  " << entry;
    }
    std::cout << '\n';
    std::cout << y << " stands at " << model.column_of(y) << ", " << third_crew << " at " << model.row_of(third_crew)
              << '\n';

    correct = solves_to(model, "made from arrays", 36.0) && correct;

    model.set_coefficient(third_crew, x, 1.0);
    correct = expect(is_near(model.coefficient(third_crew, x), 1.0), "the coefficient should be changed") && correct;
    correct = solves_to(model, "with x + 2y <= 18", 42.0) && correct;

    // The program gathers the row as it reads it, a term at a time.
    hylix::LinExpr new_row;
    for (const auto& [column, value] : kNewRow)
    {
        new_row += value * model.variable_at(hylix::Column{column});
    }
    model.replace_row(third_crew, new_row);
    std::cout << "row 2 is now " << model.describe(third_crew) << '\n';
    correct = solves_to(model, "with 2x + 3y <= 18", 30.0) && correct;

    hylix::CompressedRows extra;
    extra.append(std::array{
        hylix::Entry<hylix::VariableId>{.id = x.id(), .value = 1.0},
        hylix::Entry<hylix::VariableId>{.id = y.id(), .value = 1.0},
    });
    const std::array<hylix::Bounds, 1> extra_bounds = {hylix::Bounds::at_most(5.0)};
    const hylix::IdBlock<hylix::ConstraintId> added_rows = model.add_constraints(extra, extra_bounds);
    const hylix::ConstraintId total = added_rows[0];
    correct = solves_to(model, "with x + y <= 5", 25.0) && correct;

    model.scale_row(total, 2.0);
    correct = solves_to(model, "with the new row scaled by 2", 25.0) && correct;

    hylix::CompressedColumns extra_column;
    extra_column.append(std::array{hylix::Entry<hylix::ConstraintId>{.id = total, .value = 2.0}});
    const std::array<hylix::VariableSpec, 1> extra_spec = {hylix::VariableSpec{.objective = 1.0}};
    const hylix::VariableArray<1> added_columns = model.add_variables(extra_column, extra_spec);
    const hylix::Variable z = added_columns[0];
    correct = solves_to(model, "with z", 25.0) && correct;
    std::cout << "the model holds " << model.nonzero_count() << " entries\n";
    correct = expect(model.nonzero_count() == 7, "the model should hold 7 entries") && correct;
    correct = expect(is_near(model.coefficient(total, z), 2.0), "z should stand in the new row") && correct;

    // z counted in units of twice the size: its column and its cost doubled, its bounds halved.
    model.scale_column(z, 2.0);
    correct = expect(is_near(model.coefficient(total, z), 4.0) && is_near(model.objective_coefficient(z), 2.0),
                     "the column and the cost of z should be doubled") &&
        correct;
    correct = solves_to(model, "with z scaled by 2", 25.0) && correct;

    return correct ? 0 : 1;
}
