// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The point a run found, as a view: `Solution`, the primal point, and `DualSolution`, the dual one.
///
/// A solution is reached only from an outcome that has one. It views the arrays HiGHS holds after the run and the
/// model's positions as they stood then, so that every read is inline: `solution[x]` is two loads, each behind its
/// check, and no call crosses into the compiled half per value. A sequence of values is a `std::views::transform` of
/// the caller's range of variables or constraints, lazy and random-access where the range is.
///
/// The file uses `run_positions.h`, `assignment.h`, `evaluation.h`, `linear_expression.h`, `variable.h`, `literal.h`,
/// `typed_index.h` and `attributes.h` of the library, and Abseil's checks. The outcomes use it.

#ifndef HYLIX_SOLVE_SOLUTION_H_AD62B383_7579_45B8_B525_B90C090A06BA
#define HYLIX_SOLVE_SOLUTION_H_AD62B383_7579_45B8_B525_B90C090A06BA

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "hylix/expression/evaluation.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/run_positions.h"

namespace hylix
{
    class Model;

    /// A range of variables a solution gives a value per element of: a viewable range whose elements convert to a
    /// `Variable`, as an array or a map of variables, or the variables of a model.
    ///
    /// @tparam R The type of the range, as it is passed.
    template<typename R>
    concept VariableRange =
        std::ranges::viewable_range<R> && std::convertible_to<std::ranges::range_reference_t<R>, Variable>;

    /// A range of constraints a solution gives a value per element of: a viewable range whose elements convert to a
    /// `ConstraintId`.
    ///
    /// @tparam R The type of the range, as it is passed.
    template<typename R>
    concept ConstraintRange =
        std::ranges::viewable_range<R> && std::convertible_to<std::ranges::range_reference_t<R>, ConstraintId>;

    /// The primal point a run found: a value per variable, an activity per constraint, and the objective. It is a
    /// `Point`, which `evaluate` reads.
    ///
    /// It is a view of the model's state as the run left it, valid until the model is next edited, an element
    /// removed among the edits, whose point HiGHS drops; solved; given a start or rid of one (`set_start`,
    /// `discard_start`); asked for a subsystem that HiGHS solves to find (`compute_iis`, whose doc says when); moved
    /// or ended. `to_assignment` keeps the point past that.
    /// Copyable, a few words.
    ///
    /// @invariant It views HiGHS's values of the columns and of the rows and the bounds of the rows, owned by the
    ///     model's `Highs`, and the model's positions by id; the model must not be edited, solved, given a start or
    ///     rid of one, asked for a subsystem HiGHS solves to find, moved or ended while it is read.
    class Solution
    {
    public:
        /// The value of `variable` at the point. Two loads.
        ///
        /// @param variable The variable.
        /// @return Its value.
        /// @pre `variable` was one of the model's, and not removed, when it was solved.
        [[nodiscard]] double operator[](const Variable variable) const
        {
            DCHECK(positions_.is_live(variable.id()))
                << "called `Solution::operator[]` with " << variable << ", " << positions_.why_not_live(variable.id());
            const std::size_t column = positions_.position_of(variable.id()).value();
            DCHECK(column < values_.size()) << "the column " << column << " of " << variable
                                            << " should lie within the " << values_.size() << " values of the point";

            return values_[column];
        }

        /// Whether `literal` is true at the point: the value of its variable lies above one half, or, for a negated
        /// literal, does not. A binary read as a `bool`, so that no program writes its own comparison with one half;
        /// `operator[]` still gives the value. Two loads.
        ///
        /// @param literal The literal: a `BinaryVariable` or a negated one.
        /// @return Whether it is true.
        /// @pre The variable of `literal` was one of the model's, and not removed, when the point was made.
        [[nodiscard]] bool is_true(const Literal literal) const
        {
            DCHECK(positions_.is_live(literal.variable())) << "called `Solution::is_true` with " << literal.variable()
                                                           << ", " << positions_.why_not_live(literal.variable());
            const std::size_t column = positions_.position_of(literal.variable()).value();
            DCHECK(column < values_.size()) << "the column " << column << " of " << literal.variable()
                                            << " should lie within the " << values_.size() << " values of the point";

            return (values_[column] > 0.5) != literal.is_negated();
        }

        /// The value of `expression` at the point, its constant included: the sum of its terms in the order it
        /// appends them. `O(terms)`, with no allocation.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return Its value.
        /// @pre Every variable of the expression was one of the model's, and not removed, when it was solved.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] double value(const E& expression) const
        {
            DCHECK(!first_dead_variable(expression).has_value())
                << "called `Solution::value` with an expression of "
                << first_dead_variable(expression).value_or(VariableId{}) << ", "
                << positions_.why_not_live(first_dead_variable(expression).value_or(VariableId{}));

            return evaluate(expression, *this);
        }

