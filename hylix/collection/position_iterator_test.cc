// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/collection/position_iterator.h"
#include "hylix/foundation/attributes.h"

namespace hylix
{
    // The readers below each break one clause of `PositionReader`. Their members are declared and not defined: only
    // the concept asks for them. They stand outside the anonymous namespace, where a member that is declared and never
    // used is no warning.

    // Reads a reference, which is no value.
    struct ReferenceReader
    {
        [[nodiscard]] const std::size_t& read(std::size_t position) const;
    };

    // Cannot be made by default, as an iterator can.
    struct UnmadeReader
    {
        explicit UnmadeReader(std::size_t base);
        [[nodiscard]] std::size_t read(std::size_t position) const;
    };

    namespace
    {

        // Reads ten times the position, plus a base it holds.
        struct TimesTenReader
        {
            std::size_t base = 0;

            [[nodiscard]] std::size_t read(const std::size_t position) const
            {
                return base + 10 * position;
            }
        };

        using Iterator = PositionIterator<TimesTenReader>;

        static_assert(PositionReader<TimesTenReader>);
        static_assert(!PositionReader<ReferenceReader> && !PositionReader<UnmadeReader>);
        static_assert(std::random_access_iterator<Iterator>);
        static_assert(std::same_as<std::iter_value_t<Iterator>, std::size_t>);
        static_assert(std::same_as<std::iter_reference_t<Iterator>, std::size_t>);
        static_assert(std::same_as<std::iter_difference_t<Iterator>, std::ptrdiff_t>);
        static_assert(std::sized_sentinel_for<Iterator, Iterator>);

        TEST(PositionIteratorTest, AnIteratorReadsAtItsPosition)
        {
            const Iterator iterator(TimesTenReader{.base = 3}, 2);

            EXPECT_EQ(*iterator, std::size_t{23});
            EXPECT_EQ(iterator[1], std::size_t{33});
            EXPECT_EQ(iterator[-2], std::size_t{3});
        }

        TEST(PositionIteratorTest, TheIteratorMovesByAnyDistanceEitherWay)
        {
            const Iterator begin(TimesTenReader{}, 0);
            const Iterator end(TimesTenReader{}, 10);

            EXPECT_EQ(*(begin + 3), std::size_t{30});
            EXPECT_EQ(*(3 + begin), std::size_t{30});
            EXPECT_EQ(*(end - 1), std::size_t{90});
            EXPECT_EQ(end - begin, 10);
            EXPECT_EQ(begin - end, -10);
            EXPECT_EQ(*((end - 2) + -5), std::size_t{30});
            EXPECT_EQ(*((begin + 2) - -5), std::size_t{70});
            EXPECT_LT(begin, end);
            EXPECT_GT(end, begin);
            EXPECT_LE(begin, begin);

            Iterator moving = begin;
            EXPECT_EQ(*++moving, std::size_t{10});
            EXPECT_EQ(*moving++, std::size_t{10});
            EXPECT_EQ(*moving, std::size_t{20});
            EXPECT_EQ(*--moving, std::size_t{10});
            EXPECT_EQ(*moving--, std::size_t{10});
            EXPECT_EQ(moving, begin);
            moving += 6;
            EXPECT_EQ(*moving, std::size_t{60});
            moving -= 4;
            EXPECT_EQ(*moving, std::size_t{20});
        }

        TEST(PositionIteratorTest, IteratorsCompareByTheirPositions)
        {
            EXPECT_EQ(Iterator(TimesTenReader{}, 4), Iterator(TimesTenReader{}, 4));
            EXPECT_NE(Iterator(TimesTenReader{}, 4), Iterator(TimesTenReader{}, 5));
            EXPECT_EQ(Iterator(), Iterator(TimesTenReader{}, 0));
            EXPECT_EQ(*Iterator(), std::size_t{0});
        }

        TEST(PositionIteratorTest, ADistanceIsRepresentableWithinTheLargestDifference)
        {
            constexpr std::size_t kLargest = std::numeric_limits<std::size_t>::max();
            constexpr auto kLargestDifference = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());

            EXPECT_TRUE(is_distance_representable(7, 3));
            EXPECT_TRUE(is_distance_representable(3, 7));
            EXPECT_TRUE(is_distance_representable(kLargestDifference, 0));
            EXPECT_FALSE(is_distance_representable(kLargestDifference + 1, 0));
            EXPECT_FALSE(is_distance_representable(0, kLargest));
            EXPECT_EQ(signed_distance(7, 3), 4);
            EXPECT_EQ(signed_distance(3, 7), -4);
            EXPECT_EQ(signed_distance(kLargest, kLargest - 5), 5);
        }

        TEST(PositionIteratorTest, AStepIsWithinAWalkWhereItReachesNoFurtherThanItsEnd)
        {
            EXPECT_TRUE(is_step_within(2, 3, 5));
            EXPECT_FALSE(is_step_within(2, 4, 5));
            EXPECT_TRUE(is_step_within(2, -2, 5));
            EXPECT_FALSE(is_step_within(2, -3, 5));
            EXPECT_FALSE(is_step_within(0, std::numeric_limits<std::ptrdiff_t>::min(), 5));
            EXPECT_TRUE(is_step_within(0, 0, 0));
            EXPECT_TRUE(is_step_back_within(2, 2, 5));
            EXPECT_FALSE(is_step_back_within(2, 3, 5));
            EXPECT_TRUE(is_step_back_within(2, -3, 5));
            EXPECT_FALSE(is_step_back_within(2, -4, 5));
            EXPECT_FALSE(is_step_back_within(5, std::numeric_limits<std::ptrdiff_t>::min(), 5));
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(PositionIteratorDeathTest, ADistanceADifferenceTypeDoesNotHoldEndsTheProgram)
        {
            const Iterator low(TimesTenReader{}, 0);
            const Iterator high(TimesTenReader{}, std::numeric_limits<std::size_t>::max());

            EXPECT_DEATH(static_cast<void>(high - low),
                         absl::StrCat("called `PositionIterator::operator-` with iterators at the positions ",
                                      std::numeric_limits<std::size_t>::max(), " and 0"));
        }

        TEST(PositionIteratorDeathTest, ASignedDistanceTooLargeEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(signed_distance(std::numeric_limits<std::size_t>::max(), 0)),
                         absl::StrCat("called `signed_distance` with the positions ",
                                      std::numeric_limits<std::size_t>::max(),
                                      " and 0, whose distance a std::ptrdiff_t does not hold"));
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
