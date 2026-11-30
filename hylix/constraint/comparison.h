// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The comparisons that build a linear constraint: `<=`, `>=` and `==`, and `between`.
///
/// An expression compared with a number is held within the bounds the comparison says, keeping its constant:
/// `e <= 4` and `4 >= e` hold `e` within `(-inf, 4]`, `e >= 4` and `4 <= e` within `[4, inf)`, and `e == 4` and
/// `4 == e` at `[4, 4]`. Two expressions compared hold their difference against zero: `l <= r` is `l - r <= 0`, and
/// the left side stays on the left, so `y == x + 1` is `y - x - 1 == 0`.
///
/// A range is written as mathematics writes it, and nothing else chains: `0 <= x + y <= 10` parses as
/// `(0 <= x + y) <= 10`, and `10 >= x + y >= 0` as `(10 >= x + y) >= 0`. A number on the left of `<=` gives a
/// constraint open above, which `<=` with a number closes by setting its upper end; a number on the left of `>=`
/// gives one open below, which `>=` with a number closes by setting its lower end. Every other comparison, and
/// `between`, gives a closed constraint, which is compared with nothing. So `x <= y <= 5`, `x >= 2 <= 5`,
/// `x <= 5 <= 3` and `0 <= x >= 5`, which mathematics reads otherwise, do not compile; two constraints are two calls,
/// and a range not written as a chain is `between(lower, e, upper)`, or `within(e, bounds)` where the range is a
/// `Bounds`. `5 <= x <= 2` is the empty range, a row no point
/// satisfies.
///
/// `<`, `>` and `!=` are not defined, so `x < 3` does not compile: a linear program has no strict inequality. A
/// constraint is never compared with an expression or another constraint, nor by `==`. Since `==` of two expressions
/// builds a constraint, no expression compares for a `bool`; `x.id() == y.id()` asks whether two variables are the
/// same. No operator takes a `bool`, a character or a `long double`, which `Scalar` refuses.
///
/// An operand is held as `HeldAs` says: a leaf or a node is copied, a `LinExpr` rvalue is moved in, and a `LinExpr`
/// lvalue is viewed. An overload that takes a `LinExpr` lvalue marks that parameter `HYLIX_LIFETIME_BOUND`; it is an
/// overload of its own, which an rvalue never binds. The mark sees one step: Clang warns where the constraint this
/// operator gives outlives the `LinExpr`, as in `return load <= capacity;`, and not where a further operator takes the
/// constraint or a node over the `LinExpr` as a value, as in `return (0 <= load) <= capacity;` or
/// `return load + x <= capacity;`. Those dangle silently; AddressSanitizer in a build with assertions is what finds
/// them.
///
/// Every number that enters is converted by `to_double`, and is not NaN by the precondition of the operator it enters,
/// which checks it, with its own name, before the maker of `Bounds` it calls.
///
/// The file uses `bounds.h`, `linear_constraint.h`, `sides.h`, the expressions, `number.h` and `attributes.h` of the
/// library, and Abseil's checks. Every caller who writes a constraint, and the logic helpers, use it.

#ifndef HYLIX_CONSTRAINT_COMPARISON_H_D232BFCB_A561_47D4_9E0C_C5B7149FC04C
#define HYLIX_CONSTRAINT_COMPARISON_H_D232BFCB_A561_47D4_9E0C_C5B7149FC04C