        /// The value of each variable of `variables`, in its order: a lazy view, random-access where the range is.
        ///
        /// @tparam R The type of the range.
        /// @param variables The variables, each one of the model's when it was solved.
        /// @return A view of the values, valid while the range and the solution's model state are.
        template<typename R>
            requires(VariableRange<R>)
        [[nodiscard]] auto values(R&& variables HYLIX_LIFETIME_BOUND) const
        {
            return std::views::transform(std::forward<R>(variables), [solution = *this](const Variable variable)
            {
                return solution[variable];
            });
        }

        /// The activity of `constraint`: the value of its row as HiGHS holds it, the expression less its constant,
        /// which the model moved into the bounds.
        ///
        /// @param constraint The constraint.
        /// @return The value of its row at the point.
        /// @pre `constraint` was one of the model's, and not removed, when it was solved.
        [[nodiscard]] double activity(const ConstraintId constraint) const
        {
            DCHECK(positions_.is_live(constraint))
                << "called `Solution::activity` with " << constraint << ", " << positions_.why_not_live(constraint);
            const std::size_t row = positions_.position_of(constraint).value();
            DCHECK(row < activities_.size()) << "the row " << row << " of " << constraint << " should lie within the "
                                             << activities_.size() << " activities of the point";

            return activities_[row];
        }

        /// The slack of `constraint`: the distance of its activity to the nearer of its bounds, negative where the
        /// activity lies outside them; infinite for a row with no bound.
        ///
        /// @param constraint The constraint.
        /// @return The lesser of the activity less the lower bound and the upper bound less the activity.
        /// @pre `constraint` was one of the model's, and not removed, when it was solved.
        [[nodiscard]] double slack(const ConstraintId constraint) const
        {
            DCHECK(positions_.is_live(constraint))
                << "called `Solution::slack` with " << constraint << ", " << positions_.why_not_live(constraint);
            const std::size_t row = positions_.position_of(constraint).value();
            DCHECK(row < activities_.size() && row < row_lower_.size() && row < row_upper_.size())
                << "the row " << row << " of " << constraint << " should lie within the " << activities_.size()
                << " activities and the " << row_lower_.size() << " bounds of the point";

            const double activity = activities_[row];
            return std::min(activity - row_lower_[row], row_upper_[row] - activity);
        }

        /// The value of the objective at the point, its constant included.
        ///
        /// @return The objective.
        [[nodiscard]] double objective() const
        {
            return objective_;
        }

        /// The point as an assignment the caller owns, which outlives the solution: a value for each id the model had
        /// given when it was solved, the value at the point for each variable live then, and 0 for each removed
        /// before. What a point is kept as past the next edit or solve, and handed to `Model::set_start`. `O(ids)`;
        /// it allocates the assignment.
        ///
        /// @return The assignment.
        [[nodiscard]] Assignment to_assignment() const
        {
            std::vector<double> values(positions_.given_variable_count(), 0.0);
            for (std::size_t id = 0; id < values.size(); ++id)
            {
                const VariableId variable{id};
                DCHECK(id < values.size())
                    << "the id " << id << " should lie within the " << values.size() << " values of the assignment";
                if (positions_.is_live(variable))
                {
                    values[id] = (*this)[Variable(variable)];
                }
            }
            return Assignment(std::move(values));
        }

    private:
        // The model's compiled half makes a solution of the state a run left.
        friend class Model;

        /// What a solution views. Plain data.
        struct Parts
        {
            /// Where each variable and constraint stood.
            RunPositions positions;
            /// The value of each column.
            std::span<const double> values;
            /// The activity of each row.
            std::span<const double> activities;
            /// The lower bound of each row.
            std::span<const double> row_lower;
            /// The upper bound of each row.
            std::span<const double> row_upper;
            /// The objective.
            double objective;
        };

        /// The solution of `parts`.
        ///
        /// @param parts What it views.
        explicit Solution(const Parts& parts)
            : positions_(parts.positions)
            , values_(parts.values)
            , activities_(parts.activities)
            , row_lower_(parts.row_lower)
            , row_upper_(parts.row_upper)
            , objective_(parts.objective)
        {
        }

        /// The first variable of `expression` that was not live when the model was solved.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return The id; absent where each was live.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] std::optional<VariableId> first_dead_variable(const E& expression) const
        {
            return first_variable_where(expression, [this](const VariableId variable)
            {
                return !positions_.is_live(variable);
            });
        }

        /// Where each variable and constraint stood at the run.
        RunPositions positions_;
        /// The value of each column, HiGHS's.
        std::span<const double> values_;
        /// The activity of each row, HiGHS's.
        std::span<const double> activities_;
        /// The lower bound of each row, HiGHS's.
        std::span<const double> row_lower_;
        /// The upper bound of each row, HiGHS's.
        std::span<const double> row_upper_;
        /// The objective, its constant included.
        double objective_;
    };

