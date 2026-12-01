// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A better point a tree search found, as a view: `Incumbent`, and the handler a model hands each one to,
/// `IncumbentHandler`.
///
/// An incumbent is an event of a run: the model's handler is called with one each time the tree search of a
/// mixed-integer run finds a point better than any before, on the thread that called `solve`. It views the point as
/// HiGHS tells it and the model's positions as they stand during the run, so that every read is inline:
/// `incumbent[x]` is two loads, each behind its check. It holds until the handler returns; `to_assignment` keeps the
/// point past that. It is handed a view and never the model.
///
/// The file uses `run_positions.h`, `statistics.h`, `solution.h`, `assignment.h`, `evaluation.h`,
/// `linear_expression.h`, `variable.h`, `literal.h`, `typed_index.h` and `attributes.h` of the library, and Abseil's
/// checks and `AnyInvocable`. The model uses it; `hylix.h` names it.

#ifndef HYLIX_SOLVE_INCUMBENT_H_A2FFE3C5_D57B_4741_B157_14A0DA7ECFA8
#define HYLIX_SOLVE_INCUMBENT_H_A2FFE3C5_D57B_4741_B157_14A0DA7ECFA8

#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/functional/any_invocable.h"
#include "absl/log/check.h"

#include "hylix/expression/evaluation.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/run_positions.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/statistics.h"

namespace hylix
{
    class Backend;

    /// A point the tree search of a mixed-integer run found that is better than any before it: a value per variable
    /// of the model as it was given, presolve or not, its objective, and how far the search had come. It is a
    /// `Point`, which `evaluate` reads.
    ///
    /// It is a view, valid for the length of the call of the handler it is handed to. Copyable, a few words.
    ///
    /// @invariant It views the point HiGHS tells the handler, or the library's unscaled copy of it, and the model's
    ///     positions by id, owned by HiGHS and by the model's backend, which do not change for the length of the
    ///     handler's call.
    class Incumbent
    {
    public:
        /// The value of `variable` at the point. Two loads.
        ///
        /// @param variable The variable.
        /// @return Its value.
        /// @pre `variable` is one of the model's, and not removed.
        [[nodiscard]] double operator[](const Variable variable) const
        {
            DCHECK(positions_.is_live(variable.id()))
                << "called `Incumbent::operator[]` with " << variable << ", " << positions_.why_not_live(variable.id());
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
            DCHECK(positions_.is_live(literal.variable())) << "called `Incumbent::is_true` with " << literal.variable()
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
        /// @pre Every variable of the expression is one of the model's, and not removed.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] double value(const E& expression) const
        {
            DCHECK(!first_dead_variable(expression).has_value())
                << "called `Incumbent::value` with an expression of "
                << first_dead_variable(expression).value_or(VariableId{}) << ", "
                << positions_.why_not_live(first_dead_variable(expression).value_or(VariableId{}));

            return evaluate(expression, *this);
        }

        /// The value of each variable of `variables`, in its order: a lazy view, random-access where the range is.
        ///
        /// @tparam R The type of the range.
        /// @param variables The variables, each one of the model's.
        /// @return A view of the values, valid while the range is and the handler's call lasts.
        template<typename R>
            requires(VariableRange<R>)
        [[nodiscard]] auto values(R&& variables HYLIX_LIFETIME_BOUND) const
        {
            return std::views::transform(std::forward<R>(variables), [incumbent = *this](const Variable variable)
            {
                return incumbent[variable];
            });
        }

        /// The value of the objective at the point, its constant included.
        ///
        /// @return The objective.
        [[nodiscard]] double objective() const
        {
            return objective_;
        }

        /// How far the tree search had come when it found the point: the nodes it had explored, the bound it had
        /// proved and the relative gap between that bound and this point.
        ///
        /// @return The progress.
        [[nodiscard]] MipProgress progress() const
        {
            return progress_;
        }

        /// The point as an assignment the caller owns, which outlives the handler's call: a value for each id the
        /// model has given, the value at the point for each live variable and 0 for each removed one. What a handler
        /// keeps a point as. `O(ids)`; it allocates the assignment.
        ///
        /// @return The assignment.
        [[nodiscard]] Assignment to_assignment() const
        {
            std::vector<double> values(positions_.given_variable_count(), 0.0);
            for (std::size_t id = 0; id < values.size(); ++id)
            {
                const VariableId variable{id};
                if (positions_.is_live(variable))
                {
                    values[id] = (*this)[Variable(variable)];
                }
            }
            return Assignment(std::move(values));
        }

    private:
        // The backend makes an incumbent of what HiGHS tells its callback.
        friend class Backend;

        /// What an incumbent views. Plain data.
        struct Parts
        {
            /// Where each variable stood.
            RunPositions positions;
            /// The value of each column.
            std::span<const double> values;
            /// The objective.
            double objective;
            /// How far the search had come.
            MipProgress progress;
        };

        /// The incumbent of `parts`.
        ///
        /// @param parts What it views.
        explicit Incumbent(const Parts& parts)
            : positions_(parts.positions)
            , values_(parts.values)
            , objective_(parts.objective)
            , progress_(parts.progress)
        {
        }

        /// The first variable of `expression` that is not live.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return The id; absent where each is live.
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
        /// The value of each column.
        std::span<const double> values_;
        /// The objective, its constant included.
        double objective_;
        /// How far the search had come.
        MipProgress progress_;
    };

    /// The handler of a model's incumbents: called with each point the tree search of a mixed-integer run finds that
    /// is better than any before it, on the thread that called `solve`, one call at a time. It is kept by the model
    /// until replaced or cleared. It is handed a view and never the model; to stop the run it asks a
    /// `std::stop_source` whose token the solve was given.
    using IncumbentHandler = absl::AnyInvocable<void(const Incumbent&)>;

    static_assert(Point<Incumbent>);
    static_assert(std::is_trivially_copyable_v<Incumbent>);
} // namespace hylix

#endif // HYLIX_SOLVE_INCUMBENT_H_A2FFE3C5_D57B_4741_B157_14A0DA7ECFA8
