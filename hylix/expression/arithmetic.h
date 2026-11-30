// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The operators of linear expressions: `+`, `-`, `*` and `/`.
///
/// Every operator is a free function template of `hylix`, found by argument-dependent lookup, and takes at least
/// one expression: `x + 2 * y - z` builds a small tree of nodes on the stack and computes nothing. An operand is
/// taken by forwarding reference and held as `HeldAs` says: a leaf or a node is copied, a `LinExpr` rvalue is moved
/// in, and a `LinExpr` lvalue is viewed. Where a smaller type says the same the operator gives it: a number times a
/// variable or a term is a `Term`, as is its negation; a number times a scaled node is a scaled node; a number added
/// to a shifted node is a shifted node; and a `LinExpr` rvalue on the left of `+` or `-` with another expression,
/// or of `*` with a number, is reused.
///
/// An overload that takes a `LinExpr` lvalue lends a view of it, and marks that parameter `HYLIX_LIFETIME_BOUND`.
/// It is an overload of its own, which an rvalue never binds, so the mark never warns where nothing borrows. It sees
/// one step: Clang warns where the node this operator gives outlives the `LinExpr`, as in `return local + x;`, and
/// not where a further operator takes that node as a value, as in `return 2 * local + x;` or
/// `return (local + 1) * 3;`. Those dangle silently; AddressSanitizer in a build with assertions is what finds them.
///
/// No operator takes two expressions to a product or a quotient, so `x * y` does not compile, and none takes a
/// `bool`, a character or a `long double`, which `Scalar` refuses. Every number that enters is converted by
/// `to_double` and is finite by the precondition of the operator it enters.
///
/// The file uses the leaves, `nodes.h`, `operands.h`, `lin_expr.h`, `linear_expression.h`, `number.h` and
/// `attributes.h` of the library, and Abseil's checks. The constraints, `sum`, `dot` and every caller who writes an
/// expression use it.

#ifndef HYLIX_EXPRESSION_ARITHMETIC_H_382BF5CC_6369_4B16_8C82_41DAFBAFA8C0
#define HYLIX_EXPRESSION_ARITHMETIC_H_382BF5CC_6369_4B16_8C82_41DAFBAFA8C0

#include <concepts>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"

