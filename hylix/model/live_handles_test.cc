// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <ranges>
#include <span>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/live_handles.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;

        static_assert(std::ranges::random_access_range<LiveVariables> && std::ranges::sized_range<LiveVariables>);
        static_assert(std::ranges::random_access_range<LiveConstraints> && std::ranges::sized_range<LiveConstraints>);
        static_assert(std::ranges::borrowed_range<LiveVariables> && std::ranges::view<LiveVariables>);
        static_assert(std::same_as<std::ranges::range_value_t<LiveVariables>, Variable>);
        static_assert(std::same_as<std::ranges::range_value_t<LiveConstraints>, ConstraintId>);
        static_assert(std::same_as<std::ranges::iterator_t<LiveVariables>, LiveVariablesIterator>);

        TEST(LiveHandlesTest, ItWalksTheHandleOfEachIdInTheOrderOfThePositions)
        {
            const std::vector<VariableId> ids = {VariableId{0}, VariableId{3}, VariableId{4}};
            const LiveVariables variables(ids);
            std::vector<std::size_t> walked;

            for (const Variable variable : variables)
            {
                walked.push_back(variable.id().value());
            }

            EXPECT_THAT(walked, ElementsAre(0, 3, 4));
            EXPECT_EQ(variables.size(), 3);
            EXPECT_EQ(variables[1].id(), VariableId{3});
        }

        TEST(LiveHandlesTest, AConstraintIsItsOwnHandle)
        {
            const std::vector<ConstraintId> ids = {ConstraintId{2}, ConstraintId{5}};

            const LiveConstraints constraints(ids);

            EXPECT_THAT(constraints, ElementsAre(ConstraintId{2}, ConstraintId{5}));
        }

        TEST(LiveHandlesTest, ADefaultViewIsEmpty)
        {
            const LiveVariables variables;

            EXPECT_TRUE(variables.empty());
            EXPECT_EQ(variables.begin(), variables.end());
        }

#if HYLIX_ASSERTIONS_ON

        TEST(LiveHandlesDeathTest, ReadingPastTheLastDies)
        {
            const std::vector<VariableId> ids = {VariableId{0}};
            const LiveVariables variables(ids);

            EXPECT_DEATH(static_cast<void>(variables.begin()[1]),
                         "called `LiveHandleReader::read` at position 1, past the 1 live elements");
        }

#endif

    } // namespace
} // namespace hylix
