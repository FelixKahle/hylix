// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The answers of a solve checked by certificate, from the model's data alone: `check_feasible`, `check_within`,
/// `check_optimal`, `check_dual_ray`, `check_primal_ray`, `check_irreducible_infeasible` and `best_by_enumeration`,
/// over a model written as plain data, `PlainModel`, a point read back as plain data, `PlainPoint` and `PlainDuals`, a
/// subsystem of a model, `PlainMember` and `subsystem_of`, and the interval of a sum, `PlainInterval`.
///
/// The library has no second implementation to compare with; what it must get right is the passage: that the model
/// HiGHS solved is the one the test wrote, and that the answer read back is the one HiGHS gave, with the right sign
/// on the right id. A certificate takes the model as the test wrote it, not as a `Model`, and shares no reasoning
/// with the library: a sign flipped, a value read at the wrong place, an offset lost, each fails it.
///
/// - `check_feasible`: every bound and row holds within the tolerance, every integer variable is integral, the
///   activities read back are the rows' values at the point, and the objective read back is its value there.
/// - `check_optimal`, for a continuous model: feasible; every reduced cost read back is the cost less the duals times
///   the column; the duals and the reduced costs have the signs the sense of the objective asks of the bound each row
///   and variable stands at, and are zero where it stands at none.
/// - `check_dual_ray`: multipliers of the rows that prove a model infeasible, Farkas's way; `check_primal_ray`: a
///   direction that keeps every bound and row and improves the objective without end.
/// - `check_irreducible_infeasible`: a subsystem proved infeasible by multipliers, each of whose bounds is shown needed
///   by a point within the subsystem with that bound dropped.
/// - `best_by_enumeration`, for a tiny mixed-integer model: the best objective over every integer point.
///
/// The file uses nothing of the library. The tests of solving use it.

#ifndef HYLIX_TESTING_CERTIFICATE_H_E835C0A9_EF8E_45BB_95C4_A5E0C7DF91E2
#define HYLIX_TESTING_CERTIFICATE_H_E835C0A9_EF8E_45BB_95C4_A5E0C7DF91E2

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

#include "absl/log/check.h"
#include "gtest/gtest.h"

namespace hylix::testing
{
    /// A coefficient of a row: the variable, by its place among the model's columns, and the coefficient.
    struct PlainEntry
    {
        /// The place of the variable among the columns, its id where nothing was removed.
        std::size_t variable;
        /// The coefficient.
        double coefficient;
    };

    /// A row as a test writes it: its entries and its bounds, the constant of its expression moved into them.
    struct PlainRow
    {
        /// The entries, each variable once.
        std::vector<PlainEntry> entries;
        /// The lower bound; `-inf` for none.
        double lower;
        /// The upper bound; `inf` for none.
        double upper;
    };

    /// A column as a test writes it.
    struct PlainColumn
    {
        /// The coefficient in the objective.
        double cost;
        /// The lower bound; `-inf` for none.
        double lower;
        /// The upper bound; `inf` for none.
        double upper;
        /// Whether the variable is integer.
        bool integer;
    };

    /// A model as a test writes it, apart from the library.
    struct PlainModel
    {
        /// Whether the objective is maximised; minimised where `false`.
        bool maximise;
        /// The constant of the objective.
        double offset;
        /// The columns, by the place of their variable.
        std::vector<PlainColumn> columns;
        /// The rows, by the place of their constraint.
        std::vector<PlainRow> rows;
    };

    /// A primal point as read back from a solve, by the places of the variables and of the constraints.
    struct PlainPoint
    {
        /// The value of each variable.
        std::vector<double> values;
        /// The activity of each row, as read back.
        std::vector<double> activities;
        /// The objective, as read back.
        double objective;
    };

    /// A dual point as read back from a solve.
    struct PlainDuals
    {
        /// The dual of each row.
        std::vector<double> row_duals;
        /// The reduced cost of each variable.
        std::vector<double> reduced_costs;
    };

    /// The value of `row` at `values`, summed from the model's data.
    ///
    /// @param row The row.
    /// @param values The value of each variable.
    /// @return The sum of each coefficient times its variable's value.
    [[nodiscard]] inline double row_value(const PlainRow& row, const std::vector<double>& values)
    {
        double sum = 0.0;
        for (const PlainEntry& entry : row.entries)
        {
            sum += entry.coefficient * values.at(entry.variable);
        }
        return sum;
    }