    /// The dual point a run found for a continuous model: a dual per constraint and a reduced cost per variable.
    ///
    /// The signs are HiGHS's: the reduced cost of a variable is its cost less the duals times its column,
    /// `d = c - A^T y`, in the objective's own sense. So for a minimised model a tight row held by its lower bound
    /// has a dual that is not negative and one held by its upper bound one that is not positive, and a variable at its
    /// lower bound has a reduced cost that is not negative; for a maximised model every sign is turned. Minimising
    /// `2x + 3y` within `x + y >= 4` and `x - y <= 2` gives the duals `2.5` and `-0.5`; maximising `-2x - 3y` within
    /// the same rows gives `-2.5` and `0.5`.
    ///
    /// It is a view of the model's state as the run left it, and ends where a `Solution` does: at the next edit, a
    /// removal among them, solve, start set or discarded, subsystem HiGHS solves to find, move or end of the model.
    /// Copyable, a few words.
    ///
    /// @invariant It views HiGHS's duals of the rows and reduced costs of the columns, owned by the model's `Highs`,
    ///     and the model's positions by id; the model must not be edited, solved, given a start or rid of one, asked
    ///     for a subsystem HiGHS solves to find, moved or ended while it is read.
    class DualSolution
    {
    public:
        /// The dual of `constraint`: `duals[constraint]`, as `solution[variable]` is the value of a variable. The
        /// reduced cost of a variable keeps its name, `reduced_cost`, so that the two are not taken for each other.
        ///
        /// @param constraint The constraint.
        /// @return Its dual, in HiGHS's sign.
        /// @pre `constraint` was one of the model's, and not removed, when it was solved.
        [[nodiscard]] double operator[](const ConstraintId constraint) const
        {
            DCHECK(positions_.is_live(constraint)) << "called `DualSolution::operator[]` with " << constraint << ", "
                                                   << positions_.why_not_live(constraint);
            const std::size_t row = positions_.position_of(constraint).value();
            DCHECK(row < duals_.size()) << "the row " << row << " of " << constraint << " should lie within the "
                                        << duals_.size() << " duals of the point";

            return duals_[row];
        }

        /// The reduced cost of `variable`.
        ///
        /// @param variable The variable.
        /// @return Its reduced cost, in HiGHS's sign.
        /// @pre `variable` was one of the model's, and not removed, when it was solved.
        [[nodiscard]] double reduced_cost(const Variable variable) const
        {
            DCHECK(positions_.is_live(variable.id())) << "called `DualSolution::reduced_cost` with " << variable << ", "
                                                      << positions_.why_not_live(variable.id());
            const std::size_t column = positions_.position_of(variable.id()).value();
            DCHECK(column < reduced_costs_.size())
                << "the column " << column << " of " << variable << " should lie within the " << reduced_costs_.size()
                << " reduced costs of the point";

            return reduced_costs_[column];
        }

        /// The dual of each constraint of `constraints`, in its order: a lazy view, random-access where the range
        /// is.
        ///
        /// @tparam R The type of the range.
        /// @param constraints The constraints, each one of the model's when it was solved.
        /// @return A view of the duals, valid while the range and the solution's model state are.
        template<typename R>
            requires(ConstraintRange<R>)
        [[nodiscard]] auto duals(R&& constraints HYLIX_LIFETIME_BOUND) const
        {
            return std::views::transform(std::forward<R>(constraints), [solution = *this](const ConstraintId row)
            {
                return solution[row];
            });
        }

        /// The reduced cost of each variable of `variables`, in its order: a lazy view, random-access where the
        /// range is.
        ///
        /// @tparam R The type of the range.
        /// @param variables The variables, each one of the model's when it was solved.
        /// @return A view of the reduced costs, valid while the range and the solution's model state are.
        template<typename R>
            requires(VariableRange<R>)
        [[nodiscard]] auto reduced_costs(R&& variables HYLIX_LIFETIME_BOUND) const
        {
            return std::views::transform(std::forward<R>(variables), [solution = *this](const Variable variable)
            {
                return solution.reduced_cost(variable);
            });
        }

    private:
        // The model's compiled half makes a dual solution of the state a run left.
        friend class Model;

        /// The dual solution viewing `duals` and `reduced_costs` through `positions`.
        ///
        /// @param positions Where each variable and constraint stood.
        /// @param duals The dual of each row.
        /// @param reduced_costs The reduced cost of each column.
        DualSolution(const RunPositions positions, const std::span<const double> duals,
                     const std::span<const double> reduced_costs)
            : positions_(positions)
            , duals_(duals)
            , reduced_costs_(reduced_costs)
        {
        }

        /// Where each variable and constraint stood at the run.
        RunPositions positions_;
        /// The dual of each row, HiGHS's.
        std::span<const double> duals_;
        /// The reduced cost of each column, HiGHS's.
        std::span<const double> reduced_costs_;
    };

    static_assert(Point<Solution>);
    static_assert(std::is_trivially_copyable_v<Solution> && std::is_trivially_copyable_v<DualSolution>);
} // namespace hylix

#endif // HYLIX_SOLVE_SOLUTION_H_AD62B383_7579_45B8_B525_B90C090A06BA
