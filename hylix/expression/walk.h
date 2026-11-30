// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// How the lazy sums walk a caller's range, and what they ask of it: the concepts and the walk shared by
/// `summation.h` and `weighted_sum.h`.
///
/// A lazy sum holds a view of a range and walks it each time it is appended. The view is forward, so that it can be
/// walked more than once, and it is walked while `const`, or copied for each walk where it cannot be, as a
/// `std::views::filter` cannot. A range given as an lvalue that is not itself a view is borrowed, and the functions
/// that borrow one mark it.
///
/// The file uses `linear_expression.h` and `number.h` of the library. `summation.h` and `weighted_sum.h` use it.

#ifndef HYLIX_EXPRESSION_WALK_H_DEB808E9_D7C5_4C4D_9077_AFADA5C50EB9
#define HYLIX_EXPRESSION_WALK_H_DEB808E9_D7C5_4C4D_9077_AFADA5C50EB9

#include <concepts>
#include <cstddef>
#include <functional>
#include <ranges>
#include <type_traits>

#include "hylix/expression/linear_expression.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// A view that a lazy node can walk once each time it is appended: a forward view, so that it can be walked
    /// more than once, that is either walked while `const` or copied for each walk.
    ///
    /// A `std::views::filter` cannot be walked while `const`, since it caches its start; such a view is copied,
    /// which is `O(1)`, and the copy is walked. A view that can be neither, such as a filter over an owned vector,
    /// is refused.
    ///
    /// @tparam V The type of the view.
    template<typename V>
    concept WalkableView = std::ranges::view<V> && std::ranges::forward_range<V> &&
        (std::ranges::forward_range<const V> || std::copy_constructible<V>);

    /// The view a lazy node walks for a view of type `V`: `const V` where it can be walked while `const`, a copy of
    /// type `V` otherwise.
    ///
    /// @tparam V The type of the view.
    template<typename V>
        requires(WalkableView<V>)
    using WalkedView = std::conditional_t<std::ranges::forward_range<const V>, const V, V>;

    /// The view a lazy node walks for `view`: the view itself where it can be walked while `const`, a copy of it
    /// otherwise. Which of the two is fixed by the type of the view.
    ///
    /// @tparam V The type of the view.
    /// @param view The view.
    /// @return `view`, by reference, or a copy of it, by value.
    template<typename V>
        requires(WalkableView<V>)
    [[nodiscard]] constexpr decltype(auto) view_to_walk(const V& view)
    {
        if constexpr (std::ranges::forward_range<const V>)
        {
            return (view);
        }
        else
        {
            return V(view);
        }
    }

    /// A range that a lazy sum borrows: an lvalue that is not itself a view, which the sum views and which must
    /// outlive it. An rvalue is owned, and a view is copied.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    template<typename R>
    concept BorrowedRange = std::is_lvalue_reference_v<R> && !std::ranges::view<std::remove_cvref_t<R>>;

    /// The expression a projection of type `P` gives for an element of the view of type `V`, without its
    /// reference and its `const`.
    ///
    /// @tparam V The type of the view.
    /// @tparam P The type of the projection.
    template<typename V, typename P>
        requires(WalkableView<V> && std::invocable<const P&, std::ranges::range_reference_t<WalkedView<V>>>)
    using ProjectedElement =
        std::remove_cvref_t<std::invoke_result_t<const P&, std::ranges::range_reference_t<WalkedView<V>>>>;

    /// A view and a projection that a `Summation` can hold: the view is walkable, and the projection, called while
    /// `const` on an element, gives an expression.
    ///
    /// @tparam V The type of the view.
    /// @tparam P The type of the projection, an object type that can be moved.
    template<typename V, typename P>
    concept SummableView = WalkableView<V> && std::is_object_v<P> && std::move_constructible<P> &&
        std::invocable<const P&, std::ranges::range_reference_t<WalkedView<V>>> &&
        LinearExpression<ProjectedElement<V, P>>;

    /// A range and a projection that `sum` takes: the range can be viewed, and its view and the projection can be
    /// held by a `Summation`.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @tparam P The type of the projection, as it is held.
    template<typename R, typename P>
    concept SummableRange = std::ranges::viewable_range<R> && SummableView<std::views::all_t<R>, P>;

    /// A view of coefficients and a view of expressions that a `WeightedSum` can hold: both walkable and sized, the
    /// elements of the first numbers and those of the second expressions.
    ///
    /// @tparam C The type of the view of coefficients.
    /// @tparam V The type of the view of expressions.
    template<typename C, typename V>
    concept DottableViews =
        WalkableView<C> && WalkableView<V> && std::ranges::sized_range<C> && std::ranges::sized_range<V> &&
        std::ranges::sized_range<WalkedView<C>> && std::ranges::sized_range<WalkedView<V>> &&
        Scalar<std::remove_cvref_t<std::ranges::range_reference_t<WalkedView<C>>>> &&
        LinearExpression<std::remove_cvref_t<std::ranges::range_reference_t<WalkedView<V>>>>;

    /// Two ranges that `dot` takes: both can be viewed, and their views can be held by a `WeightedSum`.
    ///
    /// @tparam C The type of the range of coefficients, as a forwarding reference deduces it.
    /// @tparam E The type of the range of expressions, as a forwarding reference deduces it.
    template<typename C, typename E>
    concept DottableRanges = std::ranges::viewable_range<C> && std::ranges::viewable_range<E> &&
        DottableViews<std::views::all_t<C>, std::views::all_t<E>>;

    /// The position of the first coefficient of `coefficients` that is not finite.
    ///
    /// @tparam C The type of the view of coefficients.
    /// @param coefficients The view of coefficients.
    /// @return The position, from 0; the number of coefficients where every one is finite.
    template<typename C>
        requires(WalkableView<C> && Scalar<std::remove_cvref_t<std::ranges::range_reference_t<WalkedView<C>>>>)
    [[nodiscard]] constexpr std::size_t first_non_finite(const C& coefficients)
    {
        std::size_t position = 0;
        for (auto&& coefficient : view_to_walk(coefficients))
        {
            if (!is_finite(to_double(coefficient)))
            {
                return position;
            }
            ++position;
        }
        return position;
    }
} // namespace hylix

#endif // HYLIX_EXPRESSION_WALK_H_DEB808E9_D7C5_4C4D_9077_AFADA5C50EB9