    /// The objective at `values`, summed from the model's data, its offset included.
    ///
    /// @param model The model.
    /// @param values The value of each variable.
    /// @return The offset plus each cost times its variable's value.
    [[nodiscard]] inline double objective_value(const PlainModel& model, const std::vector<double>& values)
    {
        double sum = model.offset;
        for (std::size_t column = 0; column < model.columns.size(); ++column)
        {
            sum += model.columns[column].cost * values.at(column);
        }
        return sum;
    }

    /// Whether `value` lies within `[lower, upper]`, widened by `tolerance` on each side.
    ///
    /// @param value The value.
    /// @param lower The lower bound.
    /// @param upper The upper bound.
    /// @param tolerance How far outside the interval a value may lie.
    /// @return `true` where it lies within.
    [[nodiscard]] inline bool within(const double value, const double lower, const double upper, const double tolerance)
    {
        return lower - tolerance <= value && value <= upper + tolerance;
    }

    /// Whether `point` is feasible for `model`, and its activities and objective are those of its values.
    ///
    /// @param model The model as the test wrote it.
    /// @param point The point as read back.
    /// @param tolerance How far a bound or a row may be broken, an integer missed, or a value read back differ.
    /// @return Success, or a failure that names the first breach.
    [[nodiscard]] inline ::testing::AssertionResult check_feasible(const PlainModel& model, const PlainPoint& point,
                                                                   const double tolerance)
    {
        if (point.values.size() != model.columns.size() || point.activities.size() != model.rows.size())
        {
            return ::testing::AssertionFailure()
                << "the point has " << point.values.size() << " values and " << point.activities.size()
                << " activities for a model of " << model.columns.size() << " columns and " << model.rows.size()
                << " rows";
        }
        for (std::size_t column = 0; column < model.columns.size(); ++column)
        {
            const PlainColumn& held = model.columns[column];
            const double value = point.values[column];
            if (!within(value, held.lower, held.upper, tolerance))
            {
                return ::testing::AssertionFailure() << "the value " << value << " of variable " << column
                                                     << " lies outside [" << held.lower << ", " << held.upper << "]";
            }
            if (held.integer && std::abs(value - std::round(value)) > tolerance)
            {
                return ::testing::AssertionFailure()
                    << "the value " << value << " of the integer variable " << column << " is not integral";
            }
        }
        for (std::size_t row = 0; row < model.rows.size(); ++row)
        {
            const double value = row_value(model.rows[row], point.values);
            if (std::abs(value - point.activities[row]) > tolerance)
            {
                return ::testing::AssertionFailure() << "the activity " << point.activities[row] << " of row " << row
                                                     << " read back is not its value " << value << " at the point";
            }
            if (!within(value, model.rows[row].lower, model.rows[row].upper, tolerance))
            {
                return ::testing::AssertionFailure() << "row " << row << " has the value " << value << " outside ["
                                                     << model.rows[row].lower << ", " << model.rows[row].upper << "]";
            }
        }
        const double objective = objective_value(model, point.values);
        if (std::abs(objective - point.objective) > tolerance)
        {
            return ::testing::AssertionFailure() << "the objective " << point.objective
                                                 << " read back is not its value " << objective << " at the point";
        }
        return ::testing::AssertionSuccess();
    }

    /// Whether `multiplier`, the dual of a row or the reduced cost of a variable whose value is `value` within
    /// `[lower, upper]`, has the sign HiGHS's convention asks of a minimised model: not negative where the value
    /// stands at its lower bound alone, not positive at its upper bound alone, any at both, and zero at neither.
    ///
    /// @param multiplier The dual or reduced cost, in the sense of a minimised model.
    /// @param value The value of the row or the variable.
    /// @param lower Its lower bound.
    /// @param upper Its upper bound.
    /// @param tolerance How close a value counts as at its bound, and a multiplier as of its sign.
    /// @return `true` where the sign is right.
    [[nodiscard]] inline bool has_sign_of_bound(const double multiplier, const double value, const double lower,
                                                const double upper, const double tolerance)
    {
        const bool at_lower = std::abs(value - lower) <= tolerance;
        const bool at_upper = std::abs(upper - value) <= tolerance;
        if (at_lower && at_upper)
        {
            return true;
        }
        if (at_lower)
        {
            return multiplier >= -tolerance;
        }
        if (at_upper)
        {
            return multiplier <= tolerance;
        }
        return std::abs(multiplier) <= tolerance;
    }

