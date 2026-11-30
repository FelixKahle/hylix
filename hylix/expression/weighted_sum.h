// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The lazy weighted sum of two ranges walked in step, `WeightedSum<C, V>`, and the function that makes one, `dot`.
///
/// `dot(cost, x)` is `Σ cost[i] · x[i]`: a range of numbers and a range of expressions of one size, walked together.
/// Nothing is collected, and no zip view of the standard library is needed: the sum holds a view of each range and
/// walks them each time it is appended. `LinExpr kept(dot(cost, x));` keeps one. A range the caller keeps is viewed,
/// and `dot` marks it `HYLIX_LIFETIME_BOUND`; an rvalue is owned, and a view is copied. The mark sees one step:
/// Clang warns at `return dot(cost, local);` and not at `return dot(cost, local) + x;`.
///
/// The file uses `walk.h`, `linear_expression.h`, `term_sink.h`, `number.h` and `attributes.h` of the library,
/// `variable.h` for what it asserts of a weighted sum of variables, and Abseil's checks. The objective, the
/// collections and every caller who weights a range use it.

#ifndef HYLIX_EXPRESSION_WEIGHTED_SUM_H_B641F1A0_3692_4556_A226_D19D05B4C67E
#define HYLIX_EXPRESSION_WEIGHTED_SUM_H_B641F1A0_3692_4556_A226_D19D05B4C67E

