// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <ranges>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/collection/grid.h"
#include "hylix/collection/keyed.h"
#include "hylix/collection/product.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/constraint/logic.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    namespace
    {

        using ::hylix::testing::AppendedTerm;
        using ::hylix::testing::AppendedTerms;
        using ::hylix::testing::terms_of;

        using Opening = std::tuple<int, int>;

        static_assert(std::same_as<VariableArray<2>, Grid<Variable, 2>>);
        static_assert(std::same_as<BinaryArray<1>, Grid<BinaryVariable, 1>>);
        static_assert(std::same_as<ConstraintArray<3>, Grid<ConstraintId, 3>>);
        static_assert(std::same_as<VariableMap<std::string>, Keyed<Variable, std::string>>);
        static_assert(std::same_as<BinaryMap<Opening>, Keyed<BinaryVariable, Opening>>);
        static_assert(std::same_as<ConstraintMap<int>, Keyed<ConstraintId, int>>);

        // Whether `sum(collection)` is an expression. Each is asked through a concept, since outside a template a
        // requirement that cannot be met is an error and not an answer.
        template<typename C>
        concept Summed = requires(const C& collection) { hylix::sum(collection); };

        // An array or a map of constraints is no expression, and is not summed.
        static_assert(Summed<VariableArray<2>> && Summed<BinaryArray<1>> && Summed<VariableMap<int>>);
        static_assert(!Summed<ConstraintArray<2>> && !Summed<ConstraintMap<int>>);

        // Whether `at_least_one(literals)` and `exactly(1, literals)` are expressions.
        template<typename R>
        concept TakenByAtLeastOne = requires(R&& literals) { at_least_one(std::forward<R>(literals)); };

        template<typename R>
        concept TakenByExactly = requires(R&& literals) { exactly(std::size_t{1}, std::forward<R>(literals)); };

        // The binaries of an array, a slice of one and a selection of a map are literals; continuous variables are
        // refused at the helper's signature.
        static_assert(TakenByAtLeastOne<BinaryArray<2>&> && TakenByAtLeastOne<const BinaryArray<1>&>);
        static_assert(TakenByAtLeastOne<BinaryArray<1>> && TakenByExactly<BinaryArray<3>>);
        static_assert(TakenByAtLeastOne<decltype(std::declval<const BinaryArray<2>&>()[0, kAll])>);
        static_assert(TakenByAtLeastOne<decltype(std::declval<const BinaryMap<Opening>&>().select(0, kAll))>);
        static_assert(TakenByAtLeastOne<const BinaryMap<Opening>&>);
        static_assert(!TakenByAtLeastOne<VariableArray<2>&> && !TakenByAtLeastOne<VariableArray<1>>);
        static_assert(!TakenByAtLeastOne<decltype(std::declval<const VariableArray<2>&>()[0, kAll])>);
        static_assert(!TakenByAtLeastOne<decltype(std::declval<const VariableMap<Opening>&>().select(0, kAll))>);
        static_assert(!TakenByAtLeastOne<const VariableMap<Opening>&> && !TakenByExactly<VariableArray<1>&>);
        static_assert(!TakenByAtLeastOne<ConstraintArray<1>&>);

        // The terms of each binary of `variables`, each of coefficient 1.
        template<typename R>
            requires(std::ranges::input_range<R> && std::same_as<std::ranges::range_value_t<R>, BinaryVariable>)
        AppendedTerms each_of(R&& variables)
        {
            AppendedTerms appended;
            for (const BinaryVariable variable : variables)
            {
                appended.terms.push_back(AppendedTerm{
                    .variable = variable.id(),
                    .coefficient = 1.0,
                });
            }
            return appended;
        }

        TEST(CollectionsTest, TheLogicHelpersTakeAnArrayOfBinariesAndASliceOfOne)
        {
            const BinaryArray<2> open(IdBlock<VariableId>(VariableId{0}, 6), Extents{2, 3});

            EXPECT_EQ(terms_of(at_least_one(open).expression()), each_of(open));
            EXPECT_EQ(terms_of(at_least_one(open).expression()).terms.size(), std::size_t{6});
            EXPECT_EQ(at_least_one(open).bounds(), Bounds::at_least(1));
            EXPECT_EQ(terms_of(exactly_one(open[1, kAll]).expression()), each_of(open[1, kAll]));
            EXPECT_EQ(terms_of(at_most(2, open[kAll, Slice{1, 2}]).expression()), each_of(open[kAll, Slice{1, 2}]));
            EXPECT_EQ(at_most(2, open[kAll, Slice{1, 2}]).bounds(), Bounds::at_most(2));
        }

        TEST(CollectionsTest, TheLogicHelpersTakeASelectionOfAMapOfBinaries)
        {
            const std::vector<int> depots = {0, 1, 2};
            const std::vector<int> customers = {0, 1};
            const BinaryMap<Opening> open(IdBlock<VariableId>(VariableId{10}, 6), product(depots, customers));

            EXPECT_EQ(terms_of(exactly_one(open.select(kAll, 1)).expression()), each_of(open.select(kAll, 1)));
            EXPECT_EQ(terms_of(exactly_one(open.select(kAll, 1)).expression()).terms.size(), std::size_t{3});
            EXPECT_EQ(exactly_one(open.select(kAll, 1)).bounds(), Bounds::equal(1));
            EXPECT_EQ(terms_of(at_least_one(open).expression()), each_of(open));
        }

        TEST(CollectionsTest, ASumOfAnArrayIsCompared)
        {
            const VariableArray<2> flow(IdBlock<VariableId>(VariableId{0}, 4), Extents{2, 2});

            const auto capacity = hylix::sum(flow[kAll, 0]) <= 10;

            EXPECT_EQ(capacity.bounds(), Bounds::at_most(10));
            EXPECT_EQ(terms_of(capacity.expression()).terms.size(), std::size_t{2});
            EXPECT_EQ(terms_of(capacity.expression()).terms.at(1).variable, VariableId{2});
        }

    } // namespace
} // namespace hylix
