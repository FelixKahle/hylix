// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/rowwise_matrix.h"
#include "hylix/matrix/vector_entries.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;

        static_assert(std::same_as<RowEntries, VectorEntries<VariableId, Column>>);
        static_assert(std::same_as<RowEntriesIterator, std::ranges::iterator_t<RowEntries>>);
        static_assert(std::ranges::random_access_range<RowEntries> && std::ranges::sized_range<RowEntries>);
        static_assert(std::ranges::borrowed_range<RowEntries>);
        static_assert(std::same_as<std::ranges::range_value_t<RowEntries>, Entry<VariableId>>);
        static_assert(std::is_trivially_copyable_v<RowwiseMatrix>);
        static_assert(std::same_as<decltype(std::declval<const RowwiseMatrix&>().rows()), IdBlock<Row>>);
        static_assert(
            std::same_as<decltype(std::declval<const RowwiseMatrix&>().vector(Row{})), PositionEntries<Column>>);

        // A row is asked for by its constraint and its position alone: neither a variable nor a column names one.
        template<typename Key>
        concept RowKey = requires(const RowwiseMatrix& matrix, const Key key) { matrix[key]; };
        static_assert(RowKey<ConstraintId>);
        static_assert(!RowKey<VariableId> && !RowKey<Row> && !RowKey<Column>);

        // A model of four variables, the second removed, and three constraints, the first removed, as HiGHS holds it
        // row-wise: the constraint at row 0 is `x0 + 2 x3`, at row 1 `3 x2`.
        struct HandMatrix
        {
            std::array<std::int32_t, 3> starts = {0, 2, 3};
            std::array<std::int32_t, 3> columns = {0, 2, 1};
            std::array<double, 3> values = {1.0, 2.0, 3.0};
            // The variable at each column.
            std::vector<VariableId> variables = {VariableId{0}, VariableId{2}, VariableId{3}};
            // The row of each constraint, by id.
            std::vector<std::int32_t> row_positions = {-1, 0, 1};

            [[nodiscard]] RowwiseMatrix view() const
            {
                return RowwiseMatrix(RowwiseMatrix::Parts{
                    .starts = starts,
                    .columns = columns,
                    .values = values,
                    .variables = variables,
                    .row_positions = row_positions,
                });
            }
        };

        TEST(RowwiseMatrixTest, ReadsARowByItsConstraintAsEntriesByVariable)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();

            EXPECT_THAT(matrix[ConstraintId{1}],
                        ElementsAre(Entry<VariableId>{VariableId{0}, 1.0}, Entry<VariableId>{VariableId{3}, 2.0}));
            EXPECT_THAT(matrix[ConstraintId{2}], ElementsAre(Entry<VariableId>{VariableId{2}, 3.0}));
        }

        TEST(RowwiseMatrixTest, ReadsARowByItsPositionAsEntriesByColumn)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();

            EXPECT_THAT(matrix.vector(Row{0}),
                        ElementsAre(Entry<Column>{Column{0}, 1.0}, Entry<Column>{Column{2}, 2.0}));
            EXPECT_THAT(matrix.vector(Row{0}).positions(), ElementsAre(Column{0}, Column{2}));
            EXPECT_THAT(matrix.vector(Row{1}).values(), ElementsAre(3.0));
        }

        TEST(RowwiseMatrixTest, LendsTheThreeArraysWholeWithoutACopy)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();

            EXPECT_EQ(matrix.starts().data(), hand.starts.data());
            EXPECT_EQ(matrix.starts().size(), 3U);
            EXPECT_EQ(matrix.columns().raw().data(), hand.columns.data());
            EXPECT_THAT(matrix.columns(), ElementsAre(Column{0}, Column{2}, Column{1}));
            EXPECT_EQ(matrix.values().data(), hand.values.data());
            EXPECT_EQ(matrix.row_count(), 2U);
            EXPECT_EQ(matrix.nonzero_count(), 3U);
        }

        TEST(RowwiseMatrixTest, WalksEveryRowInTheOrderHeld)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();
            std::vector<std::size_t> lengths;
            for (const Row row : matrix.rows())
            {
                lengths.push_back(matrix.vector(row).size());
            }

            EXPECT_THAT(matrix.rows(), ElementsAre(Row{0}, Row{1}));
            EXPECT_THAT(lengths, ElementsAre(2U, 1U));
        }

        TEST(RowwiseMatrixTest, ARowRangesOverItsEntriesWithTheAlgorithms)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();
            const RowEntries row = matrix[ConstraintId{1}];

            EXPECT_EQ(std::ranges::max(row, {}, &Entry<VariableId>::value).id, VariableId{3});
            EXPECT_EQ(row.end() - row.begin(), 2);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(RowwiseMatrixDeathTest, ARemovedConstraintDies)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();

            EXPECT_DEATH(static_cast<void>(matrix[ConstraintId{0}]),
                         "called `RowwiseMatrix::operator\\[\\]` with constraint 0, which was removed");
        }

        TEST(RowwiseMatrixDeathTest, AConstraintNeverGivenDies)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();

            EXPECT_DEATH(
                static_cast<void>(matrix[ConstraintId{3}]),
                "called `RowwiseMatrix::operator\\[\\]` with constraint 3, which was never given; 3 have been");
        }

        TEST(RowwiseMatrixDeathTest, ARowPastTheLastDies)
        {
            const HandMatrix hand;
            const RowwiseMatrix matrix = hand.view();

            EXPECT_DEATH(static_cast<void>(matrix.vector(Row{2})),
                         "called `RowwiseMatrix::vector` with row 2, past the 2 rows");
        }

#endif
    } // namespace
} // namespace hylix