#include <cstddef>
#include <iterator>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/walk.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// The lazy sum of the expressions of one view, each times the number at its position in another: it appends
    /// each expression in order, at the scale times its coefficient.
    ///
    /// `dot` makes one. Appending walks both views once, `O(n)` for `n` elements, and collects nothing. The walk ends
    /// where the shorter view ends, so views whose sizes have come to differ are a failed check and never a read
    /// past an end. Copyable where both views are; movable.
    ///
    /// @tparam C The type of the view of coefficients: a view of a caller's lvalue range, or the owner of an rvalue.
    /// @tparam V The type of the view of expressions: a view of a caller's lvalue range, or the owner of an rvalue.
    /// @invariant Where a view views a range of the caller's, that range outlives every use of the sum; it may change
    ///     between uses, and each use weights it as it then stands.
    template<typename C, typename V>
        requires(DottableViews<C, V>)
    class WeightedSum
    {
    public:
        /// The sum of each element of `expressions` times the element of `coefficients` at its position.
        ///
        /// @param coefficients The view of the coefficients, held as it is given.
        /// @param expressions The view of the expressions, held as it is given.
        constexpr WeightedSum(C coefficients, V expressions)
            : coefficients_(std::move(coefficients))
            , expressions_(std::move(expressions))
        {
        }

        /// Appends `scale` times the sum to `sink`: each expression in order, at the scale `scale` times its
        /// coefficient.
        ///
        /// @tparam Sink The sink the sum is appended to.
        /// @param sink The sink the sum is appended to.
        /// @param scale The factor the sum is scaled by.
        /// @pre The two views have equal sizes.
        /// @pre Every coefficient is finite.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            auto&& coefficients = view_to_walk(coefficients_);
            auto&& expressions = view_to_walk(expressions_);
            DCHECK(std::cmp_equal(std::ranges::size(coefficients), std::ranges::size(expressions)))
                << "called `WeightedSum::append_to` with " << std::ranges::size(coefficients) << " coefficients and "
                << std::ranges::size(expressions) << " expressions";

            auto coefficient = std::ranges::begin(coefficients);
            const auto coefficients_end = std::ranges::end(coefficients);
            auto expression = std::ranges::begin(expressions);
            const auto expressions_end = std::ranges::end(expressions);
            std::size_t position = 0;
            for (; coefficient != coefficients_end && expression != expressions_end;
                 ++coefficient, ++expression, ++position)
            {
                const double weight = to_double(*coefficient);
                DCHECK(is_finite(weight))
                    << "called `WeightedSum::append_to` with the coefficient " << weight << " at position " << position;

                (*expression).append_to(sink, scale * weight);
            }
        }

    private:
        /// The view of the coefficients.
        C coefficients_;
        /// The view of the expressions.
        V expressions_;
    };

    /// The weighted sum of two views of a caller's ranges, checked: what every `dot` is, after it has viewed its
    /// ranges as its overload says.
    ///
    /// The overloads of `dot` differ only in which range they mark as borrowed; the checks are made here, once.
    /// `O(n)` in a build with assertions, for the second check.
    ///
    /// @tparam C The type of the view of coefficients.
    /// @tparam V The type of the view of expressions.
    /// @param coefficients The view of coefficients.
    /// @param expressions The view of expressions.
    /// @return The weighted sum that holds both views.
    /// @pre The two views have equal sizes.
    /// @pre Every coefficient is finite.
    template<typename C, typename V>
        requires(DottableViews<C, V>)
    [[nodiscard]] constexpr WeightedSum<C, V> dot_of_views(C coefficients, V expressions)
    {
        DCHECK(std::cmp_equal(std::ranges::size(coefficients), std::ranges::size(expressions)))
            << "called `dot` with " << std::ranges::size(coefficients) << " coefficients and "
            << std::ranges::size(expressions) << " expressions";
        DCHECK(std::cmp_equal(first_non_finite(coefficients), std::ranges::size(coefficients)))
            << "called `dot` with a coefficient that is not finite at position " << first_non_finite(coefficients);

        return WeightedSum<C, V>(std::move(coefficients), std::move(expressions));
    }

    /// The lazy sum of each expression of a range times the number at its position in another: `dot(cost, x)`.
    ///
    /// Each range is held as `std::views::all` holds it: a view of an lvalue, which must outlive the sum, the owner
    /// of an rvalue, moved in, and a copy of a view. Both are forward and sized, walked in step at each appending.
    /// Both preconditions are checked by `dot_of_views`, which each overload calls, `O(n)` for the second, and again at
    /// each appending, since the ranges are the caller's and may have changed.
    ///
    /// @tparam C The type of the range of coefficients, as a forwarding reference deduces it.
    /// @tparam E The type of the range of expressions, as a forwarding reference deduces it.
    /// @param coefficients The range of coefficients, each a number.
    /// @param expressions The range of expressions.
    /// @return The weighted sum.
    /// @pre The two ranges have equal sizes.
    /// @pre Every coefficient is finite.
    template<typename C, typename E>
        requires(!BorrowedRange<C> && !BorrowedRange<E> && DottableRanges<C, E>)
    [[nodiscard]] constexpr WeightedSum<std::views::all_t<C>, std::views::all_t<E>> dot(C&& coefficients,
                                                                                        E&& expressions)
    {
        return dot_of_views(std::views::all(std::forward<C>(coefficients)),
                            std::views::all(std::forward<E>(expressions)));
    }

    /// The weighted sum of a range of coefficients the caller keeps: `dot(cost, x)`, which views `cost`.
    ///
    /// As the other `dot`, with the coefficients viewed; they must outlive the sum.
    ///
    /// @tparam C The type of the range of coefficients, an lvalue reference.
    /// @tparam E The type of the range of expressions, as a forwarding reference deduces it.
    /// @param coefficients The range of coefficients, each a number, which must outlive the sum.
    /// @param expressions The range of expressions.
    /// @return The weighted sum.
    /// @pre The two ranges have equal sizes.
    /// @pre Every coefficient is finite.
    template<typename C, typename E>
        requires(BorrowedRange<C> && !BorrowedRange<E> && DottableRanges<C, E>)
    [[nodiscard]] constexpr WeightedSum<std::views::all_t<C>, std::views::all_t<E>>
    dot(C&& coefficients HYLIX_LIFETIME_BOUND, E&& expressions)
    {
        return dot_of_views(std::views::all(coefficients), std::views::all(std::forward<E>(expressions)));
    }

    /// The weighted sum of a range of expressions the caller keeps: `dot(cost, x)`, which views `x`.
    ///
    /// As the other `dot`, with the expressions viewed; they must outlive the sum.
    ///
    /// @tparam C The type of the range of coefficients, as a forwarding reference deduces it.
    /// @tparam E The type of the range of expressions, an lvalue reference.
    /// @param coefficients The range of coefficients, each a number.
    /// @param expressions The range of expressions, which must outlive the sum.
    /// @return The weighted sum.
    /// @pre The two ranges have equal sizes.
    /// @pre Every coefficient is finite.
    template<typename C, typename E>
        requires(!BorrowedRange<C> && BorrowedRange<E> && DottableRanges<C, E>)
    [[nodiscard]] constexpr WeightedSum<std::views::all_t<C>, std::views::all_t<E>>
    dot(C&& coefficients, E&& expressions HYLIX_LIFETIME_BOUND)
    {
        return dot_of_views(std::views::all(std::forward<C>(coefficients)), std::views::all(expressions));
    }

    /// The weighted sum of two ranges the caller keeps: `dot(cost, x)`, which views both.
    ///
    /// As the other `dot`, with both ranges viewed; they must outlive the sum.
    ///
    /// @tparam C The type of the range of coefficients, an lvalue reference.
    /// @tparam E The type of the range of expressions, an lvalue reference.
    /// @param coefficients The range of coefficients, each a number, which must outlive the sum.
    /// @param expressions The range of expressions, which must outlive the sum.
    /// @return The weighted sum.
    /// @pre The two ranges have equal sizes.
    /// @pre Every coefficient is finite.
    template<typename C, typename E>
        requires(BorrowedRange<C> && BorrowedRange<E> && DottableRanges<C, E>)
    [[nodiscard]] constexpr WeightedSum<std::views::all_t<C>, std::views::all_t<E>>
    dot(C&& coefficients HYLIX_LIFETIME_BOUND, E&& expressions HYLIX_LIFETIME_BOUND)
    {
        return dot_of_views(std::views::all(coefficients), std::views::all(expressions));
    }

    static_assert(LinearExpression<WeightedSum<std::span<const double>, std::span<const Variable>>>);
    static_assert(std::is_trivially_copyable_v<WeightedSum<std::span<const double>, std::span<const Variable>>>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_WEIGHTED_SUM_H_B641F1A0_3692_4556_A226_D19D05B4C67E