#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/operands.h"
#include "hylix/expression/term.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// The expression itself: `+e`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @param expression The expression.
    /// @return The expression as a node holds it: a copy, or the moved `LinExpr`.
    template<typename E>
        requires(HeldOperand<E>)
    [[nodiscard]] constexpr HeldAs<E> operator+(E&& expression)
    {
        return HeldAs<E>(std::forward<E>(expression));
    }

    /// A `LinExpr` lvalue itself: `+e`, a view of it.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param expression The `LinExpr`, which must outlive the view.
    /// @return The view of `expression`.
    template<typename E>
        requires(LinExprLvalue<E>)
    [[nodiscard]] LinExprView operator+(E&& expression HYLIX_LIFETIME_BOUND)
    {
        return LinExprView(expression);
    }

    /// The negation of an expression: `-e`, the expression scaled by `-1`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @param expression The expression.
    /// @return The node of `-1` times the expression.
    template<typename E>
        requires(UnfoldedFactor<E>)
    [[nodiscard]] constexpr Scaled<HeldAs<E>> operator-(E&& expression)
    {
        return Scaled<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), -1.0);
    }

    /// The negation of a variable: `-x`, the term of coefficient `-1`.
    ///
    /// @tparam V The type of the variable, binary or not.
    /// @param variable The variable.
    /// @return The term of the variable and the coefficient `-1`.
    template<typename V>
        requires(VariableOperand<V>)
    [[nodiscard]] constexpr Term operator-(const V& variable)
    {
        return Term(variable.id(), -1.0);
    }

    /// The negation of a term: the term of the same variable and the negated coefficient.
    ///
    /// @tparam T The type of the term.
    /// @param term The term.
    /// @return The term of coefficient `-term.coefficient()`.
    template<typename T>
        requires(TermOperand<T>)
    [[nodiscard]] constexpr Term operator-(const T& term)
    {
        return Term(term.variable(), -term.coefficient());
    }

    /// The negation of a scaled node: the scaled node of the same operand and the negated factor.
    ///
    /// @tparam E The deduced type of the scaled node.
    /// @param scaled The scaled node.
    /// @return The scaled node of factor `-scaled.factor()`.
    template<typename E>
        requires(FoldedFactor<E>)
    [[nodiscard]] constexpr std::remove_cvref_t<E> operator-(E&& scaled)
    {
        const double factor = -scaled.factor();
        return std::remove_cvref_t<E>(std::forward<E>(scaled).operand(), factor);
    }

    /// The negation of a `LinExpr` lvalue: `-e`, a view of it scaled by `-1`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @return The node of `-1` times the view of `expression`.
    template<typename E>
        requires(LinExprLvalue<E>)
    [[nodiscard]] Scaled<LinExprView> operator-(E&& expression HYLIX_LIFETIME_BOUND)
    {
        return Scaled<LinExprView>(LinExprView(expression), -1.0);
    }

    /// The sum of two expressions: `l + r`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type of the right expression.
    /// @param left The left expression.
    /// @param right The right expression.
    /// @return The node that appends `left` and then `right`.
    template<typename L, typename R>
        requires(HeldOperand<L> && !LinExprRvalue<L> && HeldOperand<R>)
    [[nodiscard]] constexpr Addition<HeldAs<L>, HeldAs<R>> operator+(L&& left, R&& right)
    {
        return Addition<HeldAs<L>, HeldAs<R>>(HeldAs<L>(std::forward<L>(left)), HeldAs<R>(std::forward<R>(right)));
    }

    /// The sum of a `LinExpr` lvalue and an expression: `e + r`, which views `e`.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type of the right expression.
    /// @param left The `LinExpr`, which must outlive the node.
    /// @param right The right expression.
    /// @return The node that appends the view of `left` and then `right`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && HeldOperand<R>)
    [[nodiscard]] Addition<LinExprView, HeldAs<R>> operator+(L&& left HYLIX_LIFETIME_BOUND, R&& right)
    {
        return Addition<LinExprView, HeldAs<R>>(LinExprView(left), HeldAs<R>(std::forward<R>(right)));
    }

    /// The sum of an expression and a `LinExpr` lvalue: `l + e`, which views `e`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left expression.
    /// @param right The `LinExpr`, which must outlive the node.
    /// @return The node that appends `left` and then the view of `right`.
    template<typename L, typename R>
        requires(HeldOperand<L> && !LinExprRvalue<L> && LinExprLvalue<R>)
    [[nodiscard]] Addition<HeldAs<L>, LinExprView> operator+(L&& left, R&& right HYLIX_LIFETIME_BOUND)
    {
        return Addition<HeldAs<L>, LinExprView>(HeldAs<L>(std::forward<L>(left)), LinExprView(right));
    }

    /// The sum of two `LinExpr` lvalues: `d + e`, which views both.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left `LinExpr`, which must outlive the node.
    /// @param right The right `LinExpr`, which must outlive the node.
    /// @return The node that appends the view of `left` and then the view of `right`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && LinExprLvalue<R>)
    [[nodiscard]] Addition<LinExprView, LinExprView> operator+(L&& left HYLIX_LIFETIME_BOUND,
                                                               R&& right HYLIX_LIFETIME_BOUND)
    {
        return Addition<LinExprView, LinExprView>(LinExprView(left), LinExprView(right));
    }

    /// The sum of a `LinExpr` rvalue and an expression, in the buffer of the `LinExpr`: `e + r` appends `r` to `e`.
    ///
    /// It appends as `LinExpr::operator+=` does, at its cost and with its precondition.
    ///
    /// @tparam R The deduced type of the right expression.
    /// @param left The `LinExpr`, whose buffer is reused.
    /// @param right The right expression.
    /// @return `left`, with `right` appended.
    template<typename R>
        requires(ExpressionOperand<R>)
    [[nodiscard]] LinExpr operator+(LinExpr&& left, R&& right)
    {
        left += right;
        return std::move(left);
    }

    /// The difference of two expressions: `l - r`, the sum of `l` and `r` scaled by `-1`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type of the right expression.
    /// @param left The left expression.
    /// @param right The right expression.
    /// @return The node that appends `left` and then `-1` times `right`.
    template<typename L, typename R>
        requires(HeldOperand<L> && !LinExprRvalue<L> && HeldOperand<R>)
    [[nodiscard]] constexpr Addition<HeldAs<L>, Scaled<HeldAs<R>>> operator-(L&& left, R&& right)
    {
        return Addition<HeldAs<L>, Scaled<HeldAs<R>>>(HeldAs<L>(std::forward<L>(left)),
                                                      Scaled<HeldAs<R>>(HeldAs<R>(std::forward<R>(right)), -1.0));
    }

    /// The difference of a `LinExpr` lvalue and an expression: `e - r`, which views `e`.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type of the right expression.
    /// @param left The `LinExpr`, which must outlive the node.
    /// @param right The right expression.
    /// @return The node that appends the view of `left` and then `-1` times `right`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && HeldOperand<R>)
    [[nodiscard]] Addition<LinExprView, Scaled<HeldAs<R>>> operator-(L&& left HYLIX_LIFETIME_BOUND, R&& right)
    {
        return Addition<LinExprView, Scaled<HeldAs<R>>>(LinExprView(left),
                                                        Scaled<HeldAs<R>>(HeldAs<R>(std::forward<R>(right)), -1.0));
    }

    /// The difference of an expression and a `LinExpr` lvalue: `l - e`, which views `e`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left expression.
    /// @param right The `LinExpr`, which must outlive the node.
    /// @return The node that appends `left` and then `-1` times the view of `right`.
    template<typename L, typename R>
        requires(HeldOperand<L> && !LinExprRvalue<L> && LinExprLvalue<R>)
    [[nodiscard]] Addition<HeldAs<L>, Scaled<LinExprView>> operator-(L&& left, R&& right HYLIX_LIFETIME_BOUND)
    {
        return Addition<HeldAs<L>, Scaled<LinExprView>>(HeldAs<L>(std::forward<L>(left)),
                                                        Scaled<LinExprView>(LinExprView(right), -1.0));
    }

    /// The difference of two `LinExpr` lvalues: `d - e`, which views both.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left `LinExpr`, which must outlive the node.
    /// @param right The right `LinExpr`, which must outlive the node.
    /// @return The node that appends the view of `left` and then `-1` times the view of `right`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && LinExprLvalue<R>)
    [[nodiscard]] Addition<LinExprView, Scaled<LinExprView>> operator-(L&& left HYLIX_LIFETIME_BOUND,
                                                                       R&& right HYLIX_LIFETIME_BOUND)
    {
        return Addition<LinExprView, Scaled<LinExprView>>(LinExprView(left),
                                                          Scaled<LinExprView>(LinExprView(right), -1.0));
    }

    /// The difference of a `LinExpr` rvalue and an expression, in the buffer of the `LinExpr`: `e - r` appends `-r`
    /// to `e`.
    ///
    /// It appends as `LinExpr::operator-=` does, at its cost and with its precondition.
    ///
    /// @tparam R The deduced type of the right expression.
    /// @param left The `LinExpr`, whose buffer is reused.
    /// @param right The right expression.
    /// @return `left`, with `-right` appended.
    template<typename R>
        requires(ExpressionOperand<R>)
    [[nodiscard]] LinExpr operator-(LinExpr&& left, R&& right)
    {
        left -= right;
        return std::move(left);
    }

    /// An expression plus a number: `e + 3`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @tparam S The type of the number.
    /// @param expression The expression.
    /// @param constant The number.
    /// @return The node of the expression shifted by the number.
    /// @pre `constant` is finite.
    template<typename E, typename S>
        requires(UnfoldedShift<E> && Scalar<S>)
    [[nodiscard]] constexpr Shifted<HeldAs<E>> operator+(E&& expression, const S constant)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator+` with constant " << shift;

        return Shifted<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), shift);
    }

    /// A `LinExpr` lvalue plus a number: `e + 3`, which views `e`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @param constant The number.
    /// @return The node of the view of `expression` shifted by the number.
    /// @pre `constant` is finite.
    template<typename E, typename S>
        requires(LinExprLvalue<E> && Scalar<S>)
    [[nodiscard]] Shifted<LinExprView> operator+(E&& expression HYLIX_LIFETIME_BOUND, const S constant)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator+` with constant " << shift;

        return Shifted<LinExprView>(LinExprView(expression), shift);
    }

    /// A shifted node plus a number: the node of the same operand, its constant moved by the number.
    ///
    /// @tparam E The deduced type of the shifted node.
    /// @tparam S The type of the number.
    /// @param shifted The shifted node.
    /// @param constant The number.
    /// @return The shifted node of the same operand and the constant `shifted.constant() + constant`.
    /// @pre `constant` is finite.
    /// @pre `shifted.constant() + constant` is finite.
    template<typename E, typename S>
        requires(FoldedShift<E> && Scalar<S>)
    [[nodiscard]] constexpr std::remove_cvref_t<E> operator+(E&& shifted, const S constant)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator+` with constant " << shift;
        const double total = shifted.constant() + shift;
        DCHECK(is_finite(total)) << "called `operator+` with constant " << shift << ", which takes the constant "
                                 << shifted.constant() << " to " << total;

        return std::remove_cvref_t<E>(std::forward<E>(shifted).operand(), total);
    }

    /// A number plus an expression: `3 + e`, which is `e + 3`. Its preconditions are those of `e + 3`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type of the expression.
    /// @param constant The number.
    /// @param expression The expression.
    /// @return What `expression + constant` gives.
    template<typename S, typename E>
        requires(Scalar<S> && HeldOperand<E>)
    [[nodiscard]] constexpr auto operator+(const S constant, E&& expression)
    {
        return std::forward<E>(expression) + constant;
    }

    /// A number plus a `LinExpr` lvalue: `3 + e`, which is `e + 3` and views `e`. Its preconditions are those of
    /// `e + 3`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param constant The number.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @return The node of the view of `expression` shifted by the number.
    template<typename S, typename E>
        requires(Scalar<S> && LinExprLvalue<E>)
    [[nodiscard]] Shifted<LinExprView> operator+(const S constant, E&& expression HYLIX_LIFETIME_BOUND)
    {
        return expression + constant;
    }

    /// An expression less a number: `e - 3`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @tparam S The type of the number.
    /// @param expression The expression.
    /// @param constant The number.
    /// @return The node of the expression shifted by the negative of the number.
    /// @pre `constant` is finite.
    template<typename E, typename S>
        requires(UnfoldedShift<E> && Scalar<S>)
    [[nodiscard]] constexpr Shifted<HeldAs<E>> operator-(E&& expression, const S constant)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator-` with constant " << shift;

        return Shifted<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), -shift);
    }

    /// A `LinExpr` lvalue less a number: `e - 3`, which views `e`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @param constant The number.
    /// @return The node of the view of `expression` shifted by the negative of the number.
    /// @pre `constant` is finite.
    template<typename E, typename S>
        requires(LinExprLvalue<E> && Scalar<S>)
    [[nodiscard]] Shifted<LinExprView> operator-(E&& expression HYLIX_LIFETIME_BOUND, const S constant)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator-` with constant " << shift;

        return Shifted<LinExprView>(LinExprView(expression), -shift);
    }

    /// A shifted node less a number: the node of the same operand, its constant moved by the number.
    ///
    /// @tparam E The deduced type of the shifted node.
    /// @tparam S The type of the number.
    /// @param shifted The shifted node.
    /// @param constant The number.
    /// @return The shifted node of the same operand and the constant `shifted.constant() - constant`.
    /// @pre `constant` is finite.
    /// @pre `shifted.constant() - constant` is finite.
    template<typename E, typename S>
        requires(FoldedShift<E> && Scalar<S>)
    [[nodiscard]] constexpr std::remove_cvref_t<E> operator-(E&& shifted, const S constant)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator-` with constant " << shift;
        const double total = shifted.constant() - shift;
        DCHECK(is_finite(total)) << "called `operator-` with constant " << shift << ", which takes the constant "
                                 << shifted.constant() << " to " << total;

        return std::remove_cvref_t<E>(std::forward<E>(shifted).operand(), total);
    }

    /// A number less an expression: `3 - e`, the expression scaled by `-1` and shifted by the number.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type of the expression.
    /// @param constant The number.
    /// @param expression The expression.
    /// @return The node of `-1` times the expression, shifted by the number.
    /// @pre `constant` is finite.
    template<typename S, typename E>
        requires(Scalar<S> && HeldOperand<E>)
    [[nodiscard]] constexpr Shifted<Scaled<HeldAs<E>>> operator-(const S constant, E&& expression)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator-` with constant " << shift;

        return Shifted<Scaled<HeldAs<E>>>(Scaled<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), -1.0), shift);
    }

    /// A number less a `LinExpr` lvalue: `3 - e`, which views `e`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param constant The number.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @return The node of `-1` times the view of `expression`, shifted by the number.
    /// @pre `constant` is finite.
    template<typename S, typename E>
        requires(Scalar<S> && LinExprLvalue<E>)
    [[nodiscard]] Shifted<Scaled<LinExprView>> operator-(const S constant, E&& expression HYLIX_LIFETIME_BOUND)
    {
        const double shift = to_double(constant);
        DCHECK(is_finite(shift)) << "called `operator-` with constant " << shift;

        return Shifted<Scaled<LinExprView>>(Scaled<LinExprView>(LinExprView(expression), -1.0), shift);
    }

    /// A number times an expression: `2 * e`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type of the expression.
    /// @param factor The number.
    /// @param expression The expression.
    /// @return The node of the number times the expression.
    /// @pre `factor` is finite.
    template<typename S, typename E>
        requires(Scalar<S> && UnfoldedFactor<E>)
    [[nodiscard]] constexpr Scaled<HeldAs<E>> operator*(const S factor, E&& expression)
    {
        const double multiplier = to_double(factor);
        DCHECK(is_finite(multiplier)) << "called `operator*` with factor " << multiplier;

        return Scaled<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), multiplier);
    }

    /// A number times a `LinExpr` lvalue: `2 * e`, which views `e`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param factor The number.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @return The node of the number times the view of `expression`.
    /// @pre `factor` is finite.
    template<typename S, typename E>
        requires(Scalar<S> && LinExprLvalue<E>)
    [[nodiscard]] Scaled<LinExprView> operator*(const S factor, E&& expression HYLIX_LIFETIME_BOUND)
    {
        const double multiplier = to_double(factor);
        DCHECK(is_finite(multiplier)) << "called `operator*` with factor " << multiplier;

        return Scaled<LinExprView>(LinExprView(expression), multiplier);
    }

    /// A number times a variable: `2 * x`, the term of the number and the variable.
    ///
    /// @tparam S The type of the number.
    /// @tparam V The type of the variable, binary or not.
    /// @param factor The number.
    /// @param variable The variable.
    /// @return The term of coefficient `factor`.
    /// @pre `factor` is finite.
    template<typename S, typename V>
        requires(Scalar<S> && VariableOperand<V>)
    [[nodiscard]] constexpr Term operator*(const S factor, const V& variable)
    {
        const double multiplier = to_double(factor);
        DCHECK(is_finite(multiplier)) << "called `operator*` with factor " << multiplier;

        return Term(variable.id(), multiplier);
    }

    /// A number times a term: the term of the same variable and the coefficient times the number.
    ///
    /// @tparam S The type of the number.
    /// @tparam T The type of the term.
    /// @param factor The number.
    /// @param term The term.
    /// @return The term of coefficient `factor * term.coefficient()`.
    /// @pre `factor` is finite.
    /// @pre `factor * term.coefficient()` is finite.
    template<typename S, typename T>
        requires(Scalar<S> && TermOperand<T>)
    [[nodiscard]] constexpr Term operator*(const S factor, const T& term)
    {
        const double multiplier = to_double(factor);
        DCHECK(is_finite(multiplier)) << "called `operator*` with factor " << multiplier;
        const double coefficient = multiplier * term.coefficient();
        DCHECK(is_finite(coefficient)) << "called `operator*` with factor " << multiplier
                                       << ", which takes the coefficient " << term.coefficient() << " to "
                                       << coefficient;

        return Term(term.variable(), coefficient);
    }

    /// A number times a scaled node: the node of the same operand and the factor times the number.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type of the scaled node.
    /// @param factor The number.
    /// @param scaled The scaled node.
    /// @return The scaled node of the same operand and the factor `factor * scaled.factor()`.
    /// @pre `factor` is finite.
    /// @pre `factor * scaled.factor()` is finite.
    template<typename S, typename E>
        requires(Scalar<S> && FoldedFactor<E>)
    [[nodiscard]] constexpr std::remove_cvref_t<E> operator*(const S factor, E&& scaled)
    {
        const double multiplier = to_double(factor);
        DCHECK(is_finite(multiplier)) << "called `operator*` with factor " << multiplier;
        const double product = multiplier * scaled.factor();
        DCHECK(is_finite(product)) << "called `operator*` with factor " << multiplier << ", which takes the factor "
                                   << scaled.factor() << " to " << product;

        return std::remove_cvref_t<E>(std::forward<E>(scaled).operand(), product);
    }

    /// An expression times a number: `e * 2`, which is `2 * e`. Its preconditions are those of `2 * e`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @tparam S The type of the number.
    /// @param expression The expression.
    /// @param factor The number.
    /// @return What `factor * expression` gives.
    template<typename E, typename S>
        requires(HeldOperand<E> && !LinExprRvalue<E> && Scalar<S>)
    [[nodiscard]] constexpr auto operator*(E&& expression, const S factor)
    {
        return factor * std::forward<E>(expression);
    }

    /// A `LinExpr` lvalue times a number: `e * 2`, which is `2 * e` and views `e`. Its preconditions are those of
    /// `2 * e`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @param factor The number.
    /// @return The node of the number times the view of `expression`.
    template<typename E, typename S>
        requires(LinExprLvalue<E> && Scalar<S>)
    [[nodiscard]] Scaled<LinExprView> operator*(E&& expression HYLIX_LIFETIME_BOUND, const S factor)
    {
        return factor * expression;
    }

    /// A `LinExpr` rvalue times a number, in its own buffer: `e * 2` scales `e`.
    ///
    /// It scales as `LinExpr::operator*=` does, in one pass over the terms and with its preconditions.
    ///
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, whose buffer is reused.
    /// @param factor The number.
    /// @return `expression`, scaled by `factor`.
    template<typename S>
        requires(Scalar<S>)
    [[nodiscard]] LinExpr operator*(LinExpr&& expression, const S factor)
    {
        expression *= factor;
        return std::move(expression);
    }

    /// An expression divided by a number: `e / 4`, the expression scaled by `1 / 4`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @tparam S The type of the number.
    /// @param expression The expression.
    /// @param divisor The number.
    /// @return The node of `1 / divisor` times the expression.
    /// @pre `divisor` is finite.
    /// @pre `divisor` is not zero.
    /// @pre `1 / divisor` is finite.
    template<typename E, typename S>
        requires(UnfoldedFactor<E> && Scalar<S>)
    [[nodiscard]] constexpr Scaled<HeldAs<E>> operator/(E&& expression, const S divisor)
    {
        const double denominator = to_double(divisor);
        DCHECK(is_finite(denominator)) << "called `operator/` with divisor " << denominator;
        DCHECK(denominator != 0.0) << "called `operator/` with divisor " << denominator;
        DCHECK(is_finite(1.0 / denominator)) << "called `operator/` with divisor " << denominator
                                             << ", whose reciprocal " << 1.0 / denominator << " is not finite";

        return Scaled<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), 1.0 / denominator);
    }

    /// A `LinExpr` lvalue divided by a number: `e / 4`, which views `e`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, which must outlive the node.
    /// @param divisor The number.
    /// @return The node of `1 / divisor` times the view of `expression`.
    /// @pre `divisor` is finite.
    /// @pre `divisor` is not zero.
    /// @pre `1 / divisor` is finite.
    template<typename E, typename S>
        requires(LinExprLvalue<E> && Scalar<S>)
    [[nodiscard]] Scaled<LinExprView> operator/(E&& expression HYLIX_LIFETIME_BOUND, const S divisor)
    {
        const double denominator = to_double(divisor);
        DCHECK(is_finite(denominator)) << "called `operator/` with divisor " << denominator;
        DCHECK(denominator != 0.0) << "called `operator/` with divisor " << denominator;
        DCHECK(is_finite(1.0 / denominator)) << "called `operator/` with divisor " << denominator
                                             << ", whose reciprocal " << 1.0 / denominator << " is not finite";

        return Scaled<LinExprView>(LinExprView(expression), 1.0 / denominator);
    }

    /// A variable divided by a number: `x / 4`, the term of the variable and the coefficient `1 / 4`.
    ///
    /// @tparam V The type of the variable, binary or not.
    /// @tparam S The type of the number.
    /// @param variable The variable.
    /// @param divisor The number.
    /// @return The term of coefficient `1 / divisor`.
    /// @pre `divisor` is finite.
    /// @pre `divisor` is not zero.
    /// @pre `1 / divisor` is finite.
    template<typename V, typename S>
        requires(VariableOperand<V> && Scalar<S>)
    [[nodiscard]] constexpr Term operator/(const V& variable, const S divisor)
    {
        const double denominator = to_double(divisor);
        DCHECK(is_finite(denominator)) << "called `operator/` with divisor " << denominator;
        DCHECK(denominator != 0.0) << "called `operator/` with divisor " << denominator;
        DCHECK(is_finite(1.0 / denominator)) << "called `operator/` with divisor " << denominator
                                             << ", whose reciprocal " << 1.0 / denominator << " is not finite";

        return Term(variable.id(), 1.0 / denominator);
    }

    /// A term divided by a number: the term of the same variable and the coefficient divided by the number.
    ///
    /// @tparam T The type of the term.
    /// @tparam S The type of the number.
    /// @param term The term.
    /// @param divisor The number.
    /// @return The term of coefficient `term.coefficient() / divisor`.
    /// @pre `divisor` is finite.
    /// @pre `divisor` is not zero.
    /// @pre `term.coefficient() / divisor` is finite.
    template<typename T, typename S>
        requires(TermOperand<T> && Scalar<S>)
    [[nodiscard]] constexpr Term operator/(const T& term, const S divisor)
    {
        const double denominator = to_double(divisor);
        DCHECK(is_finite(denominator)) << "called `operator/` with divisor " << denominator;
        DCHECK(denominator != 0.0) << "called `operator/` with divisor " << denominator;
        const double coefficient = term.coefficient() / denominator;
        DCHECK(is_finite(coefficient)) << "called `operator/` with divisor " << denominator
                                       << ", which takes the coefficient " << term.coefficient() << " to "
                                       << coefficient;

        return Term(term.variable(), coefficient);
    }

    /// A scaled node divided by a number: the node of the same operand and the factor divided by the number.
    ///
    /// @tparam E The deduced type of the scaled node.
    /// @tparam S The type of the number.
    /// @param scaled The scaled node.
    /// @param divisor The number.
    /// @return The scaled node of the same operand and the factor `scaled.factor() / divisor`.
    /// @pre `divisor` is finite.
    /// @pre `divisor` is not zero.
    /// @pre `scaled.factor() / divisor` is finite.
    template<typename E, typename S>
        requires(FoldedFactor<E> && Scalar<S>)
    [[nodiscard]] constexpr std::remove_cvref_t<E> operator/(E&& scaled, const S divisor)
    {
        const double denominator = to_double(divisor);
        DCHECK(is_finite(denominator)) << "called `operator/` with divisor " << denominator;
        DCHECK(denominator != 0.0) << "called `operator/` with divisor " << denominator;
        const double quotient = scaled.factor() / denominator;
        DCHECK(is_finite(quotient)) << "called `operator/` with divisor " << denominator << ", which takes the factor "
                                    << scaled.factor() << " to " << quotient;

        return std::remove_cvref_t<E>(std::forward<E>(scaled).operand(), quotient);
    }

    // What each operator gives, for the shapes the documentation names.
    static_assert(std::same_as<decltype(2 * std::declval<Variable&>()), Term>);
    static_assert(std::same_as<decltype(std::declval<const Variable&>() * 2.0F), Term>);
    static_assert(std::same_as<decltype(2 * std::declval<BinaryVariable>()), Term>);
    static_assert(std::same_as<decltype(std::declval<Variable>() / 4), Term>);
    static_assert(std::same_as<decltype(3 * std::declval<Term>()), Term>);
    static_assert(std::same_as<decltype(-std::declval<Variable&>()), Term>);
    static_assert(std::same_as<decltype(-std::declval<Term>()), Term>);
    static_assert(std::same_as<decltype(-std::declval<Scaled<Literal>&>()), Scaled<Literal>>);
    static_assert(std::same_as<decltype(-(-std::declval<Variable&>())), Term>);
    static_assert(std::same_as<decltype(-std::declval<Literal&>()), Scaled<Literal>>);
    static_assert(
        std::same_as<decltype(std::declval<Variable&>() + std::declval<Variable&>()), Addition<Variable, Variable>>);
    static_assert(std::same_as<decltype(std::declval<Variable&>() - std::declval<Variable&>()),
                               Addition<Variable, Scaled<Variable>>>);
    static_assert(std::same_as<decltype(+std::declval<Literal&>()), Literal>);
    static_assert(std::same_as<decltype(std::declval<Variable&>() + 1), Shifted<Variable>>);
    static_assert(std::same_as<decltype(1 + std::declval<Variable&>()), Shifted<Variable>>);
    static_assert(std::same_as<decltype(std::declval<Shifted<Variable>&>() + 1), Shifted<Variable>>);
    static_assert(std::same_as<decltype(1 - std::declval<Variable&>()), Shifted<Scaled<Variable>>>);
    static_assert(std::same_as<decltype(2 * std::declval<Scaled<Variable>&>()), Scaled<Variable>>);
    static_assert(std::same_as<decltype(2 * std::declval<Literal&>()), Scaled<Literal>>);
    static_assert(
        std::same_as<decltype(std::declval<LinExpr&>() + std::declval<Variable&>()), Addition<LinExprView, Variable>>);
    static_assert(std::same_as<decltype(std::declval<const LinExpr&>() * 2), Scaled<LinExprView>>);
    static_assert(std::same_as<decltype(std::declval<LinExpr>() + std::declval<Variable&>()), LinExpr>);
    static_assert(std::same_as<decltype(std::declval<LinExpr>() - std::declval<LinExpr&>()), LinExpr>);
    static_assert(std::same_as<decltype(std::declval<LinExpr>() * 2), LinExpr>);
    static_assert(std::same_as<decltype(2 * std::declval<LinExpr>()), Scaled<LinExpr>>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_ARITHMETIC_H_382BF5CC_6369_4B16_8C82_41DAFBAFA8C0