    /// Whether `point` and `duals` are an optimal pair for the continuous `model`: the point is feasible, every
    /// reduced cost is the cost less the duals times the column, and every dual and reduced cost has the sign the
    /// bound of its row or variable asks, which is complementary slackness.
    ///
    /// @param model The continuous model as the test wrote it.
    /// @param point The point as read back.
    /// @param duals The duals as read back.
    /// @param tolerance How far a bound or a row may be broken, a value read back differ, or a sign be missed.
    /// @return Success, or a failure that names the first breach.
    [[nodiscard]] inline ::testing::AssertionResult check_optimal(const PlainModel& model, const PlainPoint& point,
                                                                  const PlainDuals& duals, const double tolerance)
    {
        if (const ::testing::AssertionResult feasible = check_feasible(model, point, tolerance); !feasible)
        {
            return feasible;
        }
        if (duals.row_duals.size() != model.rows.size() || duals.reduced_costs.size() != model.columns.size())
        {
            return ::testing::AssertionFailure()
                << "the duals have " << duals.row_duals.size() << " duals and " << duals.reduced_costs.size()
                << " reduced costs for a model of " << model.rows.size() << " rows and " << model.columns.size()
                << " columns";
        }
        std::vector<double> expected_costs(model.columns.size());
        for (std::size_t column = 0; column < model.columns.size(); ++column)
        {
            expected_costs[column] = model.columns[column].cost;
        }
        for (std::size_t row = 0; row < model.rows.size(); ++row)
        {
            for (const PlainEntry& entry : model.rows[row].entries)
            {
                expected_costs.at(entry.variable) -= entry.coefficient * duals.row_duals[row];
            }
        }
        // In HiGHS's convention a maximised model has every multiplier of the opposite sign.
        const double sense = model.maximise ? -1.0 : 1.0;
        for (std::size_t column = 0; column < model.columns.size(); ++column)
        {
            const double reduced = duals.reduced_costs[column];
            if (std::abs(reduced - expected_costs[column]) > tolerance)
            {
                return ::testing::AssertionFailure()
                    << "the reduced cost " << reduced << " of variable " << column
                    << " read back is not its cost less the duals times its column, " << expected_costs[column];
            }
            const PlainColumn& held = model.columns[column];
            if (!has_sign_of_bound(sense * reduced, point.values[column], held.lower, held.upper, tolerance))
            {
                return ::testing::AssertionFailure()
                    << "the reduced cost " << reduced << " of variable " << column << " at " << point.values[column]
                    << " within [" << held.lower << ", " << held.upper << "] has the wrong sign";
            }
        }
        for (std::size_t row = 0; row < model.rows.size(); ++row)
        {
            const double dual = duals.row_duals[row];
            const double value = row_value(model.rows[row], point.values);
            if (!has_sign_of_bound(sense * dual, value, model.rows[row].lower, model.rows[row].upper, tolerance))
            {
                return ::testing::AssertionFailure()
                    << "the dual " << dual << " of row " << row << " at " << value << " within ["
                    << model.rows[row].lower << ", " << model.rows[row].upper << "] has the wrong sign";
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// Whether `values` lie within every bound and every row of `model`, widened by `tolerance`; integrality is not
    /// asked.
    ///
    /// @param model The model as the test wrote it.
    /// @param values The value of each variable.
    /// @param tolerance How far a bound or a row may be broken.
    /// @return Success, or a failure that names the first breach.
    [[nodiscard]] inline ::testing::AssertionResult
    check_within(const PlainModel& model, const std::vector<double>& values, const double tolerance)
    {
        if (values.size() != model.columns.size())
        {
            return ::testing::AssertionFailure()
                << "the point has " << values.size() << " values for a model of " << model.columns.size() << " columns";
        }
        for (std::size_t column = 0; column < model.columns.size(); ++column)
        {
            const PlainColumn& held = model.columns[column];
            if (!within(values[column], held.lower, held.upper, tolerance))
            {
                return ::testing::AssertionFailure() << "the value " << values[column] << " of variable " << column
                                                     << " lies outside [" << held.lower << ", " << held.upper << "]";
            }
        }
        for (std::size_t row = 0; row < model.rows.size(); ++row)
        {
            const double value = row_value(model.rows[row], values);
            if (!within(value, model.rows[row].lower, model.rows[row].upper, tolerance))
            {
                return ::testing::AssertionFailure() << "row " << row << " has the value " << value << " outside ["
                                                     << model.rows[row].lower << ", " << model.rows[row].upper << "]";
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// The least and the greatest value a sum of terms `factor * x` takes, each `x` within its interval: the interval
    /// of the sum, built term by term. A factor within `tolerance` of zero adds nothing.
    struct PlainInterval
    {
        /// The least value; `-inf` where it has none.
        double lower = 0.0;
        /// The greatest value; `inf` where it has none.
        double upper = 0.0;

        /// Adds the term `factor * x`, `x` within `[least, greatest]`.
        ///
        /// @param factor The factor.
        /// @param least The least value of `x`; `-inf` for none.
        /// @param greatest The greatest value of `x`; `inf` for none.
        /// @param tolerance How close to zero a factor counts as zero.
        void add(const double factor, const double least, const double greatest, const double tolerance)
        {
            if (factor > tolerance)
            {
                lower += factor * least;
                upper += factor * greatest;
            }
            else if (factor < -tolerance)
            {
                lower += factor * greatest;
                upper += factor * least;
            }
        }
    };

    /// Whether `multipliers`, one per row of `model`, prove it infeasible, Farkas's way: the rows summed with the
    /// multipliers give a row `z x` whose value, each variable within its bounds, cannot meet the bounds the
    /// multipliers give that sum. It proves infeasibility whatever the sign of the multipliers, as a proof turned is
    /// a proof: it holds no sign the library promises, which a test pins by hand.
    ///
    /// @param model The model as the test wrote it.
    /// @param multipliers The multiplier of each row.
    /// @param tolerance How close to zero a multiplier or a coefficient of the sum counts as zero, and how far the two
    ///     intervals must lie apart.
    /// @return Success, or a failure that says why the multipliers prove nothing.
    [[nodiscard]] inline ::testing::AssertionResult
    check_dual_ray(const PlainModel& model, const std::vector<double>& multipliers, const double tolerance)
    {
        if (multipliers.size() != model.rows.size())
        {
            return ::testing::AssertionFailure() << "the ray has " << multipliers.size()
                                                 << " multipliers for a model of " << model.rows.size() << " rows";
        }
        PlainInterval bounds_of_sum;
        std::vector<double> sum(model.columns.size(), 0.0);
        bool any = false;
        for (std::size_t row = 0; row < model.rows.size(); ++row)
        {
            const double multiplier = multipliers[row];
            any = any || std::abs(multiplier) > tolerance;
            bounds_of_sum.add(multiplier, model.rows[row].lower, model.rows[row].upper, tolerance);
            for (const PlainEntry& entry : model.rows[row].entries)
            {
                sum.at(entry.variable) += multiplier * entry.coefficient;
            }
        }
        if (!any)
        {
            return ::testing::AssertionFailure() << "every multiplier of the ray is zero";
        }
        PlainInterval value_of_sum;
        for (std::size_t column = 0; column < model.columns.size(); ++column)
        {
            value_of_sum.add(sum[column], model.columns[column].lower, model.columns[column].upper, tolerance);
        }
        if (value_of_sum.upper < bounds_of_sum.lower - tolerance ||
            value_of_sum.lower > bounds_of_sum.upper + tolerance)
        {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
            << "the rows summed with the multipliers take values in [" << value_of_sum.lower << ", "
            << value_of_sum.upper << "], which meets the bounds of the sum, [" << bounds_of_sum.lower << ", "
            << bounds_of_sum.upper << "]";
    }

    /// Whether `direction`, one value per variable of `model`, is a ray along which its objective has no bound: a
    /// step along it from a feasible point keeps every bound and every row, and improves the objective in its sense.
    /// It proves the direction, not that a feasible point exists: the direction of an infeasible model passes it too,
    /// so a test holds the model's feasibility apart.
    ///
    /// @param model The model as the test wrote it.
    /// @param direction The value of each variable.
    /// @param tolerance How far a bound or a row may be broken along the ray, and how much the objective must improve.
    /// @return Success, or a failure that names the first breach.
    [[nodiscard]] inline ::testing::AssertionResult
    check_primal_ray(const PlainModel& model, const std::vector<double>& direction, const double tolerance)
    {
        if (direction.size() != model.columns.size())
        {
            return ::testing::AssertionFailure() << "the ray has " << direction.size() << " values for a model of "
                                                 << model.columns.size() << " columns";
        }
        for (std::size_t column = 0; column < model.columns.size(); ++column)
        {
            const PlainColumn& held = model.columns[column];
            const double step = direction[column];
            if ((std::isfinite(held.lower) && step < -tolerance) || (std::isfinite(held.upper) && step > tolerance))
            {
                return ::testing::AssertionFailure() << "the ray moves variable " << column << " by " << step
                                                     << " past a bound of [" << held.lower << ", " << held.upper << "]";
            }
        }
        for (std::size_t row = 0; row < model.rows.size(); ++row)
        {
            const double step = row_value(model.rows[row], direction);
            if ((std::isfinite(model.rows[row].lower) && step < -tolerance) ||
                (std::isfinite(model.rows[row].upper) && step > tolerance))
            {
                return ::testing::AssertionFailure()
                    << "the ray moves row " << row << " by " << step << " past a bound of [" << model.rows[row].lower
                    << ", " << model.rows[row].upper << "]";
            }
        }
        const double gain = objective_value(model, direction) - model.offset;
        if (model.maximise ? gain <= tolerance : gain >= -tolerance)
        {
            return ::testing::AssertionFailure() << "the ray changes the objective by " << gain << ", which does not "
                                                 << (model.maximise ? "increase" : "decrease") << " it";
        }
        return ::testing::AssertionSuccess();
    }

    /// A row or a column of a subsystem of a model, by its place, with which of its bounds the subsystem keeps.
    struct PlainMember
    {
        /// The place of the row or the column in the model.
        std::size_t place;
        /// Whether the subsystem keeps its lower bound.
        bool lower;
        /// Whether the subsystem keeps its upper bound.
        bool upper;
    };

    /// The subsystem of `model` that keeps the rows `rows` and the bounds of the columns `columns`, each with the
    /// bounds its member names: every other row left out, and every other bound of a column dropped. The columns
    /// keep their places, so that a point of the model is a point of the subsystem.
    ///
    /// @param model The model as the test wrote it.
    /// @param rows The rows kept.
    /// @param columns The columns whose bounds are kept.
    /// @return The subsystem, of the model's columns and the rows kept, in the order of `rows`.
    [[nodiscard]] inline PlainModel subsystem_of(const PlainModel& model, const std::vector<PlainMember>& rows,
                                                 const std::vector<PlainMember>& columns)
    {
        constexpr double kNone = std::numeric_limits<double>::infinity();
        PlainModel subsystem{
            .maximise = model.maximise,
            .offset = model.offset,
            .columns = model.columns,
            .rows = {},
        };
        for (PlainColumn& column : subsystem.columns)
        {
            column.lower = -kNone;
            column.upper = kNone;
        }
        for (const PlainMember& member : columns)
        {
            const PlainColumn& held = model.columns.at(member.place);
            subsystem.columns.at(member.place).lower = member.lower ? held.lower : -kNone;
            subsystem.columns.at(member.place).upper = member.upper ? held.upper : kNone;
        }
        for (const PlainMember& member : rows)
        {
            const PlainRow& held = model.rows.at(member.place);
            subsystem.rows.push_back(PlainRow{
                .entries = held.entries,
                .lower = member.lower ? held.lower : -kNone,
                .upper = member.upper ? held.upper : kNone,
            });
        }
        return subsystem;
    }

    /// Whether the subsystem of `model` that `rows` and `columns` name is infeasible and irreducible: `multipliers`,
    /// one per row of `rows`, prove it infeasible, as `check_dual_ray` asks, or, where it has no row and no
    /// multiplier, the bounds of a variable cross; and each bound it keeps is needed, as
    /// `witnesses` show: one point per bound kept, in the order of the rows' lower and upper bounds and then the
    /// columns', each within the subsystem with that one bound dropped.
    ///
    /// @param model The model as the test wrote it.
    /// @param rows The rows of the subsystem.
    /// @param columns The columns whose bounds are part of it.
    /// @param multipliers The proof of its infeasibility, one multiplier per row of `rows`.
    /// @param witnesses One point per bound it keeps.
    /// @param tolerance How far a witness may break a bound or a row, and the tolerance of the proof.
    /// @return Success, or a failure that says which part fails.
    [[nodiscard]] inline ::testing::AssertionResult
    check_irreducible_infeasible(const PlainModel& model, const std::vector<PlainMember>& rows,
                                 const std::vector<PlainMember>& columns, const std::vector<double>& multipliers,
                                 const std::vector<std::vector<double>>& witnesses, const double tolerance)
    {
        const PlainModel subsystem = subsystem_of(model, rows, columns);
        if (rows.empty())
        {
            // A subsystem of no row is infeasible by the bounds of one variable alone, which cross.
            const bool crossing = std::ranges::any_of(subsystem.columns, [tolerance](const PlainColumn& column)
            {
                return column.lower > column.upper + tolerance;
            });
            if (!crossing || !multipliers.empty())
            {
                return ::testing::AssertionFailure()
                    << "a subsystem of no row is infeasible only by the crossing bounds of a variable";
            }
        }
        else if (const ::testing::AssertionResult proof = check_dual_ray(subsystem, multipliers, tolerance); !proof)
        {
            return ::testing::AssertionFailure() << "the subsystem is not proved infeasible: " << proof.message();
        }
        std::size_t witness = 0;
        for (std::size_t place = 0; place < rows.size() + columns.size(); ++place)
        {
            for (const bool lower_side : {true, false})
            {
                std::vector<PlainMember> relaxed_rows = rows;
                std::vector<PlainMember> relaxed_columns = columns;
                PlainMember& member = place < rows.size() ? relaxed_rows[place] : relaxed_columns[place - rows.size()];
                bool& kept = lower_side ? member.lower : member.upper;
                if (!kept)
                {
                    continue;
                }
                kept = false;
                if (witness >= witnesses.size())
                {
                    return ::testing::AssertionFailure() << "there are fewer witnesses than bounds kept";
                }
                const PlainModel relaxed = subsystem_of(model, relaxed_rows, relaxed_columns);
                if (const ::testing::AssertionResult within_relaxed =
                        check_within(relaxed, witnesses[witness], tolerance);
                    !within_relaxed)
                {
                    return ::testing::AssertionFailure()
                        << "witness " << witness << " does not show the " << (lower_side ? "lower" : "upper")
                        << " bound of " << (place < rows.size() ? "row " : "column ") << member.place
                        << " needed: " << within_relaxed.message();
                }
                ++witness;
            }
        }
        if (witness != witnesses.size())
        {
            return ::testing::AssertionFailure()
                << "there are " << witnesses.size() << " witnesses for " << witness << " bounds kept";
        }
        return ::testing::AssertionSuccess();
    }

    /// The best objective of `model` over every integer point that is feasible, by enumeration: every variable must
    /// be integer with finite bounds, and the points are at most 2^20.
    ///
    /// @param model A tiny mixed-integer model, every variable integer and bounded.
    /// @param tolerance How far a row may be broken.
    /// @return The best objective; absent where no integer point is feasible.
    [[nodiscard]] inline std::optional<double> best_by_enumeration(const PlainModel& model, const double tolerance)
    {
        constexpr std::size_t kMostPoints = std::size_t{1} << 20U;
        double points = 1.0;
        std::vector<double> values;
        for (const PlainColumn& column : model.columns)
        {
            CHECK(column.integer && std::isfinite(column.lower) && std::isfinite(column.upper))
                << "an enumerated model has only integer variables with finite bounds";
            points *= std::floor(column.upper) - std::ceil(column.lower) + 1.0;
            values.push_back(std::ceil(column.lower));
        }
        // A bound on the walk below, which visits each point once.
        CHECK(points <= static_cast<double>(kMostPoints))
            << "an enumerated model has at most " << kMostPoints << " points, not " << points;
        // Exact: a whole number of points, at most `kMostPoints`.
        const auto point_count = static_cast<std::size_t>(points);

        std::optional<double> best;
        for (std::size_t visited = 0; visited < point_count; ++visited)
        {
            bool feasible = true;
            for (const PlainRow& row : model.rows)
            {
                feasible = feasible && within(row_value(row, values), row.lower, row.upper, tolerance);
            }
            if (feasible)
            {
                const double objective = objective_value(model, values);
                if (!best.has_value() || (model.maximise ? objective > *best : objective < *best))
                {
                    best = objective;
                }
            }
            // The next point, as an odometer over the columns.
            for (std::size_t column = 0; column < values.size(); ++column)
            {
                if (values[column] + 1.0 <= std::floor(model.columns[column].upper))
                {
                    values[column] += 1.0;
                    break;
                }
                values[column] = std::ceil(model.columns[column].lower);
            }
        }
        return best;
    }
} // namespace hylix::testing

#endif // HYLIX_TESTING_CERTIFICATE_H_E835C0A9_EF8E_45BB_95C4_A5E0C7DF91E2
