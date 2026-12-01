// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <concepts>
#include <cstdint>
#include <ranges>
#include <type_traits>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/vector_entries.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;

        static_assert(std::ranges::random_access_range<PositionEntries<Column>>);
        static_assert(std::ranges::sized_range<PositionEntries<Column>>);
        static_assert(std::ranges::borrowed_range<PositionEntries<Column>>);
        static_assert(std::ranges::view<PositionEntries<Row>>);
        static_assert(std::same_as<std::ranges::range_value_t<PositionEntries<Row>>, Entry<Row>>);
        static_assert(std::same_as<std::ranges::iterator_t<PositionEntries<Row>>, PositionEntriesIterator<Row>>);

        static_assert(std::ranges::random_access_range<VectorEntries<VariableId, Column>>);
        static_assert(std::ranges::sized_range<VectorEntries<VariableId, Column>>);
        static_assert(std::ranges::borrowed_range<VectorEntries<VariableId, Column>>);
        static_assert(std::ranges::view<VectorEntries<ConstraintId, Row>>);
        static_assert(std::same_as<std::ranges::range_value_t<VectorEntries<ConstraintId, Row>>, Entry<ConstraintId>>);
        static_assert(std::same_as<std::ranges::iterator_t<VectorEntries<ConstraintId, Row>>,
                                   VectorEntriesIterator<ConstraintId, Row>>);

        // The entries by position and those by id are of two types: neither is taken for the other.
        static_assert(!std::is_convertible_v<PositionEntries<Column>, VectorEntries<VariableId, Column>>);
        static_assert(!std::is_convertible_v<VectorEntries<VariableId, Column>, PositionEntries<Column>>);

        TEST(PositionEntriesTest, ReadsEachEntryAsAPositionAndAValue)
        {
            const std::array<std::int32_t, 2> columns = {3, 1};
            const std::array<double, 2> values = {2.0, -1.0};
            const PositionEntries<Column> entries(columns, values);

            EXPECT_EQ(entries.size(), 2U);
            EXPECT_THAT(entries, ElementsAre(Entry<Column>{Column{3}, 2.0}, Entry<Column>{Column{1}, -1.0}));
            EXPECT_EQ(entries[1], (Entry<Column>{Column{1}, -1.0}));
            EXPECT_THAT(entries.positions(), ElementsAre(Column{3}, Column{1}));
            EXPECT_EQ(entries.values().data(), values.data());
        }

        TEST(PositionEntriesTest, ADefaultViewIsEmpty)
        {
            const PositionEntries<Row> entries;

            EXPECT_TRUE(entries.empty());
        }

        TEST(VectorEntriesTest, ReadsEachEntryByTheIdAtItsPosition)
        {
            const std::array<std::int32_t, 3> columns = {2, 0, 1};
            const std::array<double, 3> values = {1.0, 2.0, 3.0};
            // The variable at each column: ids and positions differ, as after a removal.
            const std::vector<VariableId> variables = {VariableId{5}, VariableId{7}, VariableId{9}};
            const VectorEntries<VariableId, Column> entries(PositionEntries<Column>(columns, values), variables);

            EXPECT_EQ(entries.size(), 3U);
            EXPECT_THAT(entries,
                        ElementsAre(Entry<VariableId>{VariableId{9}, 1.0}, Entry<VariableId>{VariableId{5}, 2.0},
                                    Entry<VariableId>{VariableId{7}, 3.0}));
            EXPECT_EQ(entries[2], (Entry<VariableId>{VariableId{7}, 3.0}));
        }

        TEST(VectorEntriesTest, AnIteratorOutlivesTheViewThatLentIt)
        {
            const std::array<std::int32_t, 2> rows = {1, 0};
            const std::array<double, 2> values = {4.0, 5.0};
            const std::vector<ConstraintId> constraints = {ConstraintId{10}, ConstraintId{11}};
            VectorEntriesIterator<ConstraintId, Row> iterator;
            {
                const VectorEntries<ConstraintId, Row> entries(PositionEntries<Row>(rows, values), constraints);
                iterator = entries.begin() + 1;
            }

            EXPECT_EQ(*iterator, (Entry<ConstraintId>{ConstraintId{10}, 5.0}));
        }

#if HYLIX_ASSERTIONS_ON

        TEST(PositionEntriesDeathTest, PositionsAndValuesOfDifferentLengthsDie)
        {
            const std::array<std::int32_t, 2> columns = {0, 1};
            const std::array<double, 1> values = {1.0};

            EXPECT_DEATH(static_cast<void>(PositionEntries<Column>(columns, values)),
                         "called `PositionEntries::PositionEntries` with 2 positions and 1 values");
        }

        TEST(PositionEntriesDeathTest, ReadingPastTheLastDies)
        {
            const std::array<std::int32_t, 1> columns = {0};
            const std::array<double, 1> values = {1.0};
            const PositionEntries<Column> entries(columns, values);

            EXPECT_DEATH(static_cast<void>(entries[1]),
                         "called `PositionEntries::operator\\[\\]` with the entry 1, past the 1 of the vector");
        }

        TEST(VectorEntriesDeathTest, ReadingPastTheLastDies)
        {
            const std::array<std::int32_t, 1> columns = {0};
            const std::array<double, 1> values = {1.0};
            const std::vector<VariableId> variables = {VariableId{0}};
            const VectorEntries<VariableId, Column> entries(PositionEntries<Column>(columns, values), variables);

            EXPECT_DEATH(static_cast<void>(entries[1]),
                         "called `VectorEntries::operator\\[\\]` with the entry 1, past the 1 of the vector");
        }

        TEST(VectorEntriesDeathTest, AnIndexPastTheTableOfIdsDies)
        {
            const std::array<std::int32_t, 1> columns = {3};
            const std::array<double, 1> values = {1.0};
            const std::vector<VariableId> variables = {VariableId{0}, VariableId{1}};
            const VectorEntries<VariableId, Column> entries(PositionEntries<Column>(columns, values), variables);

            EXPECT_DEATH(static_cast<void>(entries[0]),
                         "column 3 of an entry should be one of the 2 live positions of the model");
        }

#endif
    } // namespace
} // namespace hylix
