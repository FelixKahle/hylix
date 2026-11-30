// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The lazy sum of the elements of a range, `Summation<V, P>`, and the function that makes one, `sum`.
///
/// `sum(x)` adds up every expression of a range, and `sum(range, projection)` every expression a projection gives
/// for an element: `sum(orders, &Order::slack)`, `sum(orders, [&](const Order& order) { ... })`. Nothing is
/// collected: the sum holds a view of the range and walks it each time it is appended, appending each element with
/// the same scale. `LinExpr total(sum(x));` keeps one. `sum` of a range the caller keeps views it and is marked
/// `HYLIX_LIFETIME_BOUND`; of an rvalue it owns the range, and of a view it holds a copy. The mark sees one step:
/// Clang warns at `return sum(local);` and not at `return sum(local) + x;`, where an operator takes the sum as a
/// value.
///
/// The file uses `walk.h`, `linear_expression.h`, `term_sink.h` and `attributes.h` of the library, and `variable.h`
/// for what it asserts of a sum of variables. The collections, the logic helpers and every caller who sums a range
/// use it.

#ifndef HYLIX_EXPRESSION_SUMMATION_H_8AF78A03_5B62_47E5_84AE_A0DD18070A41
#define HYLIX_EXPRESSION_SUMMATION_H_8AF78A03_5B62_47E5_84AE_A0DD18070A41

#include <concepts>
#include <functional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/walk.h"
#include "hylix/foundation/attributes.h"

namespace hylix
{
    /// The lazy sum of the expressions a projection gives for the elements of a view: it appends each, in the order
    /// of the view, with the same scale.
    ///
    /// `sum` makes one. Appending walks the view once, `O(n)` for `n` elements, and collects nothing. Copyable where
    /// the view and the projection are; movable.
    ///
    /// @tparam V The type of the view: a view of a caller's lvalue range, or the owner of an rvalue one.
    /// @tparam P The type of the projection; `std::identity` where the elements are expressions themselves.
    /// @invariant Where the view views a range of the caller's, that range outlives every use of the sum; it may
    ///     change between uses, and each use sums it as it then stands.
    template<typename V, typename P>
        requires(SummableView<V, P>)
    class Summation
    {
    public:
        /// The sum of what `projection` gives for each element of `view`.
        ///
        /// @param view The view, held as it is given.
        /// @param projection The projection, held as it is given.
        constexpr Summation(V view, P projection)
            : view_(std::move(view))
            , projection_(std::move(projection))
        {
        }

        /// Appends `scale` times the sum to `sink`: what the projection gives for each element of the view, in its
        /// order, each at the scale `scale`.
        ///
        /// @tparam Sink The sink the sum is appended to.
        /// @param sink The sink the sum is appended to.
        /// @param scale The factor the sum is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            auto&& walked = view_to_walk(view_);
            for (auto&& element : walked)
            {
                std::invoke(projection_, std::forward<decltype(element)>(element)).append_to(sink, scale);
            }
        }

    private:
        /// The view of the elements.
        V view_;
        /// The projection; it takes no room where it holds nothing, as `std::identity` does.
        HYLIX_NO_UNIQUE_ADDRESS P projection_;
    };

    /// The lazy sum of the expressions of a range the caller keeps: `sum(x)`, which views `x`.
    ///
    /// The range is an lvalue that is not itself a view, so the sum views it, and it must outlive the sum. Its
    /// elements are expressions; it is a forward range, walked at each appending.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @param range The range, which must outlive the sum.
    /// @return The sum of its elements.
    template<typename R>
        requires(BorrowedRange<R> && SummableRange<R, std::identity>)
    [[nodiscard]] constexpr Summation<std::views::all_t<R>, std::identity> sum(R&& range HYLIX_LIFETIME_BOUND)
    {
        return Summation<std::views::all_t<R>, std::identity>(std::views::all(range), std::identity{});
    }

    /// The lazy sum of the expressions of a range the sum may hold: `sum(x)` of an rvalue, which it owns, or of a
    /// view, which it copies.
    ///
    /// Its elements are expressions; it is a forward range, walked at each appending.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @param range The range.
    /// @return The sum of its elements.
    template<typename R>
        requires(!BorrowedRange<R> && SummableRange<R, std::identity>)
    [[nodiscard]] constexpr Summation<std::views::all_t<R>, std::identity> sum(R&& range)
    {
        return Summation<std::views::all_t<R>, std::identity>(std::views::all(std::forward<R>(range)), std::identity{});
    }

    /// The lazy sum of the expressions a projection gives for the elements of a range the caller keeps:
    /// `sum(orders, &Order::slack)`, which views `orders`.
    ///
    /// The range is viewed as for `sum(range)`, and the projection is held by value. A projection is anything
    /// `std::invoke` takes with an element, called while `const`: a function object, a pointer to a member, a pointer
    /// to a member function.
    ///
    /// @tparam R The type of the range, an lvalue reference.
    /// @tparam P The type of the projection, as a forwarding reference deduces it.
    /// @param range The range, which must outlive the sum.
    /// @param projection The projection.
    /// @return The sum of what the projection gives for each element.
    template<typename R, typename P>
        requires(BorrowedRange<R> && SummableRange<R, std::decay_t<P>>)
    [[nodiscard]] constexpr Summation<std::views::all_t<R>, std::decay_t<P>> sum(R&& range HYLIX_LIFETIME_BOUND,
                                                                                 P&& projection)
    {
        return Summation<std::views::all_t<R>, std::decay_t<P>>(std::views::all(range), std::forward<P>(projection));
    }

    /// The lazy sum of the expressions a projection gives for the elements of a range the sum may hold: an rvalue,
    /// which it owns, or a view, which it copies.
    ///
    /// The projection is held by value, as for the other forms.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    /// @tparam P The type of the projection, as a forwarding reference deduces it.
    /// @param range The range.
    /// @param projection The projection.
    /// @return The sum of what the projection gives for each element.
    template<typename R, typename P>
        requires(!BorrowedRange<R> && SummableRange<R, std::decay_t<P>>)
    [[nodiscard]] constexpr Summation<std::views::all_t<R>, std::decay_t<P>> sum(R&& range, P&& projection)
    {
        return Summation<std::views::all_t<R>, std::decay_t<P>>(std::views::all(std::forward<R>(range)),
                                                                std::forward<P>(projection));
    }

    static_assert(LinearExpression<Summation<std::span<const Variable>, std::identity>>);
    static_assert(std::is_trivially_copyable_v<Summation<std::span<const Variable>, std::identity>>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_SUMMATION_H_8AF78A03_5B62_47E5_84AE_A0DD18070A41
