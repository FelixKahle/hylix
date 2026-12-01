// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <ranges>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/expression/evaluation.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/truth_table.h"

namespace hylix::testing
{
    namespace
    {

        static_assert(Point<TruthRow>);
        static_assert(std::is_trivially_copyable_v<TruthRow>);
        static_assert(std::ranges::random_access_range<TruthTableRows> && std::ranges::sized_range<TruthTableRows>);

        TEST(TruthTableTest, ATableOfNoLiteralsHasTheOneEmptyRow)
        {
            const TruthTableRows table = truth_table(0);

            ASSERT_EQ(table.size(), 1U);
            EXPECT_EQ(table[0].size(), 0U);
            EXPECT_EQ(table[0].one_count(), 0U);
        }

        TEST(TruthTableTest, ATableHasARowForEveryAssignment)
        {
            for (std::size_t literal_count = 0; literal_count <= 6; ++literal_count)
            {
                const TruthTableRows table = truth_table(literal_count);
                std::set<std::string> seen;

                for (const TruthRow row : table)
                {
                    EXPECT_EQ(row.size(), literal_count);
                    seen.insert(absl::StrCat(row));
                }

                EXPECT_EQ(table.size(), std::size_t{1} << literal_count);
                EXPECT_EQ(seen.size(), std::size_t{1} << literal_count);
            }
        }

        TEST(TruthTableTest, TheRowsCountUpwardTheFirstLiteralFastest)
        {
            const TruthTableRows table = truth_table(2);
            std::vector<std::string> texts;

            for (const TruthRow row : table)
            {
                texts.push_back(absl::StrCat(row));
            }

            EXPECT_EQ(texts, (std::vector<std::string>{"[0, 0]", "[1, 0]", "[0, 1]", "[1, 1]"}));
        }

        TEST(TruthTableTest, ARowGivesEachLiteralItsValue)
        {
            const TruthRow row = truth_table(3)[5];

            EXPECT_TRUE(row.is_one(0));
            EXPECT_FALSE(row.is_one(1));
            EXPECT_TRUE(row.is_one(2));
            EXPECT_EQ(row.one_count(), 2U);
            EXPECT_EQ(absl::StrCat(row), "[1, 0, 1]");
        }

        TEST(TruthTableTest, ARowIsAPointOfTheVariablesOfIdsFromZero)
        {
            const TruthRow row = truth_table(3)[6];

            EXPECT_EQ(row[Variable(VariableId{0})], 0.0);
            EXPECT_EQ(row[Variable(VariableId{1})], 1.0);
            EXPECT_EQ(row[Variable(VariableId{2})], 1.0);
            EXPECT_EQ(evaluate(Variable(VariableId{1}), row), 1.0);
        }

        TEST(TruthTableTest, TheOnesOfEveryRowAreCounted)
        {
            std::size_t ones = 0;

            for (const TruthRow row : truth_table(4))
            {
                ones += row.one_count();
            }

            // Each of the four literals is 1 in half of the sixteen rows.
            EXPECT_EQ(ones, 32U);
        }

#if HYLIX_ASSERTIONS_ON
        TEST(TruthTableDeathTest, ATableOfTooManyLiteralsEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(truth_table(17)), "called `truth_table` with 17 literals, more than 16");
        }

        TEST(TruthTableDeathTest, APositionPastTheRowEndsTheProgram)
        {
            const TruthRow row = truth_table(2)[1];

            EXPECT_DEATH(static_cast<void>(row.is_one(2)),
                         "called `TruthRow::is_one` with position 2, past 2 literals");
        }

        TEST(TruthTableDeathTest, AVariablePastTheRowEndsTheProgram)
        {
            const TruthRow row = truth_table(2)[1];

            EXPECT_DEATH(static_cast<void>(row[Variable(VariableId{2})]),
                         "called `TruthRow::operator\\[\\]` with variable 2, past 2 literals");
        }

        TEST(TruthTableDeathTest, ARowOfTooManyLiteralsEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(TruthRow(0, 17)),
                         "called `TruthRow::TruthRow` with 17 literals, more than 16");
        }

        TEST(TruthTableDeathTest, ARowMadeOfMoreOnesThanLiteralsEndsTheProgram)
        {
            const TruthRowOf row_of{
                .literal_count = 2,
            };

            EXPECT_DEATH(static_cast<void>(row_of(4)),
                         "called `TruthRowOf::operator\\(\\)` with the ones 4, past 2 literals");
        }

        TEST(TruthTableDeathTest, ARowOfMoreOnesThanLiteralsEndsTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(TruthRow(4, 2)),
                         "called `TruthRow::TruthRow` with the ones 4, past 2 literals");
        }
#endif

    } // namespace
} // namespace hylix::testing
