// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A value per id of a set of ids that increase: what it holds, how it is looked up, and the checks of its making
// and its reads.

#include <concepts>
#include <span>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/id_table.h"

namespace hylix
{
    namespace
    {

        static_assert(std::copyable<IdTable<VariableId, double>>);

        // The ids 1, 4 and 6, with the values 10, 40 and 60.
        IdTable<VariableId, double> table()
        {
            return IdTable<VariableId, double>({VariableId{1}, VariableId{4}, VariableId{6}}, {10.0, 40.0, 60.0});
        }

        TEST(IdTableTest, HoldsAValuePerIdAndLooksItUp)
        {
            const IdTable<VariableId, double> held = table();

            EXPECT_EQ(held.size(), 3U);
            EXPECT_TRUE(held.holds(VariableId{4}));
            EXPECT_FALSE(held.holds(VariableId{5}));
            EXPECT_FALSE(held.holds(VariableId{}));
            EXPECT_EQ(held[VariableId{6}], 60.0);
            EXPECT_EQ(held.ids()[1], VariableId{4});
            EXPECT_EQ(held.values()[0], 10.0);
        }

        TEST(IdTableTest, AValueIsWrittenAtItsId)
        {
            IdTable<VariableId, double> held = table();

            held[VariableId{4}] = -1.0;

            EXPECT_EQ(held[VariableId{4}], -1.0);
            EXPECT_EQ(held[VariableId{1}], 10.0);
        }

#if HYLIX_ASSERTIONS_ON
        TEST(IdTableDeathTest, ATableOfIdsThatDoNotIncreaseOrOfTwoLengthsDies)
        {
            EXPECT_DEATH(static_cast<void>(IdTable<VariableId, double>({VariableId{1}, VariableId{4}}, {1.0})),
                         "called `IdTable::IdTable` with 2 ids and 1 values");
            EXPECT_DEATH(static_cast<void>(IdTable<VariableId, double>({VariableId{4}, VariableId{1}}, {1.0, 2.0})),
                         "called `IdTable::IdTable` with ids that do not increase: variable 1 stands after variable "
                         "4");
        }

        TEST(IdTableDeathTest, AReadOfAnIdItHoldsNoValueForDies)
        {
            const IdTable<VariableId, double> held = table();

            EXPECT_DEATH(static_cast<void>(held[VariableId{5}]),
                         "called `IdTable::operator\\[\\]` with variable 5, which the table holds no value for");
        }
#endif

    } // namespace
} // namespace hylix
