// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numeric>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/grid.h"
#include "hylix/collection/handle.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/summation.h"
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

        using ::hylix::testing::Allocations;
        using ::hylix::testing::allocations_on_this_thread;
        using ::hylix::testing::terms_of;
        using ::testing::ElementsAre;
        using ::testing::ElementsAreArray;
        using ::testing::IsEmpty;

        // The values of the ids of the handles of `range`, in its order.
        template<typename R>
            requires(std::ranges::input_range<R> && Handle<std::ranges::range_value_t<R>>)
        std::vector<std::size_t> id_values_of(R&& range)
        {
            std::vector<std::size_t> values;
            for (const auto handle : range)
            {
                values.push_back(id_of(handle).value());
            }
            return values;
        }

        // The element of `grid` at `indices`, by its subscript.
        template<typename H, std::size_t kRank, std::size_t... kDimensions>
            requires(Handle<H> && sizeof...(kDimensions) == kRank)
        H element_by_subscript(const Grid<H, kRank>& grid, const std::array<std::size_t, kRank>& indices,
                               std::index_sequence<kDimensions...> /*dimensions*/)
        {
            return grid[std::get<kDimensions>(indices)...];
        }

        // That a walk of `grid`, forwards, backwards, step by step and by jumps, gives the elements its subscript
        // gives at each index tuple, in row-major order.
        template<typename H, std::size_t kRank>
            requires(Handle<H>)
        void expect_walk_is_row_major(const Grid<H, kRank>& grid)
        {
            std::vector<std::size_t> expected;
            for (const std::array<std::size_t, kRank>& indices : grid.extents().indices())
            {
                expected.push_back(
                    id_of(element_by_subscript(grid, indices, std::make_index_sequence<kRank>{})).value());
            }
            ASSERT_EQ(expected.size(), grid.size());

            std::vector<std::size_t> forward;
            for (const H handle : grid)
            {
                forward.push_back(id_of(handle).value());
            }
            EXPECT_EQ(forward, expected);

            std::vector<std::size_t> backward;
            for (auto iterator = grid.end(); iterator != grid.begin();)
            {
                --iterator;
                backward.push_back(id_of(*iterator).value());
            }
            std::ranges::reverse(backward);
            EXPECT_EQ(backward, expected);

            const GridIterator<H, kRank> begin = grid.begin();
            const GridIterator<H, kRank> end = grid.end();
            auto stepped = begin;
            for (std::size_t place = 0; place < expected.size(); ++place)
            {
                const auto offset = static_cast<std::ptrdiff_t>(place);
                EXPECT_EQ(stepped, begin + offset);
                EXPECT_EQ(stepped - begin, offset);
                EXPECT_EQ(id_of(*(begin + offset)).value(), expected[place]);
                EXPECT_EQ(id_of(begin[offset]).value(), expected[place]);
                EXPECT_EQ(end - (static_cast<std::ptrdiff_t>(expected.size()) - offset), stepped);
                ++stepped;
            }
            EXPECT_EQ(stepped, end);
            EXPECT_EQ(end - begin, static_cast<std::ptrdiff_t>(expected.size()));
        }

        // A grid of variables 100 to 123, of the shape 2 x 3 x 4.
        Grid<Variable, 3> grid_of_shape_2_3_4()
        {
            return Grid<Variable, 3>(IdBlock<VariableId>(VariableId{100}, 24), Extents{2, 3, 4});
        }

        // Whether `grid[arguments...]` is an expression. It is asked through a concept, since outside a template a
        // requirement that cannot be met is an error and not an answer.
        template<typename G, typename... Arguments>
        concept Subscripted = requires(const G& grid, Arguments... arguments) { grid[arguments...]; };

        // The type of `grid[arguments...]`.
        template<typename G, typename... Arguments>
            requires(Subscripted<G, Arguments...>)
        using SubscriptOf = decltype(std::declval<const G&>()[std::declval<Arguments>()...]);

        static_assert(std::same_as<SubscriptOf<Grid<Variable, 3>, int, int, int>, Variable>);
        static_assert(std::same_as<SubscriptOf<Grid<Variable, 3>, std::size_t, All, int>, Grid<Variable, 1>>);
        static_assert(std::same_as<SubscriptOf<Grid<Variable, 3>, All, int, Slice>, Grid<Variable, 2>>);
        static_assert(std::same_as<SubscriptOf<Grid<Variable, 3>, All, All, All>, Grid<Variable, 3>>);
        static_assert(std::same_as<SubscriptOf<Grid<Variable, 3>, Slice, Slice, std::int64_t>, Grid<Variable, 2>>);
        static_assert(std::same_as<SubscriptOf<Grid<BinaryVariable, 2>, int, All>, Grid<BinaryVariable, 1>>);
        static_assert(std::same_as<SubscriptOf<Grid<ConstraintId, 1>, std::size_t>, ConstraintId>);
        static_assert(std::same_as<SubscriptOf<Grid<ConstraintId, 1>, Slice>, Grid<ConstraintId, 1>>);

        // One argument per dimension, no more and no less, each an index, `kAll` or a slice.
        static_assert(Subscripted<Grid<Variable, 2>, int, int> && Subscripted<Grid<Variable, 2>, All, Slice>);
        static_assert(!Subscripted<Grid<Variable, 2>, int> && !Subscripted<Grid<Variable, 2>, int, int, int>);
        static_assert(!Subscripted<Grid<Variable, 2>, int, double> && !Subscripted<Grid<Variable, 2>, bool, int>);
        static_assert(!Subscripted<Grid<Variable, 2>, int, VariableId>);

        // Whether a grid has a member `sum` or `dot`. It has neither: a grid is summed and weighted by the free
        // functions, `sum(x[i, kAll])` and `dot(cost, x)`, as every range is.
        template<typename G>
        concept HasMemberSum = requires(const G& grid) { grid.sum(); };

        template<typename G>
        concept HasMemberDot =
            requires(const G& grid, const std::vector<double>& coefficients) { grid.dot(coefficients); };

        static_assert(!HasMemberSum<Grid<Variable, 2>> && !HasMemberSum<Grid<BinaryVariable, 1>>);
        static_assert(!HasMemberDot<Grid<Variable, 2>> && !HasMemberDot<Grid<BinaryVariable, 1>>);

        // Whether `sum(grid)` and `dot(coefficients, grid)` are expressions.
        template<typename G>
        concept SummedFreely = requires(const G& grid) { hylix::sum(grid); };

        template<typename G, typename C>
        concept DottedFreely =
            requires(const G& grid, C&& coefficients) { hylix::dot(std::forward<C>(coefficients), grid); };

        static_assert(SummedFreely<Grid<Variable, 2>> && SummedFreely<Grid<BinaryVariable, 1>>);
        static_assert(DottedFreely<Grid<Variable, 2>, std::vector<double>&> &&
                      DottedFreely<Grid<Variable, 1>, std::span<int>>);
        // A grid of constraints is no expression, and is neither summed nor weighted.
        static_assert(!SummedFreely<Grid<ConstraintId, 2>> &&
                      !DottedFreely<Grid<ConstraintId, 2>, std::vector<double>&>);

        static_assert(std::ranges::random_access_range<Grid<BinaryVariable, 2>>);
        static_assert(std::ranges::sized_range<Grid<ConstraintId, 1>>);
        static_assert(std::ranges::borrowed_range<Grid<Variable, 2>>);
        static_assert(std::ranges::borrowed_range<GridEntries<Variable, 2>>);
        static_assert(std::is_trivially_copyable_v<Grid<BinaryVariable, 2>>);
        static_assert(sizeof(Grid<Variable, 2>) == 8 + 16 * 2 && sizeof(Grid<Variable, 4>) == 8 + 16 * 4);
        static_assert(std::same_as<std::ranges::range_value_t<Grid<BinaryVariable, 2>>, BinaryVariable>);
        static_assert(std::same_as<std::ranges::range_value_t<GridEntries<Variable, 2>>, GridEntry<Variable, 2>>);

        TEST(GridTest, EveryElementIsTheIdItsIndicesGive)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            for (std::size_t first = 0; first < 2; ++first)
            {
                for (std::size_t second = 0; second < 3; ++second)
                {
                    for (std::size_t third = 0; third < 4; ++third)
                    {
                        const Variable variable = grid[first, second, third];
                        EXPECT_EQ(variable.id(), VariableId{100 + (12 * first) + (4 * second) + third});
                    }
                }
            }
        }

        TEST(GridTest, AGridIsItsHandlesInRowMajorOrder)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();
            std::vector<std::size_t> expected(24);
            std::iota(expected.begin(), expected.end(), std::size_t{100});

            EXPECT_THAT(id_values_of(grid), ElementsAreArray(expected));
            EXPECT_EQ(grid.size(), std::size_t{24});
            EXPECT_EQ(std::ranges::size(grid), std::size_t{24});
            EXPECT_FALSE(grid.empty());
            EXPECT_EQ(grid.extents(), (Extents{2, 3, 4}));
            EXPECT_EQ(grid.extent(1), std::size_t{3});
        }

        TEST(GridTest, ARowOfAGridIsAGridOfRankOne)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            const Grid<Variable, 1> last = grid[1, 2, kAll];
            const Grid<Variable, 1> middle = grid[0, kAll, 1];
            const Grid<Variable, 1> first = grid[kAll, 1, 3];

            EXPECT_THAT(id_values_of(last), ElementsAre(120, 121, 122, 123));
            EXPECT_THAT(id_values_of(middle), ElementsAre(101, 105, 109));
            EXPECT_THAT(id_values_of(first), ElementsAre(107, 119));
            EXPECT_EQ(middle.extents(), Extents{3});
            EXPECT_EQ(middle[2].id(), VariableId{109});
        }

        TEST(GridTest, ASliceKeepsItsDimensionWithFewerIndices)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            const Grid<Variable, 2> block = grid[kAll, Slice{1, 2}, 0];
            const Grid<Variable, 3> corner = grid[Slice{1, 1}, Slice{0, 2}, Slice{2, 2}];

            EXPECT_EQ(block.extents(), (Extents{2, 2}));
            EXPECT_THAT(id_values_of(block), ElementsAre(104, 108, 116, 120));
            EXPECT_EQ(corner.extents(), (Extents{1, 2, 2}));
            EXPECT_THAT(id_values_of(corner), ElementsAre(114, 115, 118, 119));
            EXPECT_EQ((corner[0, 1, 0].id()), VariableId{118});
        }

        TEST(GridTest, EveryIndexOfEveryDimensionIsTheWholeGrid)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            EXPECT_EQ(id_values_of(grid[kAll, kAll, kAll]), id_values_of(grid));
            EXPECT_EQ(id_values_of(grid[Slice{0, 2}, kAll, Slice{0, 4}]), id_values_of(grid));
        }

        TEST(GridTest, ASliceOfASliceIsCutFromTheFirstGrid)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            const Grid<Variable, 2> plane = grid[kAll, kAll, 3];
            const Grid<Variable, 1> column = plane[Slice{0, 2}, 2];
            const Grid<Variable, 2> inner = plane[Slice{1, 1}, Slice{1, 2}];

            EXPECT_THAT(id_values_of(plane), ElementsAre(103, 107, 111, 115, 119, 123));
            EXPECT_THAT(id_values_of(column), ElementsAre(111, 123));
            EXPECT_THAT(id_values_of(inner), ElementsAre(119, 123));
            EXPECT_EQ(column[1].id(), VariableId{123});
        }

        TEST(GridTest, AnEmptySliceIsAnEmptyGrid)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            const Grid<Variable, 2> empty = grid[0, Slice{3, 0}, kAll];

            EXPECT_TRUE(empty.empty());
            EXPECT_THAT(id_values_of(empty), IsEmpty());
            EXPECT_EQ(empty.extents(), (Extents{0, 4}));
        }

        TEST(GridTest, TheEntriesAreTheIndicesAndTheHandleOfEachElement)
        {
            const Grid<Variable, 2> grid = grid_of_shape_2_3_4()[1, Slice{1, 2}, Slice{0, 2}];

            std::vector<std::array<std::size_t, 2>> indices;
            std::vector<std::size_t> ids;
            for (const auto& [entry_indices, handle] : grid.entries())
            {
                indices.push_back(entry_indices);
                ids.push_back(handle.id().value());
            }

            EXPECT_THAT(indices,
                        ElementsAre(std::array<std::size_t, 2>{0, 0}, std::array<std::size_t, 2>{0, 1},
                                    std::array<std::size_t, 2>{1, 0}, std::array<std::size_t, 2>{1, 1}));
            EXPECT_THAT(ids, ElementsAre(116, 117, 120, 121));
            EXPECT_EQ(grid.entries().size(), std::size_t{4});
            EXPECT_EQ(grid.entries()[3].handle.id(), VariableId{121});
        }

        TEST(GridTest, EachEntryIsTheElementAtItsIndices)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            for (const GridEntry<Variable, 3>& entry : grid.entries())
            {
                const auto [first, second, third] = entry.indices;
                EXPECT_EQ(entry.handle.id(), (grid[first, second, third].id()));
            }
        }

        TEST(GridTest, TheIteratorMovesByAnyDistanceEitherWay)
        {
            const Grid<Variable, 2> grid = grid_of_shape_2_3_4()[kAll, kAll, 2];
            const GridIterator<Variable, 2> begin = grid.begin();
            const GridIterator<Variable, 2> end = grid.end();

            EXPECT_EQ(end - begin, 6);
            EXPECT_EQ((*(begin + 4)).id(), VariableId{118});
            EXPECT_EQ(begin[5].id(), VariableId{122});
            EXPECT_EQ((*(end - 3)).id(), VariableId{114});
            EXPECT_EQ(std::ranges::distance(grid), 6);
            EXPECT_THAT(id_values_of(grid | std::views::reverse), ElementsAre(122, 118, 114, 110, 106, 102));
        }

        TEST(GridTest, AWalkOfAGridOfAnyRankIsRowMajorWhicheverWayItGoes)
        {
            expect_walk_is_row_major(Grid<Variable, 1>(IdBlock<VariableId>(VariableId{3}, 5), Extents{5}));
            expect_walk_is_row_major(Grid<Variable, 2>(IdBlock<VariableId>(VariableId{0}, 12), Extents{3, 4}));
            expect_walk_is_row_major(grid_of_shape_2_3_4());
        }

        TEST(GridTest, AWalkOfASliceStepsByItsStrides)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            expect_walk_is_row_major(grid[kAll, Slice{1, 2}, Slice{1, 3}]);
            expect_walk_is_row_major(grid[Slice{1, 1}, kAll, 2]);
            expect_walk_is_row_major(grid[kAll, kAll, 3]);
            expect_walk_is_row_major(grid[1, kAll, kAll][Slice{1, 2}, Slice{0, 3}]);
        }

        TEST(GridTest, AWalkOfAGridWithAnExtentOfOneCarriesThroughIt)
        {
            expect_walk_is_row_major(Grid<Variable, 3>(IdBlock<VariableId>(VariableId{10}, 3), Extents{1, 3, 1}));
            expect_walk_is_row_major(Grid<Variable, 1>(IdBlock<VariableId>(VariableId{10}, 1), Extents{1}));
            expect_walk_is_row_major(Grid<Variable, 2>(IdBlock<VariableId>(VariableId{10}, 4), Extents{4, 1}));
        }

        TEST(GridTest, AWalkOfAnEmptyGridTakesNoStep)
        {
            const Grid<Variable, 3> empty(IdBlock<VariableId>(VariableId{10}, 0), Extents{2, 0, 3});

            EXPECT_EQ(empty.begin(), empty.end());
            EXPECT_EQ(empty.end() - empty.begin(), 0);
            expect_walk_is_row_major(empty);
            expect_walk_is_row_major(grid_of_shape_2_3_4()[kAll, Slice{1, 0}, kAll]);
        }

        TEST(GridTest, AnIteratorOutlivesTheGridThatLentIt)
        {
            const auto found = std::ranges::find_if(grid_of_shape_2_3_4(), [](const Variable variable)
            {
                return variable.id() == VariableId{117};
            });

            EXPECT_EQ((*found).id(), VariableId{117});
        }

        TEST(GridTest, ADefaultGridIsEmpty)
        {
            const Grid<Variable, 2> grid;

            EXPECT_TRUE(grid.empty());
            EXPECT_EQ(grid.size(), std::size_t{0});
            EXPECT_EQ(grid.begin(), grid.end());
            EXPECT_THAT(id_values_of(grid), IsEmpty());
            EXPECT_EQ(grid.entries().begin(), grid.entries().end());
            EXPECT_EQ(grid.extents(), Extents<2>());
        }

        TEST(GridTest, AGridOfConstraintsGivesConstraintIds)
        {
            const Grid<ConstraintId, 2> grid(IdBlock<ConstraintId>(ConstraintId{7}, 6), Extents{3, 2});

            EXPECT_EQ((grid[2, 1]), ConstraintId{12});
            EXPECT_THAT((grid[kAll, 0]), ElementsAre(ConstraintId{7}, ConstraintId{9}, ConstraintId{11}));
        }

        TEST(GridTest, TheSumOfAPartIsTheSumOfItsHandles)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            EXPECT_EQ(terms_of(hylix::sum(grid)).terms.size(), std::size_t{24});
            EXPECT_EQ(terms_of(hylix::sum(grid[0, kAll, 0])).terms.size(), std::size_t{3});
            EXPECT_EQ(terms_of(hylix::sum(grid[1, kAll, Slice{1, 2}])).terms.at(2).variable, VariableId{117});
        }

        TEST(GridTest, TheDotOfAGridWeighsItsHandlesInRowMajorOrder)
        {
            const Grid<Variable, 2> grid = grid_of_shape_2_3_4()[0, kAll, Slice{0, 2}];
            const std::vector<double> costs = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

            EXPECT_EQ(terms_of(hylix::dot(costs, grid)).terms.at(3).coefficient, 4.0);
            EXPECT_EQ(terms_of(hylix::dot(costs, grid)).terms.at(3).variable, VariableId{105});
            EXPECT_EQ(
                terms_of(hylix::dot(std::vector<double>{6.0, 5.0, 4.0, 3.0, 2.0, 1.0}, grid)).terms.at(0).coefficient,
                6.0);
        }

        TEST(GridTest, MakingSlicingAndSummingAGridAllocateNothing)
        {
            const std::array<double, 4> costs = {1.0, 2.0, 3.0, 4.0};

            const Allocations before = allocations_on_this_thread();
            const Grid<Variable, 3> grid(IdBlock<VariableId>(VariableId{0}, 24), Extents{2, 3, 4});
            const Grid<Variable, 2> part = grid[kAll, 1, kAll];
            const auto row_sum = hylix::sum(part[0, kAll]);
            const auto whole_sum = hylix::sum(grid);
            const auto weighted = hylix::dot(costs, grid[1, 2, kAll]);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(terms_of(row_sum + whole_sum + weighted).terms.size(), std::size_t{4 + 24 + 4});
        }

        TEST(GridTest, ASumOfAGridAppendedOnceTheBuffersHaveGrownAllocatesNothing)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();
            LinExpr expression;
            expression += hylix::sum(grid[kAll, 1, kAll]);
            expression.clear();

            const Allocations before = allocations_on_this_thread();
            expression += hylix::sum(grid[kAll, 1, kAll]);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(expression.size(), std::size_t{8});
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(GridDeathTest, ABlockOfAnotherSizeEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Grid<Variable, 2>(IdBlock<VariableId>(VariableId{0}, 5), Extents{2, 3})),
                         "called `Grid::Grid` with a block of 5 ids and the extents 2 x 3 of 6 places");
        }

        TEST(GridDeathTest, AnIndexPastItsExtentEndsTheProgram)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            EXPECT_DEATH(static_cast<void>(grid[0, 3, 0]),
                         "called `Grid::operator\\[\\]` with the index 3 of dimension 1, outside its extent 3");
            EXPECT_DEATH(static_cast<void>(grid[2, kAll, 0]),
                         "called `Grid::operator\\[\\]` with the index 2 of dimension 0, outside its extent 2");
        }

        TEST(GridDeathTest, ANegativeIndexEndsTheProgram)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            EXPECT_DEATH(static_cast<void>(grid[0, 0, -1]),
                         "called `Grid::operator\\[\\]` with the index -1 of dimension 2, outside its extent 4");
        }

        TEST(GridDeathTest, ASlicePastItsExtentEndsTheProgram)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            EXPECT_DEATH(static_cast<void>(grid[0, Slice{2, 2}, kAll]),
                         "called `Grid::operator\\[\\]` with the slice of 2 indices from 2 of dimension 1, past its "
                         "extent 3");
            EXPECT_DEATH(static_cast<void>(grid[0, Slice{4, 0}, kAll]),
                         "called `Grid::operator\\[\\]` with the slice of 0 indices from 4 of dimension 1");
        }

        TEST(GridDeathTest, AnIndexPastTheExtentOfASliceEndsTheProgram)
        {
            const Grid<Variable, 2> part = grid_of_shape_2_3_4()[1, Slice{1, 2}, kAll];

            EXPECT_DEATH(static_cast<void>(part[2, 0]),
                         "called `Grid::operator\\[\\]` with the index 2 of dimension 0, outside its extent 2");
            EXPECT_DEATH(static_cast<void>(hylix::sum(part[Slice{0, 3}, kAll])),
                         "called `Grid::operator\\[\\]` with the slice of 3 indices from 0 of dimension 0");
        }

        TEST(GridDeathTest, ADimensionPastTheRankEndsTheProgram)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();

            EXPECT_DEATH(static_cast<void>(grid.extent(3)), "called `Grid::extent` with dimension 3, past the rank 3");
        }

        TEST(GridDeathTest, TheIteratorStepsOrReadsNoFurtherThanItsGrid)
        {
            const Grid<Variable, 2> grid = grid_of_shape_2_3_4()[0, kAll, Slice{0, 2}];
            GridIterator<Variable, 2> end = grid.end();
            GridIterator<Variable, 2> begin = grid.begin();

            EXPECT_DEATH(static_cast<void>(*end), "called `GridIterator::operator\\*` at the end of a grid of size 6");
            EXPECT_DEATH(static_cast<void>(++end),
                         "called `GridIterator::operator\\+\\+` at the end of a grid of size 6");
            EXPECT_DEATH(static_cast<void>(--begin),
                         "called `GridIterator::operator--` at the first element of a grid of size 6");
            EXPECT_DEATH(static_cast<void>(begin += 7),
                         "called `GridIterator::operator\\+=` with the offset 7 from "
                         "place 0, outside a grid of size 6");
            EXPECT_DEATH(static_cast<void>(end -= -1),
                         "called `GridIterator::operator-=` with the offset -1 from "
                         "place 6, outside a grid of size 6");
            EXPECT_DEATH(static_cast<void>(begin[6]),
                         "called `GridIterator::operator\\[\\]` with the offset 6 from "
                         "place 0, outside a grid of size 6");
            EXPECT_DEATH(static_cast<void>(*grid.entries().end()),
                         "called `GridIterator::operator\\*` at the end of a grid of size 6");
        }

        TEST(GridDeathTest, TheDistanceOfIteratorsOfTwoGridsEndsTheProgram)
        {
            const Grid<Variable, 3> grid = grid_of_shape_2_3_4();
            const Grid<Variable, 1> row = grid[0, 0, kAll];
            const Grid<Variable, 1> other_row = grid[1, 0, kAll];

            EXPECT_DEATH(static_cast<void>(other_row.end() - row.begin()),
                         "called `GridIterator::operator-` with iterators of two grids, from variable 112 of 4 and "
                         "from variable 100 of 4");
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
