// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The parts of a basis that need no model: how a status and a refusal print, which values are statuses, and what a
// walk of a side of a basis is. A basis itself is taken from a solved model, and is tested with the model's starts.

#include <array>
#include <format>
#include <functional>
#include <sstream>
#include <string>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/basis.h"

namespace hylix
{
    namespace
    {
        TEST(BasisStatusTest, EachStatusPrintsAsItsWords)
        {
            EXPECT_EQ(absl::StrCat(BasisStatus::kAtLower), "at lower");
            EXPECT_EQ(absl::StrCat(BasisStatus::kBasic), "basic");
            EXPECT_EQ(absl::StrCat(BasisStatus::kAtUpper), "at upper");
            EXPECT_EQ(absl::StrCat(BasisStatus::kFreeAtZero), "free at zero");
            EXPECT_EQ(absl::StrCat(BasisStatus::kNonbasic), "nonbasic");
        }

        TEST(BasisStatusTest, EveryWayOfPrintingGivesTheSameText)
        {
            std::ostringstream stream;
            stream << BasisStatus::kAtUpper;

            EXPECT_EQ(stream.str(), "at upper");
            EXPECT_EQ(std::format("{}", BasisStatus::kFreeAtZero), "free at zero");
            EXPECT_EQ(std::format("[{:>8}]", BasisStatus::kBasic), "[   basic]");
        }

        TEST(BasisStatusTest, AValueThatIsNoEnumeratorPrintsAsItsNumberAndIsNoStatus)
        {
            const auto stray = static_cast<BasisStatus>(9);

            EXPECT_EQ(absl::StrCat(stray), "9");
            EXPECT_FALSE(is_enumerator(stray));
            EXPECT_TRUE(is_enumerator(BasisStatus::kNonbasic));
            EXPECT_TRUE(is_enumerator(BasisStatus::kAtLower));
        }

        TEST(BasisBreachTest, ABreachPrintsAsItsSentence)
        {
            const BasisBreach breach{
                .part = BasisPart::kConstraints,
                .text = "the basis holds 2 constraints",
            };
            std::ostringstream stream;
            stream << breach;

            EXPECT_EQ(absl::StrCat(breach), "the basis holds 2 constraints");
            EXPECT_EQ(stream.str(), "the basis holds 2 constraints");
            EXPECT_EQ(std::format("{}", breach), "the basis holds 2 constraints");
        }

        TEST(BasisPartTest, EachPartPrintsAsItsWordEveryWay)
        {
            std::ostringstream stream;
            stream << BasisPart::kConstraints;

            EXPECT_EQ(absl::StrCat(BasisPart::kVariables), "variables");
            EXPECT_EQ(stream.str(), "constraints");
            EXPECT_EQ(std::format("{}", BasisPart::kVariables), "variables");
        }

        TEST(BasisBreachTest, EqualBreachesHashAlikeAndStdHashHashesAsTheHookDoes)
        {
            const BasisBreach breach{.part = BasisPart::kVariables, .text = "a"};
            const BasisBreach same{.part = BasisPart::kVariables, .text = "a"};
            const BasisBreach other_part{.part = BasisPart::kConstraints, .text = "a"};
            const BasisBreach other_text{.part = BasisPart::kVariables, .text = "b"};

            EXPECT_EQ(absl::Hash<BasisBreach>{}(breach), absl::Hash<BasisBreach>{}(same));
            EXPECT_NE(absl::Hash<BasisBreach>{}(breach), absl::Hash<BasisBreach>{}(other_part));
            EXPECT_NE(absl::Hash<BasisBreach>{}(breach), absl::Hash<BasisBreach>{}(other_text));
            EXPECT_EQ(std::hash<BasisBreach>{}(breach), absl::Hash<BasisBreach>{}(breach));
        }

        TEST(BasisEntriesTest, ASideOfABasisIsWalkedByPlaceWithItsHandles)
        {
            const std::array<VariableId, 2> ids = {VariableId{3}, VariableId{1}};
            const std::array<BasisStatus, 2> statuses = {BasisStatus::kBasic, BasisStatus::kAtUpper};

            const BasisEntries<Variable> entries(ids, statuses);

            EXPECT_EQ(entries.size(), 2);
            EXPECT_EQ(entries[0].handle.id(), VariableId{3});
            EXPECT_EQ(entries[1].status, BasisStatus::kAtUpper);
            EXPECT_TRUE(BasisEntries<Variable>().empty());
        }
#if HYLIX_ASSERTIONS_ON

        TEST(BasisEntriesDeathTest, ASideOfIdsAndStatusesOfTwoLengthsDies)
        {
            const std::array<VariableId, 2> ids = {VariableId{3}, VariableId{1}};
            const std::array<BasisStatus, 1> statuses = {BasisStatus::kBasic};

            EXPECT_DEATH(static_cast<void>(BasisEntries<Variable>(ids, statuses)),
                         "called `BasisEntries::BasisEntries` with 2 ids and 1 statuses");
            EXPECT_DEATH(static_cast<void>(BasisEntryReader<Variable>(ids, statuses)),
                         "called `BasisEntryReader::BasisEntryReader` with 2 ids and 1 statuses");
        }

#endif

    } // namespace
} // namespace hylix
