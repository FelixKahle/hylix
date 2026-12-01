// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Why a model refuses an indicator, by its type: how its cases and the ends of an activity print, the sentence each
// maker writes with its values, and how a refusal compares and hashes. Which refusal `Model::add_indicator` gives is
// tested in `model/model_logic_test.cc`.

#include <concepts>
#include <format>
#include <functional>
#include <sstream>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/typed_index.h"
#include "hylix/model/indicator_refusal.h"

namespace hylix
{
    namespace
    {
        static_assert(std::regular<IndicatorRefusal>);
        static_assert(std::formattable<IndicatorRefusal, char> && std::formattable<ActivityEnd, char> &&
                      std::formattable<IndicatorFailure, char>);

        TEST(ActivityEndTest, EachEndPrintsAsItsWordEveryWay)
        {
            std::ostringstream stream;
            stream << ActivityEnd::kGreatest;

            EXPECT_EQ(absl::StrCat(ActivityEnd::kLeast), "least");
            EXPECT_EQ(stream.str(), "greatest");
            EXPECT_EQ(std::format("{}", ActivityEnd::kLeast), "least");
            EXPECT_EQ(absl::StrCat(static_cast<ActivityEnd>(5)), "5");
        }

        TEST(IndicatorFailureTest, EachFailurePrintsAsItsWordsEveryWay)
        {
            std::ostringstream stream;
            stream << IndicatorFailure::kBoundBeyondLimit;

            EXPECT_EQ(absl::StrCat(IndicatorFailure::kInfiniteEnd), "infinite end");
            EXPECT_EQ(absl::StrCat(IndicatorFailure::kCoefficientBeyondLimit), "coefficient beyond limit");
            EXPECT_EQ(stream.str(), "bound beyond limit");
            EXPECT_EQ(std::format("{}", IndicatorFailure::kInfiniteEnd), "infinite end");
            EXPECT_EQ(absl::StrCat(static_cast<IndicatorFailure>(9)), "9");
        }

        TEST(IndicatorRefusalTest, AnInfiniteEndNamesTheEndAndTheVariable)
        {
            const IndicatorRefusal above = IndicatorRefusal::infinite_end(ActivityEnd::kGreatest, VariableId{3});
            const IndicatorRefusal below = IndicatorRefusal::infinite_end(ActivityEnd::kLeast, VariableId{0});

            EXPECT_EQ(above.failure, IndicatorFailure::kInfiniteEnd);
            EXPECT_EQ(above.end, ActivityEnd::kGreatest);
            EXPECT_EQ(above.text,
                      "the expression has no greatest value within the bounds of its variables: "
                      "variable 3 makes it grow without end");
            EXPECT_EQ(below.text,
                      "the expression has no least value within the bounds of its variables: variable 0 "
                      "makes it fall without end");
        }

        TEST(IndicatorRefusalTest, ANumberBeyondItsLimitNamesTheNumberAndTheLimit)
        {
            const IndicatorRefusal coefficient =
                IndicatorRefusal::coefficient_beyond_limit(ActivityEnd::kGreatest, VariableId{2}, 2.5e16, 1e15);
            const IndicatorRefusal bound = IndicatorRefusal::bound_beyond_limit(ActivityEnd::kLeast, -2.5e20, 1e20);

            EXPECT_EQ(coefficient.failure, IndicatorFailure::kCoefficientBeyondLimit);
            EXPECT_EQ(coefficient.text,
                      "the row at the greatest value of the expression needs the coefficient "
                      "2.5e+16 for variable 2, not below the large matrix value 1e+15 of "
                      "the model in size");
            EXPECT_EQ(bound.failure, IndicatorFailure::kBoundBeyondLimit);
            EXPECT_EQ(bound.end, ActivityEnd::kLeast);
            EXPECT_EQ(bound.text,
                      "the row at the least value of the expression needs the bound -2.5e+20, not below "
                      "the infinite bound 1e+20 of the model in size");
        }

        TEST(IndicatorRefusalTest, ARefusalPrintsAsItsSentenceEveryWay)
        {
            const IndicatorRefusal refusal = IndicatorRefusal::infinite_end(ActivityEnd::kGreatest, VariableId{3});
            std::ostringstream stream;
            stream << refusal;

            EXPECT_EQ(absl::StrCat(refusal), refusal.text);
            EXPECT_EQ(stream.str(), refusal.text);
            EXPECT_EQ(std::format("{}", refusal), refusal.text);
        }

        TEST(IndicatorRefusalTest, RefusalsAreEqualAndHashAlikeWhereTheirMembersAre)
        {
            const IndicatorRefusal refusal = IndicatorRefusal::infinite_end(ActivityEnd::kGreatest, VariableId{3});
            const IndicatorRefusal same = IndicatorRefusal::infinite_end(ActivityEnd::kGreatest, VariableId{3});
            const IndicatorRefusal other_end = IndicatorRefusal::infinite_end(ActivityEnd::kLeast, VariableId{3});
            const IndicatorRefusal other_variable =
                IndicatorRefusal::infinite_end(ActivityEnd::kGreatest, VariableId{4});

            EXPECT_EQ(refusal, same);
            EXPECT_NE(refusal, other_end);
            EXPECT_NE(refusal, other_variable);
            EXPECT_EQ(absl::Hash<IndicatorRefusal>{}(refusal), absl::Hash<IndicatorRefusal>{}(same));
            EXPECT_NE(absl::Hash<IndicatorRefusal>{}(refusal), absl::Hash<IndicatorRefusal>{}(other_end));
            EXPECT_EQ(std::hash<IndicatorRefusal>{}(refusal), absl::Hash<IndicatorRefusal>{}(refusal));
        }
    } // namespace
} // namespace hylix
