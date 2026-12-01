// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The value of an expression at a point: `evaluate`, and the concept of what it reads from, `Point`; and the first
/// variable of an expression a condition holds of, `first_variable_where`, which a point checks its expression with.
///
/// A point gives a value for each variable, `point[x]`. The value of an expression there is its constant plus every
/// coefficient times its variable's value, added in the order the expression appends: an evaluation is a sink of
/// one `double`, and allocates nothing. The solution, the assignment and the incumbent of a solve are points, and
/// their `value(expression)` is this function.
///
/// The file uses `variable.h`, `linear_expression.h` and `typed_index.h` of the library. The outcomes of a solve use
/// it.

#ifndef HYLIX_EXPRESSION_EVALUATION_H_BC33D98C_B885_466A_A2D0_5AD46ACEAAE4
#define HYLIX_EXPRESSION_EVALUATION_H_BC33D98C_B885_466A_A2D0_5AD46ACEAAE4

#include <concepts>
#include <memory>
#include <optional>
#include <type_traits>

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// What an evaluation reads from: `point[variable]`, on a `const` point, gives the value of a variable as a
    /// `double`, by value or by reference.
    ///
    /// The point speaks `Variable`, and its storage is its own. That the variable has a value in the point is the
    /// precondition of the point's own `operator[]`, checked there.
    ///
    /// @tparam P The type of the point.
    template<typename P>
    concept Point = requires(const P& point, Variable variable) {
        requires std::same_as<std::remove_cvref_t<decltype(point[variable])>, double>;
    };

    /// The first variable of `expression`, in the order it appends its terms, that `holds` holds of. `O(terms)`; it
    /// allocates nothing. What a point checks, in its own name, that it has a value for every variable of an
    /// expression with.
    ///
    /// @tparam E The type of the expression.
    /// @tparam Predicate The type of the condition.
    /// @param expression The expression.
    /// @param holds The condition on the id of a variable.
    /// @return The id of the first variable it holds of; absent where it holds of none.
    template<typename E, typename Predicate>
        requires(LinearExpression<E> && std::predicate<const Predicate&, VariableId>)
    [[nodiscard]] std::optional<VariableId> first_variable_where(const E& expression, const Predicate& holds)
    {
        /// A sink that keeps the first variable the condition holds of. It only reads through its pointer.
        ///
        /// @invariant It points to the condition `first_variable_where` was given, owned by its caller and never
        ///     null, which outlives the sink.
        class FirstWhere
        {
        public:
            explicit FirstWhere(const Predicate& holds)
                : holds_(std::addressof(holds))
            {
            }

            void add_term(const VariableId variable, [[maybe_unused]] const double coefficient)
            {
                if (!found_.has_value() && (*holds_)(variable))
                {
                    found_ = variable;
                }
            }

            void add_constant([[maybe_unused]] const double value)
            {
            }

            [[nodiscard]] std::optional<VariableId> found() const
            {
                return found_;
            }

        private:
            const Predicate* holds_;
            std::optional<VariableId> found_;
        };

        FirstWhere sink(holds);
        expression.append_to(sink, 1.0);
        return sink.found();
    }

    /// The value of `expression` at `point`: its constant plus every coefficient times its variable's value, added in
    /// the order the expression appends. `O(k)` for `k` terms; it allocates nothing.
    ///
    /// @tparam E The type of the expression.
    /// @tparam P The type of the point.
    /// @param expression The expression.
    /// @param point The point, which has a value for every variable of the expression.
    /// @return The value.
    template<typename E, typename P>
        requires(LinearExpression<E> && Point<P>)
    [[nodiscard]] double evaluate(const E& expression, const P& point)
    {
        /// A sink of one `double`: each coefficient times its variable's value, and each part of the constant, added
        /// in the order received. It only reads through its pointer, so it is copyable and movable.
        ///
        /// @invariant It points to the point `evaluate` was given, owned by its caller and never null, which
        ///     outlives the sink and is not changed while the sink is in use.
        class ValueSum
        {
        public:
            explicit ValueSum(const P& point)
                : point_(std::addressof(point))
            {
            }

            void add_term(const VariableId variable, const double coefficient)
            {
                const double value = (*point_)[Variable(variable)];
                value_ += coefficient * value;
            }

            void add_constant(const double value)
            {
                value_ += value;
            }

            [[nodiscard]] double value() const
            {
                return value_;
            }

        private:
            const P* point_;
            double value_ = 0.0;
        };

        ValueSum sum(point);
        expression.append_to(sum, 1.0);
        return sum.value();
    }
} // namespace hylix

#endif // HYLIX_EXPRESSION_EVALUATION_H_BC33D98C_B885_466A_A2D0_5AD46ACEAAE4
