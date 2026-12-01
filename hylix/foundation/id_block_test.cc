// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <ranges>
#include <type_traits>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        static_assert(std::random_access_iterator<IdBlockIterator<VariableId>>);
        static_assert(std::same_as<std::iter_value_t<IdBlockIterator<VariableId>>, VariableId>);
        static_assert(std::same_as<std::iter_reference_t<IdBlockIterator<VariableId>>, VariableId>);
        static_assert(std::same_as<std::iter_difference_t<IdBlockIterator<VariableId>>, std::ptrdiff_t>);
        static_assert(std::ranges::random_access_range<IdBlock<ConstraintId>>);
        static_assert(std::ranges::sized_range<IdBlock<ConstraintId>>);
        static_assert(std::ranges::borrowed_range<IdBlock<ConstraintId>>);
        static_assert(std::ranges::view<IdBlock<ConstraintId>>);
        static_assert(std::same_as<std::ranges::range_value_t<IdBlock<ConstraintId>>, ConstraintId>);

        // A block of one index space gives ids of that space alone, and takes no other.
        static_assert(!std::is_convertible_v<std::ranges::range_value_t<IdBlock<VariableId>>, ConstraintId>);

        // Whether `block.contains(id)` is an expression. It is asked through a concept, since outside a template a
        // requirement that cannot be met is an error and not an answer.
        template<typename Block, typename I>
        concept AskedForContains = requires(const Block& block, const I& id) { block.contains(id); };

        static_assert(AskedForContains<IdBlock<VariableId>, VariableId>);
        static_assert(!AskedForContains<IdBlock<VariableId>, ConstraintId>);
        static_assert(!AskedForContains<IdBlock<VariableId>, std::size_t>);

        // Whether `IdBlock<I>` is a type at all.
        template<typename I>
        concept BlockOf = requires { typename IdBlock<I>; };

        static_assert(BlockOf<VariableId>);
        static_assert(!BlockOf<std::size_t>);
        static_assert(!BlockOf<int>);

        static_assert(IdBlock<VariableId>(VariableId{4}, 3)[2] == VariableId{6});
        static_assert(IdBlock<VariableId>(VariableId{4}, 3).size() == 3);

        TEST(IdBlockTest, ABlockIsItsIdsInOrder)
        {
            const IdBlock<VariableId> block(VariableId{4}, 3);

            EXPECT_THAT(block, ElementsAre(VariableId{4}, VariableId{5}, VariableId{6}));
            EXPECT_EQ(block.first(), VariableId{4});
            EXPECT_EQ(block.size(), std::size_t{3});
            EXPECT_EQ(std::ranges::size(block), std::size_t{3});
            EXPECT_FALSE(block.empty());
            EXPECT_EQ(block.front(), VariableId{4});
            EXPECT_EQ(block.back(), VariableId{6});
        }

        TEST(IdBlockTest, AnEmptyBlockMayStartAtTheDefaultId)
        {
            const IdBlock<VariableId> block(VariableId{}, 0);

            EXPECT_TRUE(block.empty());
            EXPECT_FALSE(block.contains(VariableId{}));
        }

        TEST(IdBlockTest, AnEmptyBlockHasNoId)
        {
            const IdBlock<ConstraintId> block(ConstraintId{9}, 0);

            EXPECT_THAT(block, IsEmpty());
            EXPECT_TRUE(block.empty());
            EXPECT_EQ(block.size(), std::size_t{0});
            EXPECT_EQ(block.begin(), block.end());
            EXPECT_EQ(block.first(), ConstraintId{9});
        }

        TEST(IdBlockTest, TheIdAtAPositionIsTheFirstIdMovedOnBy)
        {
            const IdBlock<ConstraintId> block(ConstraintId{10}, 5);

            EXPECT_EQ(block[0], ConstraintId{10});
            EXPECT_EQ(block[3], ConstraintId{13});
            EXPECT_EQ(block[4], ConstraintId{14});
        }

        TEST(IdBlockTest, ABlockContainsExactlyItsIds)
        {
            const IdBlock<VariableId> block(VariableId{4}, 3);

            EXPECT_FALSE(block.contains(VariableId{3}));
            EXPECT_TRUE(block.contains(VariableId{4}));
            EXPECT_TRUE(block.contains(VariableId{6}));
            EXPECT_FALSE(block.contains(VariableId{7}));
            EXPECT_FALSE(block.contains(VariableId{0}));
            EXPECT_FALSE(block.contains(VariableId{std::numeric_limits<std::size_t>::max() - 1}));

            const IdBlock<VariableId> empty(VariableId{4}, 0);
            EXPECT_FALSE(empty.contains(VariableId{4}));
        }

        TEST(IdBlockTest, ABlockMayEndAtTheLargestValue)
        {
            constexpr std::size_t kLargest = std::numeric_limits<std::size_t>::max();
            const IdBlock<VariableId> block(VariableId{kLargest - 2}, 2);

            EXPECT_THAT(block, ElementsAre(VariableId{kLargest - 2}, VariableId{kLargest - 1}));
            EXPECT_TRUE(block.contains(VariableId{kLargest - 1}));
            EXPECT_FALSE(block.contains(VariableId{}));
            EXPECT_EQ(std::ranges::distance(block.begin(), block.end()), 2);
        }

        TEST(IdBlockTest, TheIteratorMovesByAnyDistanceEitherWay)
        {
            const IdBlock<VariableId> block(VariableId{100}, 10);
            const IdBlockIterator<VariableId> begin = block.begin();
            const IdBlockIterator<VariableId> end = block.end();

            EXPECT_EQ(*begin, VariableId{100});
            EXPECT_EQ(*(begin + 3), VariableId{103});
            EXPECT_EQ(*(3 + begin), VariableId{103});
            EXPECT_EQ(*(end - 1), VariableId{109});
            EXPECT_EQ(begin[7], VariableId{107});
            EXPECT_EQ(end - begin, 10);
            EXPECT_EQ(begin - end, -10);
            EXPECT_EQ((begin + 4) - (begin + 7), -3);
            EXPECT_EQ(*((end - 2) + -5), VariableId{103});
            EXPECT_EQ(*((begin + 2) - -5), VariableId{107});
            EXPECT_LT(begin, end);
            EXPECT_GT(end, begin);
            EXPECT_LE(begin, begin);

            IdBlockIterator<VariableId> moving = begin;
            EXPECT_EQ(*++moving, VariableId{101});
            EXPECT_EQ(*moving++, VariableId{101});
            EXPECT_EQ(*moving, VariableId{102});
            EXPECT_EQ(*--moving, VariableId{101});
            EXPECT_EQ(*moving--, VariableId{101});
            EXPECT_EQ(moving, begin);
            moving += 6;
            EXPECT_EQ(*moving, VariableId{106});
            moving -= 4;
            EXPECT_EQ(*moving, VariableId{102});
        }

        TEST(IdBlockTest, ADefaultIteratorEqualsAnother)
        {
            EXPECT_EQ(IdBlockIterator<VariableId>(), IdBlockIterator<VariableId>());
            // It stands at the value 0.
            EXPECT_EQ(*IdBlockIterator<VariableId>(), VariableId{0});
        }

        TEST(IdBlockTest, TheStandardAlgorithmsTakeABlock)
        {
            const IdBlock<ConstraintId> block(ConstraintId{20}, 6);

            EXPECT_EQ(std::ranges::find(block, ConstraintId{23}) - block.begin(), 3);
            EXPECT_TRUE(std::ranges::binary_search(block, ConstraintId{25}));
            EXPECT_FALSE(std::ranges::binary_search(block, ConstraintId{26}));
            EXPECT_THAT(block | std::views::reverse | std::views::take(2),
                        ElementsAre(ConstraintId{25}, ConstraintId{24}));

            std::vector<std::size_t> values;
            for (const ConstraintId constraint : block | std::views::drop(4))
            {
                values.push_back(constraint.value());
            }
            EXPECT_THAT(values, ElementsAre(24, 25));
        }

        TEST(IdBlockTest, AnIteratorOutlivesTheBlockThatLentIt)
        {
            // A borrowed range: an iterator of a block that has ended is still an iterator of the same ids.
            const auto found = std::ranges::find(IdBlock<VariableId>(VariableId{0}, 8), VariableId{5});

            EXPECT_EQ(*found, VariableId{5});
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(IdBlockDeathTest, APositionPastTheBlockEndsTheProgram)
        {
            const IdBlock<VariableId> block(VariableId{4}, 3);

            EXPECT_DEATH(static_cast<void>(block[3]), "called `IdBlock::operator\\[\\]` with position 3, .*size 3");
        }

        TEST(IdBlockDeathTest, APositionInAnEmptyBlockEndsTheProgram)
        {
            const IdBlock<VariableId> block(VariableId{4}, 0);

            EXPECT_DEATH(static_cast<void>(block[0]), "called `IdBlock::operator\\[\\]` with position 0, .*size 0");
        }

        TEST(IdBlockDeathTest, ABlockOfIdsFromTheIdThatNamesNothingEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(IdBlock<VariableId>(VariableId{}, 2)),
                         "called `IdBlock::IdBlock` with no variable and size 2, which has no first id");
        }

        TEST(IdBlockDeathTest, TheFrontOfAnEmptyBlockEndsTheProgram)
        {
            const IdBlock<VariableId> block(VariableId{4}, 0);

            EXPECT_DEATH(static_cast<void>(block.front()),
                         "called `IdBlock::front` on an empty block, which starts at variable 4");
        }

        TEST(IdBlockDeathTest, TheBackOfAnEmptyBlockEndsTheProgram)
        {
            const IdBlock<ConstraintId> block(ConstraintId{0}, 0);

            EXPECT_DEATH(static_cast<void>(block.back()),
                         "called `IdBlock::back` on an empty block, which starts at constraint 0");
        }

        TEST(IdBlockDeathTest, ABlockThatRunsPastTheLargestValueEndsTheProgram)
        {
            constexpr std::size_t kLargest = std::numeric_limits<std::size_t>::max();

            EXPECT_DEATH(
                static_cast<void>(IdBlock<VariableId>(VariableId{kLargest - 1}, 2)),
                absl::StrCat("called `IdBlock::IdBlock` with a first id of value ", kLargest - 1, " and size 2"));
        }

        TEST(IdBlockDeathTest, ADistanceADifferenceTypeDoesNotHoldEndsTheProgram)
        {
            const IdBlockIterator<VariableId> low(VariableId{0});
            const IdBlockIterator<VariableId> high(VariableId{std::numeric_limits<std::size_t>::max() - 1});

            EXPECT_DEATH(static_cast<void>(high - low),
                         absl::StrCat("called `IdBlockIterator::operator-` with iterators at the values ",
                                      std::numeric_limits<std::size_t>::max() - 1, " and 0"));
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
