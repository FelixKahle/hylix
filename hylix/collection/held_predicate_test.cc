// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <type_traits>
#include <utility>

#include "gtest/gtest.h"

#include "hylix/collection/held_predicate.h"

namespace hylix
{
    namespace
    {

        // Whether a number is even: a predicate that holds nothing.
        struct IsEven
        {
            [[nodiscard]] bool operator()(const int number) const
            {
                return number % 2 == 0;
            }
        };

        // A predicate that holds a number and cannot be assigned, as a lambda with captures cannot.
        class IsAbove
        {
        public:
            explicit IsAbove(const int bound)
                : bound_(bound)
            {
            }

            IsAbove(const IsAbove&) = default;
            IsAbove(IsAbove&&) = default;
            IsAbove& operator=(const IsAbove&) = delete;
            IsAbove& operator=(IsAbove&&) = delete;
            ~IsAbove() = default;

            [[nodiscard]] bool operator()(const int number) const
            {
                return number > bound_;
            }

        private:
            int bound_;
        };

        static_assert(KeyPredicate<IsEven, int> && KeyPredicate<IsAbove, int>);
        static_assert(KeyPredicate<bool (*)(int), int>);
        static_assert(!KeyPredicate<IsEven, const char*> && !KeyPredicate<int, int>);
        static_assert(!std::is_copy_assignable_v<IsAbove>);

        // A box is assignable and movable whatever it holds, and takes no room where the predicate is empty.
        static_assert(std::copyable<HeldPredicate<IsEven>> && std::copyable<HeldPredicate<IsAbove>>);
        static_assert(std::is_empty_v<HeldPredicate<IsEven>>);

        TEST(HeldPredicateTest, ABoxGivesThePredicateItHolds)
        {
            const HeldPredicate<IsEven> even(IsEven{});
            const HeldPredicate<IsAbove> above(IsAbove(3));

            EXPECT_TRUE(even.get()(4));
            EXPECT_FALSE(even.get()(3));
            EXPECT_TRUE(above.get()(4));
            EXPECT_FALSE(above.get()(3));
        }

        TEST(HeldPredicateTest, ABoxOfAPredicateThatCannotBeAssignedIsAssignedAllTheSame)
        {
            HeldPredicate<IsAbove> box(IsAbove(10));
            const HeldPredicate<IsAbove> other(IsAbove(1));

            box = other;
            EXPECT_TRUE(box.get()(2));

            box = HeldPredicate<IsAbove>(IsAbove(5));
            EXPECT_FALSE(box.get()(2));
            EXPECT_TRUE(box.get()(6));
        }

        TEST(HeldPredicateTest, ABoxAssignedToItselfKeepsItsPredicate)
        {
            HeldPredicate<IsAbove> box(IsAbove(10));
            HeldPredicate<IsAbove>& same = box;

            box = same;
            EXPECT_TRUE(box.get()(11));
            box = std::move(same);
            EXPECT_TRUE(box.get()(11));
            EXPECT_FALSE(box.get()(10));
        }

    } // namespace
} // namespace hylix
