// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/backend/position_table.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        using ColumnTable = PositionTable<VariableId, Column>;

        // A table of `count` ids, added one block at a time as `blocks` says.
        ColumnTable table_of(const std::vector<std::size_t>& blocks)
        {
            ColumnTable table;
            for (const std::size_t block : blocks)
            {
                table.add(block);
            }
            return table;
        }

        // The position of every id the table has given, as a number, and -1 for a removed one.
        std::vector<std::int64_t> positions_of(const ColumnTable& table)
        {
            std::vector<std::int64_t> positions;
            for (std::size_t value = 0; value < table.given_count(); ++value)
            {
                const VariableId id{value};
                positions.push_back(table.is_live(id) ? static_cast<std::int64_t>(table.position_of(id).value()) : -1);
            }
            return positions;
        }

        // The ids at the positions, as numbers.
        std::vector<std::size_t> ids_of(const ColumnTable& table)
        {
            std::vector<std::size_t> ids;
            for (const VariableId id : table.ids())
            {
                ids.push_back(id.value());
            }
            return ids;
        }

        TEST(PositionTableTest, ANewTableHasGivenNothing)
        {
            const ColumnTable table;

            EXPECT_EQ(table.given_count(), 0);
            EXPECT_EQ(table.live_count(), 0);
            EXPECT_THAT(table.ids(), IsEmpty());
            EXPECT_FALSE(table.is_live(VariableId{0}));
            EXPECT_FALSE(table.is_live(VariableId{}));
        }

        TEST(PositionTableTest, AddingGivesTheNextIdsAtTheNextPositions)
        {
            ColumnTable table;

            const IdBlock<VariableId> first = table.add(2);
            const IdBlock<VariableId> second = table.add(3);

            EXPECT_EQ(first.first(), VariableId{0});
            EXPECT_EQ(first.size(), 2);
            EXPECT_EQ(second.first(), VariableId{2});
            EXPECT_EQ(second.size(), 3);
            EXPECT_EQ(table.given_count(), 5);
            EXPECT_EQ(table.live_count(), 5);
            EXPECT_THAT(positions_of(table), ElementsAre(0, 1, 2, 3, 4));
            EXPECT_THAT(ids_of(table), ElementsAre(0, 1, 2, 3, 4));
            EXPECT_EQ(table.id_at(Column{3}), VariableId{3});
        }

        // The column of positions by id, lent as it is held: a position per id given, and -1 for a removed one.
        TEST(PositionTableTest, ThePositionsByIdAreLentAsHeld)
        {
            ColumnTable table = table_of({4});
            const std::array<std::int32_t, 4> answer = {0, -1, 1, 2};
            table.remove(answer);

            EXPECT_THAT(table.positions(), ElementsAre(0, -1, 1, 2));
            EXPECT_THAT(ColumnTable().positions(), IsEmpty());
        }

        TEST(PositionTableTest, AddingNothingGivesAnEmptyBlockAtTheNextId)
        {
            ColumnTable table = table_of({4});

            const IdBlock<VariableId> block = table.add(0);

            EXPECT_EQ(block.first(), VariableId{4});
            EXPECT_TRUE(block.empty());
            EXPECT_EQ(table.given_count(), 4);
        }

        TEST(PositionTableTest, RemovingTheFirstMovesEverySurvivorDownByOne)
        {
            ColumnTable table = table_of({4});
            const std::array<std::int32_t, 4> answer = {-1, 0, 1, 2};

            table.remove(answer);

            EXPECT_EQ(table.given_count(), 4);
            EXPECT_EQ(table.live_count(), 3);
            EXPECT_THAT(positions_of(table), ElementsAre(-1, 0, 1, 2));
            EXPECT_THAT(ids_of(table), ElementsAre(1, 2, 3));
            EXPECT_FALSE(table.is_live(VariableId{0}));
            EXPECT_TRUE(table.is_live(VariableId{1}));
        }

        TEST(PositionTableTest, RemovingTheLastMovesNoSurvivor)
        {
            ColumnTable table = table_of({4});
            const std::array<std::int32_t, 4> answer = {0, 1, 2, -1};

            table.remove(answer);

            EXPECT_THAT(positions_of(table), ElementsAre(0, 1, 2, -1));
            EXPECT_THAT(ids_of(table), ElementsAre(0, 1, 2));
        }

        TEST(PositionTableTest, RemovingSeveralMovesEachSurvivorToWhereTheAnswerSays)
        {
            ColumnTable table = table_of({3, 3});
            const std::array<std::int32_t, 6> answer = {0, -1, 1, -1, -1, 2};

            table.remove(answer);

            EXPECT_EQ(table.live_count(), 3);
            EXPECT_THAT(positions_of(table), ElementsAre(0, -1, 1, -1, -1, 2));
            EXPECT_THAT(ids_of(table), ElementsAre(0, 2, 5));
            EXPECT_EQ(table.position_of(VariableId{5}), Column{2});
            EXPECT_EQ(table.id_at(Column{1}), VariableId{2});
        }

        TEST(PositionTableTest, RemovingAllLeavesNoLiveIdAndKeepsEverySlot)
        {
            ColumnTable table = table_of({3});
            const std::array<std::int32_t, 3> answer = {-1, -1, -1};

            table.remove(answer);

            EXPECT_EQ(table.given_count(), 3);
            EXPECT_EQ(table.live_count(), 0);
            EXPECT_THAT(positions_of(table), ElementsAre(-1, -1, -1));
            EXPECT_THAT(table.ids(), IsEmpty());
        }

        TEST(PositionTableTest, RemovalsInTurnCompose)
        {
            ColumnTable table = table_of({5});
            const std::array<std::int32_t, 5> first_answer = {0, -1, 1, 2, 3};
            table.remove(first_answer);
            const std::array<std::int32_t, 4> second_answer = {-1, 0, -1, 1};

            table.remove(second_answer);

            EXPECT_THAT(positions_of(table), ElementsAre(-1, -1, 0, -1, 1));
            EXPECT_THAT(ids_of(table), ElementsAre(2, 4));
        }

        TEST(PositionTableTest, AddingAfterRemovingGivesAFreshIdAtTheNextLivePosition)
        {
            ColumnTable table = table_of({3});
            const std::array<std::int32_t, 3> answer = {0, -1, 1};
            table.remove(answer);

            const IdBlock<VariableId> block = table.add(1);

            EXPECT_EQ(block.first(), VariableId{3});
            EXPECT_EQ(table.position_of(VariableId{3}), Column{2});
            EXPECT_THAT(ids_of(table), ElementsAre(0, 2, 3));
            EXPECT_FALSE(table.is_live(VariableId{1}));
        }

        TEST(PositionTableTest, AnIdNeverGivenIsNotLive)
        {
            const ColumnTable table = table_of({2});

            EXPECT_FALSE(table.is_live(VariableId{2}));
            EXPECT_FALSE(table.is_live(VariableId{}));
        }

