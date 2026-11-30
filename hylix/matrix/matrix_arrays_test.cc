// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstdint>
#include <type_traits>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/matrix_arrays.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;

        static_assert(std::is_trivially_copyable_v<MatrixArrays<Row, Column>>);

        // Rows `x0 + 2 x2`, nothing, and `3 x1`, as HiGHS holds them row-wise.
        constexpr std::array<std::int32_t, 4> kStarts = {0, 2, 2, 3};
        constexpr std::array<std::int32_t, 3> kColumns = {0, 2, 1};
        constexpr std::array<double, 3> kValues = {1.0, 2.0, 3.0};

        TEST(MatrixArraysTest, CountsItsVectorsAndEntries)
        {
            const MatrixArrays<Row, Column> arrays(kStarts, kColumns, kValues);

            EXPECT_EQ(arrays.vector_count(), 3U);
            EXPECT_EQ(arrays.nonzero_count(), 3U);
        }

        TEST(MatrixArraysTest, LendsEachVectorAsItsEntriesByPosition)
        {
            const MatrixArrays<Row, Column> arrays(kStarts, kColumns, kValues);

            EXPECT_THAT(arrays.vector(Row{0}),
                        ElementsAre(Entry<Column>{Column{0}, 1.0}, Entry<Column>{Column{2}, 2.0}));
            EXPECT_TRUE(arrays.vector(Row{1}).empty());
            EXPECT_THAT(arrays.vector(Row{2}), ElementsAre(Entry<Column>{Column{1}, 3.0}));
        }

        TEST(MatrixArraysTest, LendsTheThreeArraysWhole)
        {
            const MatrixArrays<Row, Column> arrays(kStarts, kColumns, kValues);

            EXPECT_EQ(arrays.starts().data(), kStarts.data());
            EXPECT_EQ(arrays.starts().size(), 4U);
            EXPECT_EQ(arrays.indices().raw().data(), kColumns.data());
            EXPECT_THAT(arrays.indices(), ElementsAre(Column{0}, Column{2}, Column{1}));
            EXPECT_EQ(arrays.values().data(), kValues.data());
        }

        TEST(MatrixArraysTest, AMatrixOfNoVectorHasTheOneStartZero)
        {
            constexpr std::array<std::int32_t, 1> kOneStart = {0};
            const MatrixArrays<Column, Row> arrays(kOneStart, {}, {});

            EXPECT_EQ(arrays.vector_count(), 0U);
            EXPECT_EQ(arrays.nonzero_count(), 0U);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(MatrixArraysDeathTest, NoStartDies)
        {
            EXPECT_DEATH(static_cast<void>(MatrixArrays<Row, Column>({}, {}, {})),
                         "called `MatrixArrays::MatrixArrays` with no start");
        }

        TEST(MatrixArraysDeathTest, StartsThatDoNotEndAtTheEntriesDie)
        {
            constexpr std::array<std::int32_t, 2> kShort = {0, 2};

            EXPECT_DEATH(static_cast<void>(MatrixArrays<Row, Column>(kShort, kColumns, kValues)),
                         "called `MatrixArrays::MatrixArrays` with starts that end at 2, 3 indices and 3 values");
        }

        TEST(MatrixArraysDeathTest, AVectorPastTheLastDies)
        {
            const MatrixArrays<Row, Column> arrays(kStarts, kColumns, kValues);

            EXPECT_DEATH(static_cast<void>(arrays.vector(Row{3})),
                         "called `MatrixArrays::vector` with row 3, past the 3 vectors");
        }

        TEST(MatrixArraysDeathTest, AVectorWhoseStartsAreOutOfOrderDies)
        {
            constexpr std::array<std::int32_t, 3> kDecreasing = {0, 2, 1};
            constexpr std::array<std::int32_t, 1> kOneColumn = {0};
            constexpr std::array<double, 1> kOneValue = {1.0};
            const MatrixArrays<Row, Column> arrays(kDecreasing, kOneColumn, kOneValue);

            EXPECT_DEATH(static_cast<void>(arrays.vector(Row{1})),
                         "row 1 of a matrix of highs should start at 2 and end at 1, within its 1 entries");
        }

#endif
    } // namespace
} // namespace hylix
