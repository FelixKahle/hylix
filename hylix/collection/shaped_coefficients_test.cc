// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstddef>
#include <limits>
#include <mdspan>
#include <span>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/grid.h"
#include "hylix/collection/shaped_coefficients.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/weighted_sum.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/counting_new.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    namespace
    {

        using testing::Allocations;
        using testing::allocations_on_this_thread;
        using testing::terms_of;

        // A table of numbers of two dimensions, read through a `std::mdspan`.
        using Table = std::mdspan<const double, std::dextents<std::size_t, 2>>;

        // Whether `dot(coefficients, grid)` is an expression.
        template<typename C, typename G>
        concept DottedWith =
            requires(C&& coefficients, const G& grid) { hylix::dot(std::forward<C>(coefficients), grid); };

        // Coefficients nested as deep as the array's rank, or an `std::mdspan` of its rank, are taken; at another
        // depth or rank they are not.
        static_assert(DottedWith<const std::vector<std::vector<double>>&, Grid<Variable, 2>>);
        static_assert(DottedWith<std::array<std::array<int, 3>, 2>&, Grid<BinaryVariable, 2>>);
        static_assert(DottedWith<const std::vector<std::vector<std::vector<double>>>&, Grid<Variable, 3>>);
        static_assert(DottedWith<Table, Grid<Variable, 2>>);
        static_assert(DottedWith<std::mdspan<const double, std::dextents<std::size_t, 1>>, Grid<Variable, 1>>);
        static_assert(!DottedWith<const std::vector<std::vector<double>>&, Grid<Variable, 3>>);
        static_assert(!DottedWith<Table, Grid<Variable, 3>>);
        static_assert(!DottedWith<Table, Grid<Variable, 1>>);
        // A borrowed view of rows is taken, copied as a view; nested coefficients the sum would have to own are
        // refused: it views them.
        static_assert(DottedWith<std::span<const std::vector<double>>, Grid<Variable, 2>>);
        static_assert(!DottedWith<std::vector<std::vector<double>>, Grid<Variable, 2>>);
        // A grid of constraints is no expression, and is not weighted.
        static_assert(!DottedWith<const std::vector<std::vector<double>>&, Grid<ConstraintId, 2>>);
        static_assert(!DottedWith<Table, Grid<ConstraintId, 2>>);
        // The innermost elements are numbers.
        static_assert(!DottedWith<const std::vector<std::vector<char>>&, Grid<Variable, 2>>);

        // The grid of three rows and two columns of the variables from 10.
        Grid<Variable, 2> grid_of_3_by_2()
        {
            return {IdBlock<VariableId>(VariableId{10}, 6), Extents{3, 2}};
        }

        // The numbers 1 to 6, in row-major order of three rows and two columns.
        constexpr std::array<double, 6> kRowMajor = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

        TEST(ShapedCoefficientsTest, NestedCoefficientsWeighEachHandleByItsIndices)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const std::vector<std::vector<double>> table = {{1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}};
            const std::array<std::array<double, 2>, 3> fixed = {{{1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}}};

            EXPECT_EQ(terms_of(hylix::dot(table, grid)), terms_of(hylix::dot(kRowMajor, grid)));
            EXPECT_EQ(terms_of(hylix::dot(fixed, grid)), terms_of(hylix::dot(kRowMajor, grid)));
            EXPECT_EQ(terms_of(hylix::dot(table, grid)).terms.at(3).coefficient, 4.0);
            EXPECT_EQ(terms_of(hylix::dot(table, grid)).terms.at(3).variable, VariableId{13});
        }

        TEST(ShapedCoefficientsTest, AnMdspanWeighsEachHandleByItsIndicesWhateverItsLayout)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const Table row_major(kRowMajor.data(), 3, 2);
            // The same table stored column by column.
            const std::array<double, 6> column_major = {1.0, 3.0, 5.0, 2.0, 4.0, 6.0};
            const std::mdspan<const double, std::dextents<std::size_t, 2>, std::layout_left> by_columns(
                column_major.data(), 3, 2);

            EXPECT_EQ(terms_of(hylix::dot(row_major, grid)), terms_of(hylix::dot(kRowMajor, grid)));
            EXPECT_EQ(terms_of(hylix::dot(by_columns, grid)), terms_of(hylix::dot(kRowMajor, grid)));
        }

        TEST(ShapedCoefficientsTest, ABorrowedViewOfRowsWeighsEachHandleByItsIndices)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const std::vector<std::vector<double>> table = {{0.0, 1.0}, {1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}};

            const auto weighted = hylix::dot(std::span(table).subspan(1), grid);

            EXPECT_EQ(terms_of(weighted), terms_of(hylix::dot(kRowMajor, grid)));
        }

        TEST(ShapedCoefficientsTest, APartOfAGridIsWeighedByCoefficientsOfItsShape)
        {
            const Grid<Variable, 2> part = grid_of_3_by_2()[Slice{1, 2}, kAll];
            const std::vector<std::vector<double>> table = {{7.0, 8.0}, {9.0, 10.0}};

            EXPECT_EQ(terms_of(hylix::dot(table, part)).terms.at(0).variable, VariableId{12});
            EXPECT_EQ(terms_of(hylix::dot(table, part)).terms.at(3).coefficient, 10.0);
        }

        TEST(ShapedCoefficientsTest, WeighingByAnMdspanOrNestedArraysAllocatesNothing)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const Table table(kRowMajor.data(), 3, 2);
            const std::array<std::array<double, 2>, 3> fixed = {{{1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}}};

            const Allocations before = allocations_on_this_thread();
            const auto by_table = hylix::dot(table, grid);
            const auto by_arrays = hylix::dot(fixed, grid);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(terms_of(by_table + by_arrays).terms.size(), std::size_t{12});
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(ShapedCoefficientsDeathTest, ATableWrittenTheOtherWayRoundEndsTheProgram)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const std::vector<std::vector<double>> transposed = {{1.0, 3.0, 5.0}, {2.0, 4.0, 6.0}};
            const Table transposed_table(kRowMajor.data(), 2, 3);

            EXPECT_DEATH(static_cast<void>(hylix::dot(transposed, grid)),
                         "called `dot` with coefficients of extent 2 in dimension 0, where the array's extent is 3");
            EXPECT_DEATH(static_cast<void>(hylix::dot(transposed_table, grid)),
                         "called `dot` with coefficients of extent 2 in dimension 0, where the array's extent is 3");
        }

        TEST(ShapedCoefficientsDeathTest, ARowOfAnotherLengthEndsTheProgram)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const std::vector<std::vector<double>> ragged = {{1.0, 2.0}, {3.0}, {5.0, 6.0}};

            EXPECT_DEATH(static_cast<void>(hylix::dot(ragged, grid)),
                         "called `dot` with coefficients of extent 1 in dimension 1, where the array's extent is 2");
        }

        TEST(ShapedCoefficientsDeathTest, ACoefficientThatIsNotFiniteEndsTheProgram)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const std::vector<std::vector<double>> table = {
                {1.0, 2.0}, {3.0, std::numeric_limits<double>::quiet_NaN()}, {5.0, 6.0}};
            std::array<double, 6> numbers = kRowMajor;
            numbers[4] = std::numeric_limits<double>::infinity();
            const Table infinite(numbers.data(), 3, 2);

            EXPECT_DEATH(static_cast<void>(hylix::dot(table, grid)),
                         "called `dot` with a coefficient that is not finite at position 3");
            EXPECT_DEATH(static_cast<void>(hylix::dot(infinite, grid)),
                         "called `dot` with a coefficient that is not finite at position 4");
        }

        TEST(ShapedCoefficientsDeathTest, AnMdspanOfAnotherShapeEndsTheProgram)
        {
            const Grid<Variable, 2> grid = grid_of_3_by_2();
            const Table narrow(kRowMajor.data(), 3, 1);

            EXPECT_DEATH(static_cast<void>(hylix::dot(narrow, grid)),
                         "called `dot` with coefficients of extent 1 in dimension 1, where the array's extent is 2");
        }

#endif

    } // namespace
} // namespace hylix
