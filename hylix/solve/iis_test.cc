// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What an irreducible infeasible subsystem is, by its type, and how its parts and its refusals print. What a model
// finds is tested through the model, in `model/model_analysis_test.cc`: a subsystem is made by a model alone.

#include <concepts>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <type_traits>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/iis.h"

namespace hylix
{
    namespace
    {

        static_assert(std::copyable<Iis> && !std::is_default_constructible_v<Iis>);
        static_assert(
            std::same_as<decltype(std::declval<const Iis&>().variables()), std::span<const IisMember<Variable>>>);
        static_assert(
            std::same_as<decltype(std::declval<const Iis&>().constraints()), std::span<const IisMember<ConstraintId>>>);
        static_assert(std::ranges::contiguous_range<std::span<const IisMember<Variable>>> &&
                      std::ranges::borrowed_range<std::span<const IisMember<Variable>>>);
        static_assert(std::same_as<decltype(std::declval<const Iis&>().bound(std::declval<Variable>())),
                                   std::optional<IisBound>>);
        static_assert(std::same_as<decltype(std::declval<const Iis&>().bound(std::declval<ConstraintId>())),
                                   std::optional<IisBound>>);
        static_assert(std::is_trivially_copyable_v<IisMember<Variable>>);
        static_assert(std::formattable<IisBound, char> && std::formattable<IisReduction, char> &&
                      std::formattable<IisError, char>);

        TEST(IisBoundTest, EachBoundPrintsAsItsWord)
        {
            std::ostringstream stream;
            stream << IisBound::kBoth;

            EXPECT_EQ(absl::StrCat(IisBound::kLower), "lower");
            EXPECT_EQ(absl::StrCat(IisBound::kUpper), "upper");
            EXPECT_EQ(std::format("{}", IisBound::kLower), "lower");
            EXPECT_EQ(stream.str(), "both");
            EXPECT_EQ(absl::StrCat(static_cast<IisBound>(7)), "7");
        }

        TEST(IisReductionTest, EachReductionPrintsAsWhatItSays)
        {
            std::ostringstream stream;
            stream << IisReduction::kStoppedByTimeLimit;

            EXPECT_EQ(absl::StrCat(IisReduction::kIrreducible), "irreducible");
            EXPECT_EQ(std::format("{}", IisReduction::kNotReduced), "not reduced");
            EXPECT_EQ(stream.str(), "reduction stopped by its time limit");
            EXPECT_EQ(absl::StrCat(static_cast<IisReduction>(9)), "9");
        }

        TEST(IisErrorTest, EachErrorPrintsAsASentence)
        {
            std::ostringstream stream;
            stream << IisError::kTimeLimit;

            EXPECT_EQ(stream.str(), "the search for an infeasible subsystem ran out of its time limit");
            EXPECT_EQ(absl::StrCat(IisError::kNoneFound), "the strategy of the search found no infeasible subsystem");
            EXPECT_EQ(absl::StrCat(IisError::kNotProven), "highs could not prove infeasible the subsystem it found");
            EXPECT_EQ(absl::StrCat(IisError::kNotReproduced),
                      "the search could not reproduce the infeasibility highs found in the model");
            EXPECT_EQ(absl::StrCat(IisError::kUnsettled), "highs could not settle whether the model is infeasible");
            EXPECT_EQ(absl::StrCat(IisError::kFreeConstraint),
                      "highs cannot reduce a subsystem of a model that holds a constraint with no bound; remove the "
                      "constraint");
            EXPECT_EQ(std::format("{}", IisError::kReductionOfMixedInteger),
                      "highs cannot reduce a subsystem of a mixed-integer model");
        }

        TEST(IisErrorTest, AnErrorHashesAsItsValue)
        {
            EXPECT_NE(absl::Hash<IisError>{}(IisError::kTimeLimit), absl::Hash<IisError>{}(IisError::kNoneFound));
        }

    } // namespace
} // namespace hylix