#if HYLIX_ASSERTIONS_ON

        TEST(PositionTableDeathTest, ThePositionOfAnIdNeverGivenDies)
        {
            const ColumnTable table = table_of({2});

            EXPECT_DEATH(static_cast<void>(table.position_of(VariableId{2})),
                         "called `PositionTable::position_of` with variable 2, which was never given; 2 have been");
            EXPECT_DEATH(static_cast<void>(table.position_of(VariableId{})),
                         "called `PositionTable::position_of` with no variable, which was never given; 2 have been");
        }

        TEST(PositionTableDeathTest, ThePositionOfARemovedIdDies)
        {
            ColumnTable table = table_of({2});
            const std::array<std::int32_t, 2> answer = {-1, 0};
            table.remove(answer);

            EXPECT_DEATH(static_cast<void>(table.position_of(VariableId{0})),
                         "called `PositionTable::position_of` with variable 0, which was removed");
        }

        TEST(PositionTableDeathTest, TheIdAtAPositionPastTheLiveOnesDies)
        {
            const ColumnTable table = table_of({2});

            EXPECT_DEATH(static_cast<void>(table.id_at(Column{2})),
                         "called `PositionTable::id_at` with column 2, past the 2 live positions");
        }

        TEST(PositionTableDeathTest, AnAnswerOfAnotherSizeDies)
        {
            ColumnTable table = table_of({2});
            const std::array<std::int32_t, 3> answer = {0, 1, 2};

            EXPECT_DEATH(table.remove(answer),
                         "called `PositionTable::remove` with an answer for 3 positions, where 2 are live");
        }

        TEST(PositionTableDeathTest, AnAnswerThatMovesASurvivorElsewhereDies)
        {
            ColumnTable table = table_of({3});
            const std::array<std::int32_t, 3> untouched = {0, 0, 0};

            EXPECT_DEATH(table.remove(untouched),
                         "called `PositionTable::remove` with the new position 0 for the "
                         "position 1, where 1 survivors stand before it");
        }

        TEST(PositionTableDeathTest, AddingPastTheLargestCountDies)
        {
            ColumnTable table;

            EXPECT_DEATH(table.add(std::size_t{1} << 31U),
                         "called `PositionTable::add` with 2147483648 ids, which take the count of ids given from 0 "
                         "past 2147483646");
        }

#endif

    } // namespace
} // namespace hylix
