// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <concepts>
#include <cstdint>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/columnwise_matrix.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/vector_entries.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;

        static_assert(std::same_as<ColumnEntries, VectorEntries<ConstraintId, Row>>);
        static_assert(std::same_as<ColumnEntriesIterator, std::ranges::iterator_t<ColumnEntries>>);
        static_assert(std::ranges::random_access_range<ColumnEntries> && std::ranges::sized_range<ColumnEntries>);
        static_assert(std::ranges::borrowed_range<ColumnEntries>);
        static_assert(std::same_as<std::ranges::range_value_t<ColumnEntries>, Entry<ConstraintId>>);
        static_assert(std::is_trivially_copyable_v<ColumnwiseMatrix>);
        static_assert(std::same_as<decltype(std::declval<const ColumnwiseMatrix&>().columns()), IdBlock<Column>>);
        static_assert(
            std::same_as<decltype(std::declval<const ColumnwiseMatrix&>().vector(Column{})), PositionEntries<Row>>);

        // A column is asked for by its variable, as a handle or an id, and its position alone.
        template<typename Key>
        concept ColumnKey = requires(const ColumnwiseMatrix& matrix, const Key key) { matrix[key]; };
        static_assert(ColumnKey<Variable> && ColumnKey<VariableId> && ColumnKey<BinaryVariable>);
        static_assert(!ColumnKey<ConstraintId> && !ColumnKey<Row> && !ColumnKey<Column>);

        // The model of the test of `RowwiseMatrix`, four variables, the second removed, and three constraints, the
        // first removed, as HiGHS holds it column-wise: the variable at column 0 is in row 0 with 1, at column 1 in
        // row 1 with 3, at column 2 in row 0 with 2.
        struct HandMatrix
        {
            std::array<std::int32_t, 4> starts = {0, 1, 2, 3};
            std::array<std::int32_t, 3> rows = {0, 1, 0};
            std::array<double, 3> values = {1.0, 3.0, 2.0};
            // The constraint at each row.
            std::vector<ConstraintId> constraints = {ConstraintId{1}, ConstraintId{2}};
            // The column of each variable, by id.
            std::vector<std::int32_t> column_positions = {0, -1, 1, 2};

            [[nodiscard]] ColumnwiseMatrix view() const
            {
                return ColumnwiseMatrix(ColumnwiseMatrix::Parts{
                    .starts = starts,
                    .rows = rows,
                    .values = values,
                    .constraints = constraints,
                    .column_positions = column_positions,
                });
            }
        };

        TEST(ColumnwiseMatrixTest, ReadsAColumnByItsVariableAsEntriesByConstraint)
        {
            const HandMatrix hand;
            const ColumnwiseMatrix matrix = hand.view();

            EXPECT_THAT(matrix[Variable(VariableId{3})], ElementsAre(Entry<ConstraintId>{ConstraintId{1}, 2.0}));
            EXPECT_THAT(matrix[VariableId{2}], ElementsAre(Entry<ConstraintId>{ConstraintId{2}, 3.0}));
            EXPECT_THAT(matrix[VariableId{0}], ElementsAre(Entry<ConstraintId>{ConstraintId{1}, 1.0}));
        }

        TEST(ColumnwiseMatrixTest, ReadsAColumnByItsPositionAsEntriesByRow)
        {
            const HandMatrix hand;
            const ColumnwiseMatrix matrix = hand.view();

            EXPECT_THAT(matrix.vector(Column{1}), ElementsAre(Entry<Row>{Row{1}, 3.0}));
            EXPECT_THAT(matrix.vector(Column{2}).positions(), ElementsAre(Row{0}));
        }

        TEST(ColumnwiseMatrixTest, LendsTheThreeArraysWholeWithoutACopy)
        {
            const HandMatrix hand;
            const ColumnwiseMatrix matrix = hand.view();

            EXPECT_EQ(matrix.starts().data(), hand.starts.data());
            EXPECT_EQ(matrix.rows().raw().data(), hand.rows.data());
            EXPECT_THAT(matrix.rows(), ElementsAre(Row{0}, Row{1}, Row{0}));
            EXPECT_EQ(matrix.values().data(), hand.values.data());
            EXPECT_EQ(matrix.column_count(), 3U);
            EXPECT_EQ(matrix.nonzero_count(), 3U);
            EXPECT_THAT(matrix.columns(), ElementsAre(Column{0}, Column{1}, Column{2}));
        }

#if HYLIX_ASSERTIONS_ON

        TEST(ColumnwiseMatrixDeathTest, ARemovedVariableDies)
        {
            const HandMatrix hand;
            const ColumnwiseMatrix matrix = hand.view();

            EXPECT_DEATH(static_cast<void>(matrix[VariableId{1}]),
                         "called `ColumnwiseMatrix::operator\\[\\]` with variable 1, which was removed");
        }

        TEST(ColumnwiseMatrixDeathTest, AColumnPastTheLastDies)
        {
            const HandMatrix hand;
            const ColumnwiseMatrix matrix = hand.view();

            EXPECT_DEATH(static_cast<void>(matrix.vector(Column{3})),
                         "called `ColumnwiseMatrix::vector` with column 3, past the 3 columns");
        }

#endif
    } // namespace
} // namespace hylix
