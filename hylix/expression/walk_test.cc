// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <functional>
#include <limits>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/expression/variable.h"
#include "hylix/expression/walk.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    namespace
    {

        // Keeps the even numbers, as a filter does.
        struct Even
        {
            [[nodiscard]] bool operator()(const int number) const
            {
                return number % 2 == 0;
            }
        };

        using Filtered = std::ranges::filter_view<std::ranges::ref_view<std::vector<int>>, Even>;

        static_assert(WalkableView<std::span<const int>>);
        static_assert(WalkableView<Filtered> && !std::ranges::range<const Filtered>);
        static_assert(!WalkableView<std::ranges::istream_view<int>>);
        static_assert(!WalkableView<std::vector<int>>);

        // A view walked while `const` is walked itself; one that cannot be is copied.
        static_assert(std::same_as<decltype(view_to_walk(std::declval<const std::span<const int>&>())),
                                   const std::span<const int>&>);
        static_assert(std::same_as<decltype(view_to_walk(std::declval<const Filtered&>())), Filtered>);

        // A range is borrowed where it is an lvalue and no view: a view is copied and an rvalue owned.
        static_assert(BorrowedRange<std::vector<Variable>&> && BorrowedRange<const std::vector<Variable>&>);
        static_assert(!BorrowedRange<std::vector<Variable>> && !BorrowedRange<std::span<const Variable>&>);

        static_assert(SummableRange<std::vector<Variable>&, std::identity>);
        static_assert(!SummableRange<std::vector<int>&, std::identity>);
        static_assert(DottableRanges<std::vector<double>&, std::vector<Variable>>);
        static_assert(!DottableRanges<std::vector<Variable>&, std::vector<Variable>&>);

        TEST(WalkTest, AFilteredViewIsWalkedThroughACopyThatGivesItsElements)
        {
            std::vector<int> numbers = {1, 2, 3, 4};
            const Filtered even(std::views::all(numbers), Even{});

            std::vector<int> walked;
            for (const int number : view_to_walk(even))
            {
                walked.push_back(number);
            }

            EXPECT_EQ(walked, (std::vector<int>{2, 4}));
        }

        TEST(WalkTest, FirstNonFiniteGivesThePositionOfTheFirstNumberThatIsNotFinite)
        {
            const std::vector<double> finite = {1.0, -2.0};
            const std::vector<double> later = {1.0, kInfinity, std::numeric_limits<double>::quiet_NaN()};
            const std::vector<double> none;

            EXPECT_EQ(first_non_finite(std::span(finite)), std::size_t{2});
            EXPECT_EQ(first_non_finite(std::span(later)), std::size_t{1});
            EXPECT_EQ(first_non_finite(std::span(none)), std::size_t{0});
        }

    } // namespace
} // namespace hylix
