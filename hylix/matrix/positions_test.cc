// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <array>
#include <concepts>
#include <cstdint>
#include <format>
#include <iterator>
#include <ranges>
#include <span>
#include <sstream>
#include <type_traits>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    namespace
    {

        // A position is an id of its own space: a row is no column, and neither is an id of a constraint or of a
        // variable, either way.
        template<typename A, typename B>
        concept Interchangeable = std::convertible_to<A, B> || std::constructible_from<A, B> ||
            requires(const A& first, const B& second) { first == second; };

        static_assert(Index<Row> && Index<Column>);
        static_assert(!Interchangeable<Row, Column> && !Interchangeable<Column, Row>);
        static_assert(!Interchangeable<Row, ConstraintId> && !Interchangeable<ConstraintId, Row>);
        static_assert(!Interchangeable<Column, VariableId> && !Interchangeable<VariableId, Column>);
        static_assert(std::is_trivially_copyable_v<Row> && std::is_trivially_copyable_v<Column>);

        TEST(PositionsTest, ARowPrintsAsRowAndItsValue)
        {
            std::ostringstream stream;
            stream << Row{3};

            EXPECT_EQ(absl::StrCat(Row{3}), "row 3");
            EXPECT_EQ(std::format("{}", Row{3}), "row 3");
            EXPECT_EQ(stream.str(), "row 3");
            EXPECT_EQ(absl::StrCat(Row{}), "no row");
        }

        TEST(PositionsTest, AColumnPrintsAsColumnAndItsValue)
        {
            std::ostringstream stream;
            stream << Column{7};

            EXPECT_EQ(absl::StrCat(Column{7}), "column 7");
            EXPECT_EQ(std::format("{}", Column{7}), "column 7");
            EXPECT_EQ(stream.str(), "column 7");
            EXPECT_EQ(absl::StrCat(Column{}), "no column");
        }

        using ::testing::ElementsAre;

        static_assert(std::ranges::random_access_range<PositionColumn<Column>>);
        static_assert(std::ranges::sized_range<PositionColumn<Column>>);
        static_assert(std::ranges::borrowed_range<PositionColumn<Column>>);
        static_assert(std::ranges::view<PositionColumn<Row>>);
        static_assert(std::same_as<std::ranges::range_value_t<PositionColumn<Row>>, Row>);
        static_assert(std::same_as<std::ranges::iterator_t<PositionColumn<Row>>, PositionColumnIterator<Row>>);
        static_assert(std::is_trivially_copyable_v<PositionColumn<Column>>);

        TEST(PositionColumnTest, ReadsEachIndexAsAPosition)
        {
            const std::array<std::int32_t, 3> indices = {4, 0, 2};
            const PositionColumn<Column> columns(indices);

            EXPECT_EQ(columns.size(), 3U);
            EXPECT_EQ(columns[0], Column{4});
            EXPECT_EQ(columns[2], Column{2});
            EXPECT_THAT(columns, ElementsAre(Column{4}, Column{0}, Column{2}));
        }

        TEST(PositionColumnTest, LendsTheArrayItReads)
        {
            const std::array<std::int32_t, 2> indices = {1, 5};
            const PositionColumn<Row> rows(indices);

            EXPECT_EQ(rows.raw().data(), indices.data());
            EXPECT_EQ(rows.raw().size(), 2U);
        }

        TEST(PositionColumnTest, AnIteratorOutlivesTheColumnThatLentIt)
        {
            const std::vector<std::int32_t> indices = {7, 8, 9};
            PositionColumnIterator<Row> iterator;
            {
                const PositionColumn<Row> rows(indices);
                iterator = std::ranges::next(rows.begin(), 2);
            }

            EXPECT_EQ(*iterator, Row{9});
            EXPECT_EQ(iterator[-2], Row{7});
        }

        TEST(PositionColumnTest, IsSearchedByTheRangesAlgorithms)
        {
            const std::array<std::int32_t, 4> indices = {3, 1, 4, 1};
            const PositionColumn<Column> columns(indices);

            EXPECT_EQ(std::ranges::count(columns, Column{1}), 2);
            EXPECT_EQ(*std::ranges::max_element(columns), Column{4});
        }

        TEST(PositionColumnTest, ADefaultColumnIsEmpty)
        {
            const PositionColumn<Column> columns;

            EXPECT_TRUE(columns.empty());
            EXPECT_EQ(columns.begin(), columns.end());
        }

#if HYLIX_ASSERTIONS_ON

        TEST(PositionColumnDeathTest, ReadingPastTheLastDies)
        {
            const std::array<std::int32_t, 2> indices = {0, 1};
            const PositionColumn<Column> columns(indices);

            EXPECT_DEATH(static_cast<void>(columns[2]),
                         "called `PositionColumn::operator\\[\\]` with the entry 2, past the 2 of the column");
        }

        TEST(PositionColumnDeathTest, ReadingANegativeIndexDies)
        {
            const std::array<std::int32_t, 2> indices = {0, -1};
            const PositionColumn<Row> rows(indices);

            EXPECT_DEATH(static_cast<void>(rows.begin()[1]),
                         "the index -1 at entry 1 of a column of highs should be a position, not negative");
        }

#endif
    } // namespace
} // namespace hylix
