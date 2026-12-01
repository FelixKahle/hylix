// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <optional>
#include <ranges>
#include <type_traits>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/repeated_index.h"

namespace hylix
{
    namespace
    {
        static_assert(std::is_trivially_copyable_v<RepeatedIndex<VariableId>>);
        static_assert(std::is_trivially_copyable_v<IndexPlace<ConstraintId>>);

        TEST(RepeatedIndexTest, IndicesEachNamedOnceHaveNone)
        {
            const std::array<VariableId, 3> indices = {VariableId{4}, VariableId{1}, VariableId{9}};
            std::vector<IndexPlace<VariableId>> scratch;

            EXPECT_EQ(first_repeated_index(indices, scratch), std::nullopt);
            EXPECT_EQ(first_repeated_index(std::array<VariableId, 0>{}, scratch), std::nullopt);
        }

        TEST(RepeatedIndexTest, GivesTheIndexWhoseSecondStandingComesFirstWithBothPlaces)
        {
            // 7 stands at 1 and 4, 2 at 2 and 3: 2 stands twice first.
            const std::array<VariableId, 6> indices = {VariableId{5}, VariableId{7}, VariableId{2},
                                                       VariableId{2}, VariableId{7}, VariableId{7}};
            std::vector<IndexPlace<VariableId>> scratch;

            const std::optional<RepeatedIndex<VariableId>> repeated = first_repeated_index(indices, scratch);

            if (!repeated.has_value())
            {
                FAIL() << "an index should stand twice";
            }
            EXPECT_EQ(repeated->index, VariableId{2});
            EXPECT_EQ(repeated->first, 2U);
            EXPECT_EQ(repeated->second, 3U);
        }

        TEST(RepeatedIndexTest, GivesTheFirstTwoStandingsOfAnIndexNamedThreeTimes)
        {
            const std::array<ConstraintId, 4> indices = {ConstraintId{3}, ConstraintId{1}, ConstraintId{3},
                                                         ConstraintId{3}};
            std::vector<IndexPlace<ConstraintId>> scratch;

            const std::optional<RepeatedIndex<ConstraintId>> repeated = first_repeated_index(indices, scratch);

            if (!repeated.has_value())
            {
                FAIL() << "an index should stand twice";
            }
            EXPECT_EQ(repeated->index, ConstraintId{3});
            EXPECT_EQ(repeated->first, 0U);
            EXPECT_EQ(repeated->second, 2U);
        }

        TEST(RepeatedIndexTest, ReadsTheIndicesOfAnyRandomAccessRange)
        {
            const std::vector<Entry<ConstraintId>> entries = {{ConstraintId{0}, 1.0}, {ConstraintId{0}, 2.0}};
            std::vector<IndexPlace<ConstraintId>> scratch;

            const std::optional<RepeatedIndex<ConstraintId>> repeated =
                first_repeated_index(entries | std::views::transform(&Entry<ConstraintId>::id), scratch);

            if (!repeated.has_value())
            {
                FAIL() << "an index should stand twice";
            }
            EXPECT_EQ(repeated->second, 1U);
        }
    } // namespace
} // namespace hylix