#include <concepts>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/constraint/sides.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/nodes.h"
#include "hylix/expression/operands.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// An expression at most a number: `e <= 4`, `e` within `(-inf, 4]`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @tparam S The type of the number.
    /// @param expression The expression, which keeps its constant.
    /// @param upper The upper bound.
    /// @return The constraint of the expression and the bounds `Bounds::at_most(upper)`.
    /// @pre `upper` is finite or `kInfinity`.
    template<typename E, typename S>
        requires(HeldOperand<E> && Scalar<S>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>> operator<=(E&& expression, const S upper)
    {
        const double bound = to_double(upper);
        DCHECK(bound > -kInfinity) << "called `operator<=` with upper bound " << bound;

        return LinearConstraint<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), Bounds::at_most(bound));
    }

    /// A `LinExpr` lvalue at most a number: `e <= 4`, which views `e`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @param upper The upper bound.
    /// @return The constraint of the view of `expression` and the bounds `Bounds::at_most(upper)`.
    /// @pre `upper` is finite or `kInfinity`.
    template<typename E, typename S>
        requires(LinExprLvalue<E> && Scalar<S>)
    [[nodiscard]] LinearConstraint<LinExprView> operator<=(E&& expression HYLIX_LIFETIME_BOUND, const S upper)
    {
        const double bound = to_double(upper);
        DCHECK(bound > -kInfinity) << "called `operator<=` with upper bound " << bound;

        return LinearConstraint<LinExprView>(LinExprView(expression), Bounds::at_most(bound));
    }

    /// A number at most an expression: `4 <= e`, `e` within `[4, inf)`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type of the expression.
    /// @param lower The lower bound.
    /// @param expression The expression, which keeps its constant.
    /// @return The constraint of the expression and the bounds `Bounds::at_least(lower)`.
    /// @pre `lower` is finite or `-kInfinity`.
    template<typename S, typename E>
        requires(Scalar<S> && HeldOperand<E>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>, Chain::kOpenAbove> operator<=(const S lower, E&& expression)
    {
        const double bound = to_double(lower);
        DCHECK(bound < kInfinity) << "called `operator<=` with lower bound " << bound;

        return LinearConstraint<HeldAs<E>, Chain::kOpenAbove>(HeldAs<E>(std::forward<E>(expression)),
                                                              Bounds::at_least(bound));
    }

    /// A number at most a `LinExpr` lvalue: `4 <= e`, which views `e`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param lower The lower bound.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @return The constraint of the view of `expression` and the bounds `Bounds::at_least(lower)`.
    /// @pre `lower` is finite or `-kInfinity`.
    template<typename S, typename E>
        requires(Scalar<S> && LinExprLvalue<E>)
    [[nodiscard]] LinearConstraint<LinExprView, Chain::kOpenAbove> operator<=(const S lower,
                                                                              E&& expression HYLIX_LIFETIME_BOUND)
    {
        const double bound = to_double(lower);
        DCHECK(bound < kInfinity) << "called `operator<=` with lower bound " << bound;

        return LinearConstraint<LinExprView, Chain::kOpenAbove>(LinExprView(expression), Bounds::at_least(bound));
    }

    /// An expression at least a number: `e >= 4`, `e` within `[4, inf)`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @tparam S The type of the number.
    /// @param expression The expression, which keeps its constant.
    /// @param lower The lower bound.
    /// @return The constraint of the expression and the bounds `Bounds::at_least(lower)`.
    /// @pre `lower` is finite or `-kInfinity`.
    template<typename E, typename S>
        requires(HeldOperand<E> && Scalar<S>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>> operator>=(E&& expression, const S lower)
    {
        const double bound = to_double(lower);
        DCHECK(bound < kInfinity) << "called `operator>=` with lower bound " << bound;

        return LinearConstraint<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), Bounds::at_least(bound));
    }

    /// A `LinExpr` lvalue at least a number: `e >= 4`, which views `e`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @param lower The lower bound.
    /// @return The constraint of the view of `expression` and the bounds `Bounds::at_least(lower)`.
    /// @pre `lower` is finite or `-kInfinity`.
    template<typename E, typename S>
        requires(LinExprLvalue<E> && Scalar<S>)
    [[nodiscard]] LinearConstraint<LinExprView> operator>=(E&& expression HYLIX_LIFETIME_BOUND, const S lower)
    {
        const double bound = to_double(lower);
        DCHECK(bound < kInfinity) << "called `operator>=` with lower bound " << bound;

        return LinearConstraint<LinExprView>(LinExprView(expression), Bounds::at_least(bound));
    }

    /// A number at least an expression: `4 >= e`, `e` within `(-inf, 4]`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type of the expression.
    /// @param upper The upper bound.
    /// @param expression The expression, which keeps its constant.
    /// @return The constraint of the expression and the bounds `Bounds::at_most(upper)`.
    /// @pre `upper` is finite or `kInfinity`.
    template<typename S, typename E>
        requires(Scalar<S> && HeldOperand<E>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>, Chain::kOpenBelow> operator>=(const S upper, E&& expression)
    {
        const double bound = to_double(upper);
        DCHECK(bound > -kInfinity) << "called `operator>=` with upper bound " << bound;

        return LinearConstraint<HeldAs<E>, Chain::kOpenBelow>(HeldAs<E>(std::forward<E>(expression)),
                                                              Bounds::at_most(bound));
    }

    /// A number at least a `LinExpr` lvalue: `4 >= e`, which views `e`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param upper The upper bound.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @return The constraint of the view of `expression` and the bounds `Bounds::at_most(upper)`.
    /// @pre `upper` is finite or `kInfinity`.
    template<typename S, typename E>
        requires(Scalar<S> && LinExprLvalue<E>)
    [[nodiscard]] LinearConstraint<LinExprView, Chain::kOpenBelow> operator>=(const S upper,
                                                                              E&& expression HYLIX_LIFETIME_BOUND)
    {
        const double bound = to_double(upper);
        DCHECK(bound > -kInfinity) << "called `operator>=` with upper bound " << bound;

        return LinearConstraint<LinExprView, Chain::kOpenBelow>(LinExprView(expression), Bounds::at_most(bound));
    }

    /// An expression equal to a number: `e == 4`, `e` fixed at `[4, 4]`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @tparam S The type of the number.
    /// @param expression The expression, which keeps its constant.
    /// @param value The number.
    /// @return The constraint of the expression and the bounds `Bounds::equal(value)`.
    /// @pre `value` is finite.
    template<typename E, typename S>
        requires(HeldOperand<E> && Scalar<S>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>> operator==(E&& expression, const S value)
    {
        const double bound = to_double(value);
        DCHECK(is_finite(bound)) << "called `operator==` with value " << bound;

        return LinearConstraint<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), Bounds::equal(bound));
    }

    /// A `LinExpr` lvalue equal to a number: `e == 4`, which views `e`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam S The type of the number.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @param value The number.
    /// @return The constraint of the view of `expression` and the bounds `Bounds::equal(value)`.
    /// @pre `value` is finite.
    template<typename E, typename S>
        requires(LinExprLvalue<E> && Scalar<S>)
    [[nodiscard]] LinearConstraint<LinExprView> operator==(E&& expression HYLIX_LIFETIME_BOUND, const S value)
    {
        const double bound = to_double(value);
        DCHECK(is_finite(bound)) << "called `operator==` with value " << bound;

        return LinearConstraint<LinExprView>(LinExprView(expression), Bounds::equal(bound));
    }

    /// A number equal to an expression: `4 == e`, which is `e == 4`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type of the expression.
    /// @param value The number.
    /// @param expression The expression, which keeps its constant.
    /// @return The constraint of the expression and the bounds `Bounds::equal(value)`.
    /// @pre `value` is finite.
    template<typename S, typename E>
        requires(Scalar<S> && HeldOperand<E>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>> operator==(const S value, E&& expression)
    {
        const double bound = to_double(value);
        DCHECK(is_finite(bound)) << "called `operator==` with value " << bound;

        return LinearConstraint<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), Bounds::equal(bound));
    }

    /// A number equal to a `LinExpr` lvalue: `4 == e`, which views `e`.
    ///
    /// @tparam S The type of the number.
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param value The number.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @return The constraint of the view of `expression` and the bounds `Bounds::equal(value)`.
    /// @pre `value` is finite.
    template<typename S, typename E>
        requires(Scalar<S> && LinExprLvalue<E>)
    [[nodiscard]] LinearConstraint<LinExprView> operator==(const S value, E&& expression HYLIX_LIFETIME_BOUND)
    {
        const double bound = to_double(value);
        DCHECK(is_finite(bound)) << "called `operator==` with value " << bound;

        return LinearConstraint<LinExprView>(LinExprView(expression), Bounds::equal(bound));
    }

    /// One expression at most another: `l <= r`, the difference `l - r` within `(-inf, 0]`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type of the right expression.
    /// @param left The left expression.
    /// @param right The right expression.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_most(0)`.
    template<typename L, typename R>
        requires(HeldOperand<L> && HeldOperand<R>)
    [[nodiscard]] constexpr LinearConstraint<Difference<L, R>> operator<=(L&& left, R&& right)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(std::forward<L>(left), std::forward<R>(right)),
                                                  Bounds::at_most(0.0));
    }

    /// A `LinExpr` lvalue at most an expression: `e <= r`, which views `e`.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type of the right expression.
    /// @param left The `LinExpr`, which must outlive the constraint.
    /// @param right The right expression.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_most(0)`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && HeldOperand<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator<=(L&& left HYLIX_LIFETIME_BOUND, R&& right)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(left, std::forward<R>(right)), Bounds::at_most(0.0));
    }

    /// An expression at most a `LinExpr` lvalue: `l <= e`, which views `e`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left expression.
    /// @param right The `LinExpr`, which must outlive the constraint.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_most(0)`.
    template<typename L, typename R>
        requires(HeldOperand<L> && LinExprLvalue<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator<=(L&& left, R&& right HYLIX_LIFETIME_BOUND)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(std::forward<L>(left), right), Bounds::at_most(0.0));
    }

    /// One `LinExpr` lvalue at most another: `d <= e`, which views both.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left `LinExpr`, which must outlive the constraint.
    /// @param right The right `LinExpr`, which must outlive the constraint.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_most(0)`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && LinExprLvalue<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator<=(L&& left HYLIX_LIFETIME_BOUND,
                                                                R&& right HYLIX_LIFETIME_BOUND)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(left, right), Bounds::at_most(0.0));
    }

    /// One expression at least another: `l >= r`, the difference `l - r` within `[0, inf)`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type of the right expression.
    /// @param left The left expression.
    /// @param right The right expression.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_least(0)`.
    template<typename L, typename R>
        requires(HeldOperand<L> && HeldOperand<R>)
    [[nodiscard]] constexpr LinearConstraint<Difference<L, R>> operator>=(L&& left, R&& right)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(std::forward<L>(left), std::forward<R>(right)),
                                                  Bounds::at_least(0.0));
    }

    /// A `LinExpr` lvalue at least an expression: `e >= r`, which views `e`.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type of the right expression.
    /// @param left The `LinExpr`, which must outlive the constraint.
    /// @param right The right expression.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_least(0)`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && HeldOperand<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator>=(L&& left HYLIX_LIFETIME_BOUND, R&& right)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(left, std::forward<R>(right)), Bounds::at_least(0.0));
    }

    /// An expression at least a `LinExpr` lvalue: `l >= e`, which views `e`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left expression.
    /// @param right The `LinExpr`, which must outlive the constraint.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_least(0)`.
    template<typename L, typename R>
        requires(HeldOperand<L> && LinExprLvalue<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator>=(L&& left, R&& right HYLIX_LIFETIME_BOUND)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(std::forward<L>(left), right), Bounds::at_least(0.0));
    }

    /// One `LinExpr` lvalue at least another: `d >= e`, which views both.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left `LinExpr`, which must outlive the constraint.
    /// @param right The right `LinExpr`, which must outlive the constraint.
    /// @return The constraint of `left - right` and the bounds `Bounds::at_least(0)`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && LinExprLvalue<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator>=(L&& left HYLIX_LIFETIME_BOUND,
                                                                R&& right HYLIX_LIFETIME_BOUND)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(left, right), Bounds::at_least(0.0));
    }

    /// One expression equal to another: `l == r`, the difference `l - r` fixed at `[0, 0]`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type of the right expression.
    /// @param left The left expression.
    /// @param right The right expression.
    /// @return The constraint of `left - right` and the bounds `Bounds::equal(0)`.
    template<typename L, typename R>
        requires(HeldOperand<L> && HeldOperand<R>)
    [[nodiscard]] constexpr LinearConstraint<Difference<L, R>> operator==(L&& left, R&& right)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(std::forward<L>(left), std::forward<R>(right)),
                                                  Bounds::equal(0.0));
    }

    /// A `LinExpr` lvalue equal to an expression: `e == r`, which views `e`.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type of the right expression.
    /// @param left The `LinExpr`, which must outlive the constraint.
    /// @param right The right expression.
    /// @return The constraint of `left - right` and the bounds `Bounds::equal(0)`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && HeldOperand<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator==(L&& left HYLIX_LIFETIME_BOUND, R&& right)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(left, std::forward<R>(right)), Bounds::equal(0.0));
    }

    /// An expression equal to a `LinExpr` lvalue: `l == e`, which views `e`.
    ///
    /// @tparam L The deduced type of the left expression.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left expression.
    /// @param right The `LinExpr`, which must outlive the constraint.
    /// @return The constraint of `left - right` and the bounds `Bounds::equal(0)`.
    template<typename L, typename R>
        requires(HeldOperand<L> && LinExprLvalue<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator==(L&& left, R&& right HYLIX_LIFETIME_BOUND)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(std::forward<L>(left), right), Bounds::equal(0.0));
    }

    /// One `LinExpr` lvalue equal to another: `d == e`, which views both.
    ///
    /// @tparam L The deduced type, a `LinExpr` lvalue.
    /// @tparam R The deduced type, a `LinExpr` lvalue.
    /// @param left The left `LinExpr`, which must outlive the constraint.
    /// @param right The right `LinExpr`, which must outlive the constraint.
    /// @return The constraint of `left - right` and the bounds `Bounds::equal(0)`.
    template<typename L, typename R>
        requires(LinExprLvalue<L> && LinExprLvalue<R>)
    [[nodiscard]] LinearConstraint<Difference<L, R>> operator==(L&& left HYLIX_LIFETIME_BOUND,
                                                                R&& right HYLIX_LIFETIME_BOUND)
    {
        return LinearConstraint<Difference<L, R>>(difference_of(left, right), Bounds::equal(0.0));
    }

    /// The second step of `0 <= e <= 5`: a constraint open above, closed by its upper end.
    ///
    /// The constraint keeps its expression and its lower end and takes `upper` as its upper end; an upper end below
    /// the lower gives the empty interval, so `5 <= e <= 2` is a row no point satisfies. Only a constraint made by
    /// `number <= expression` is open above, so no other chain compiles.
    ///
    /// @tparam C The deduced type of the constraint, open above.
    /// @tparam S The type of the number.
    /// @param constraint The constraint: copied, or moved from where it is a non-`const` rvalue.
    /// @param upper The upper bound.
    /// @return The closed constraint of the same expression and the bounds
    ///     `Bounds::between(constraint.bounds().lower(), upper)`.
    /// @pre `upper` is finite or `kInfinity`.
    template<typename C, typename S>
        requires(OpenConstraintOperand<C, Chain::kOpenAbove> && Scalar<S>)
    [[nodiscard]] constexpr LinearConstraint<typename std::remove_cvref_t<C>::Expression> operator<=(C&& constraint,
                                                                                                     const S upper)
    {
        const double bound = to_double(upper);
        DCHECK(bound > -kInfinity) << "called `operator<=` with upper bound " << bound;
        const Bounds bounds = Bounds::between(constraint.bounds().lower(), bound);

        return LinearConstraint<typename std::remove_cvref_t<C>::Expression>(std::forward<C>(constraint).expression(),
                                                                             bounds);
    }

    /// The second step of `5 >= e >= 0`: a constraint open below, closed by its lower end.
    ///
    /// The constraint keeps its expression and its upper end and takes `lower` as its lower end; a lower end above
    /// the upper gives the empty interval. Only a constraint made by `number >= expression` is open below, so no
    /// other chain compiles.
    ///
    /// @tparam C The deduced type of the constraint, open below.
    /// @tparam S The type of the number.
    /// @param constraint The constraint: copied, or moved from where it is a non-`const` rvalue.
    /// @param lower The lower bound.
    /// @return The closed constraint of the same expression and the bounds
    ///     `Bounds::between(lower, constraint.bounds().upper())`.
    /// @pre `lower` is finite or `-kInfinity`.
    template<typename C, typename S>
        requires(OpenConstraintOperand<C, Chain::kOpenBelow> && Scalar<S>)
    [[nodiscard]] constexpr LinearConstraint<typename std::remove_cvref_t<C>::Expression> operator>=(C&& constraint,
                                                                                                     const S lower)
    {
        const double bound = to_double(lower);
        DCHECK(bound < kInfinity) << "called `operator>=` with lower bound " << bound;
        const Bounds bounds = Bounds::between(bound, constraint.bounds().upper());

        return LinearConstraint<typename std::remove_cvref_t<C>::Expression>(std::forward<C>(constraint).expression(),
                                                                             bounds);
    }

    /// An expression within a range: `between(0, e, 10)`, `e` within `[0, 10]`, as `0 <= e <= 10` is.
    ///
    /// A lower bound above the upper gives the empty interval.
    ///
    /// @tparam Lower The type of the lower bound.
    /// @tparam E The deduced type of the expression.
    /// @tparam Upper The type of the upper bound.
    /// @param lower The lower bound.
    /// @param expression The expression, which keeps its constant.
    /// @param upper The upper bound.
    /// @return The constraint of the expression and the bounds `Bounds::between(lower, upper)`.
    /// @pre `lower` is finite or `-kInfinity`.
    /// @pre `upper` is finite or `kInfinity`.
    template<typename Lower, typename E, typename Upper>
        requires(Scalar<Lower> && HeldOperand<E> && Scalar<Upper>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>> between(const Lower lower, E&& expression, const Upper upper)
    {
        const double lower_bound = to_double(lower);
        DCHECK(lower_bound < kInfinity) << "called `between` with lower bound " << lower_bound;
        const double upper_bound = to_double(upper);
        DCHECK(upper_bound > -kInfinity) << "called `between` with upper bound " << upper_bound;

        return LinearConstraint<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)),
                                           Bounds::between(lower_bound, upper_bound));
    }

    /// A `LinExpr` lvalue within a range: `between(0, e, 10)`, which views `e`.
    ///
    /// @tparam Lower The type of the lower bound.
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @tparam Upper The type of the upper bound.
    /// @param lower The lower bound.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @param upper The upper bound.
    /// @return The constraint of the view of `expression` and the bounds `Bounds::between(lower, upper)`.
    /// @pre `lower` is finite or `-kInfinity`.
    /// @pre `upper` is finite or `kInfinity`.
    template<typename Lower, typename E, typename Upper>
        requires(Scalar<Lower> && LinExprLvalue<E> && Scalar<Upper>)
    [[nodiscard]] LinearConstraint<LinExprView> between(const Lower lower, E&& expression HYLIX_LIFETIME_BOUND,
                                                        const Upper upper)
    {
        const double lower_bound = to_double(lower);
        DCHECK(lower_bound < kInfinity) << "called `between` with lower bound " << lower_bound;
        const double upper_bound = to_double(upper);
        DCHECK(upper_bound > -kInfinity) << "called `between` with upper bound " << upper_bound;

        return LinearConstraint<LinExprView>(LinExprView(expression), Bounds::between(lower_bound, upper_bound));
    }

    /// An expression within bounds that are data: `within(load, capacity)`, as `between(lower, e, upper)` of the two
    /// ends of `bounds`.
    ///
    /// @tparam E The deduced type of the expression.
    /// @param expression The expression, which keeps its constant.
    /// @param bounds The bounds.
    /// @return The constraint of the expression and `bounds`.
    template<typename E>
        requires(HeldOperand<E>)
    [[nodiscard]] constexpr LinearConstraint<HeldAs<E>> within(E&& expression, const Bounds bounds)
    {
        return LinearConstraint<HeldAs<E>>(HeldAs<E>(std::forward<E>(expression)), bounds);
    }

    /// A `LinExpr` lvalue within bounds that are data: `within(load, capacity)`, which views `load`.
    ///
    /// @tparam E The deduced type, a `LinExpr` lvalue.
    /// @param expression The `LinExpr`, which must outlive the constraint.
    /// @param bounds The bounds.
    /// @return The constraint of the view of `expression` and `bounds`.
    template<typename E>
        requires(LinExprLvalue<E>)
    [[nodiscard]] LinearConstraint<LinExprView> within(E&& expression HYLIX_LIFETIME_BOUND, const Bounds bounds)
    {
        return LinearConstraint<LinExprView>(LinExprView(expression), bounds);
    }
} // namespace hylix

#endif // HYLIX_CONSTRAINT_COMPARISON_H_D232BFCB_A561_47D4_9E0C_C5B7149FC04C
