// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The lazy nodes of an expression: `Scaled<E>`, `Shifted<E>` and `Addition<L, R>`; the concepts that tell each
/// from the others; and whether an expression holds only values, `holds_only_values`.
///
/// `x + 2 * y - z` is a small value on the stack whose type spells its shape: a tree of these three nodes over the
/// leaves. Nothing is computed when it is built; appending it to a sink walks the tree once and passes the scale
/// down. Subtraction is the addition of the right operand scaled by `-1`, and negation is a scaling by `-1`, so
/// there is no fourth node. Each node holds its operands as values, of the types `HeldAs` gives; the operators
/// choose them.
///
/// The file uses `linear_expression.h`, `term_sink.h`, `number.h` and the leaves of the library, and Abseil's
/// checks. The operators, and `LinExpr`'s appending, use it.

#ifndef HYLIX_EXPRESSION_NODES_H_75F43971_4AA6_44BD_88D7_7AB19823B77F
#define HYLIX_EXPRESSION_NODES_H_75F43971_4AA6_44BD_88D7_7AB19823B77F

#include <concepts>
#include <cstddef>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/term.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// An expression times a factor: it appends its operand scaled by the scale times its factor.
    ///
    /// `-e` and `2 * e` give one, and `L - R` holds its right operand as one with the factor `-1`. Copyable and
    /// movable where its operand is.
    ///
    /// @tparam E The type of the operand.
    /// @invariant The factor is finite.
    template<typename E>
        requires(LinearExpression<E>)
    class Scaled
    {
    public:
        /// The type of the operand.
        using Operand = E;

        /// The node of `factor` times `operand`.
        ///
        /// @param operand The operand, held as it is given.
        /// @param factor The factor.
        /// @pre `factor` is finite.
        constexpr Scaled(E operand, const double factor)
            : operand_(std::move(operand))
            , factor_(factor)
        {
            DCHECK(is_finite(factor)) << "called `Scaled::Scaled` with factor " << factor;
        }

        /// The operand.
        ///
        /// @return The operand the node holds.
        [[nodiscard]] constexpr const E& operand() const&
        {
            return operand_;
        }

        /// The operand, moved out of a node that is about to end.
        ///
        /// @return The operand the node holds, as an rvalue.
        [[nodiscard]] constexpr E&& operand() &&
        {
            return std::move(operand_);
        }

        /// The factor.
        ///
        /// @return The factor the node was made with, which is finite.
        [[nodiscard]] constexpr double factor() const
        {
            return factor_;
        }

        /// Appends `scale` times the node to `sink`: the operand, at the scale `scale * factor()`.
        ///
        /// @tparam Sink The sink the node is appended to.
        /// @param sink The sink the node is appended to.
        /// @param scale The factor the node is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            operand_.append_to(sink, scale * factor_);
        }

    private:
        /// The operand.
        E operand_;
        /// The factor, which is finite.
        double factor_;
    };

    /// An expression plus a constant: it appends its operand and then its constant, both scaled.
    ///
    /// `e + 3`, `3 + e` and `e - 3` give one. Copyable and movable where its operand is.
    ///
    /// @tparam E The type of the operand.
    /// @invariant The constant is finite.
    template<typename E>
        requires(LinearExpression<E>)
    class Shifted
    {
    public:
        /// The type of the operand.
        using Operand = E;

        /// The node of `operand` plus `constant`.
        ///
        /// @param operand The operand, held as it is given.
        /// @param constant The constant.
        /// @pre `constant` is finite.
        constexpr Shifted(E operand, const double constant)
            : operand_(std::move(operand))
            , constant_(constant)
        {
            DCHECK(is_finite(constant)) << "called `Shifted::Shifted` with constant " << constant;
        }

        /// The operand.
        ///
        /// @return The operand the node holds.
        [[nodiscard]] constexpr const E& operand() const&
        {
            return operand_;
        }

        /// The operand, moved out of a node that is about to end.
        ///
        /// @return The operand the node holds, as an rvalue.
        [[nodiscard]] constexpr E&& operand() &&
        {
            return std::move(operand_);
        }

        /// The constant.
        ///
        /// @return The constant the node was made with, which is finite.
        [[nodiscard]] constexpr double constant() const
        {
            return constant_;
        }

        /// Appends `scale` times the node to `sink`: the operand at the scale `scale`, and then the constant
        /// `scale * constant()`.
        ///
        /// @tparam Sink The sink the node is appended to.
        /// @param sink The sink the node is appended to.
        /// @param scale The factor the node is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            operand_.append_to(sink, scale);
            sink.add_constant(scale * constant_);
        }

    private:
        /// The operand.
        E operand_;
        /// The constant, which is finite.
        double constant_;
    };

    /// The sum of two expressions: it appends its left operand and then its right, both scaled.
    ///
    /// `l + r` gives one, and `l - r` gives one whose right operand is `r` scaled by `-1`. Copyable and movable
    /// where its operands are.
    ///
    /// @tparam L The type of the left operand.
    /// @tparam R The type of the right operand.
    template<typename L, typename R>
        requires(LinearExpression<L> && LinearExpression<R>)
    class Addition
    {
    public:
        /// The type of the left operand.
        using Left = L;
        /// The type of the right operand.
        using Right = R;

        /// The node of `left` plus `right`.
        ///
        /// @param left The left operand, held as it is given.
        /// @param right The right operand, held as it is given.
        constexpr Addition(L left, R right)
            : left_(std::move(left))
            , right_(std::move(right))
        {
        }

        /// The left operand.
        ///
        /// @return The left operand the node holds.
        [[nodiscard]] constexpr const L& left() const
        {
            return left_;
        }

        /// The right operand.
        ///
        /// @return The right operand the node holds.
        [[nodiscard]] constexpr const R& right() const
        {
            return right_;
        }

        /// Appends `scale` times the node to `sink`: the left operand and then the right, both at the scale
        /// `scale`.
        ///
        /// @tparam Sink The sink the node is appended to.
        /// @param sink The sink the node is appended to.
        /// @param scale The factor the node is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            left_.append_to(sink, scale);
            right_.append_to(sink, scale);
        }

    private:
        /// The left operand.
        L left_;
        /// The right operand.
        R right_;
    };

    /// A `Scaled` node, of any value category: what the operators fold a further factor into.
    ///
    /// @tparam T The type of the argument, a reference or not.
    template<typename T>
    concept ScaledNode = requires { typename std::remove_cvref_t<T>::Operand; } &&
        std::same_as<std::remove_cvref_t<T>, Scaled<typename std::remove_cvref_t<T>::Operand>>;

    /// A `Shifted` node, of any value category: what the operators fold a further constant into.
    ///
    /// @tparam T The type of the argument, a reference or not.
    template<typename T>
    concept ShiftedNode = requires { typename std::remove_cvref_t<T>::Operand; } &&
        std::same_as<std::remove_cvref_t<T>, Shifted<typename std::remove_cvref_t<T>::Operand>>;

    /// An `Addition` node, of any value category.
    ///
    /// @tparam T The type of the argument, a reference or not.
    template<typename T>
    concept AdditionNode =
        requires {
            typename std::remove_cvref_t<T>::Left;
            typename std::remove_cvref_t<T>::Right;
        } &&
        std::same_as<std::remove_cvref_t<T>,
                     Addition<typename std::remove_cvref_t<T>::Left, typename std::remove_cvref_t<T>::Right>>;

    /// Whether an expression of type `E` holds only values: it is a leaf, or a node all of whose operands hold only
    /// values.
    ///
    /// Such an expression reads nothing while it appends, so it may be appended straight onto a `LinExpr` it was
    /// made from. Anything else may read: a view of a `LinExpr`, a `LinExpr`, a lazy sum over a range, a node that
    /// holds one, and every type the library does not know.
    ///
    /// @tparam E The type of the expression.
    /// @return `true` where it holds only values.
    template<typename E>
        requires(LinearExpression<E>)
    [[nodiscard]] consteval bool holds_only_values()
    {
        if constexpr (std::same_as<E, Variable> || std::same_as<E, BinaryVariable> || std::same_as<E, Literal> ||
                      std::same_as<E, Term>)
        {
            return true;
        }
        else if constexpr (ScaledNode<E> || ShiftedNode<E>)
        {
            return holds_only_values<typename E::Operand>();
        }
        else if constexpr (AdditionNode<E>)
        {
            return holds_only_values<typename E::Left>() && holds_only_values<typename E::Right>();
        }
        else
        {
            return false;
        }
    }

    // A node over leaves is a few words, held and passed by value.
    static_assert(std::is_trivially_copyable_v<Scaled<Variable>> &&
                  sizeof(Scaled<Variable>) == 2 * sizeof(std::size_t));
    static_assert(std::is_trivially_copyable_v<Shifted<Term>> && sizeof(Shifted<Term>) == 3 * sizeof(double));
    static_assert(std::is_trivially_copyable_v<Addition<Variable, Term>>);
    static_assert(LinearExpression<Addition<Scaled<Variable>, Shifted<Term>>>);
    static_assert(ScaledNode<Scaled<Term>&> && ShiftedNode<const Shifted<Term>&> && AdditionNode<Addition<Term, Term>>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_NODES_H_75F43971_4AA6_44BD_88D7_7AB19823B77F
