// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <format>
#include <sstream>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    namespace
    {
        // An entry by id and one by position are of two types, and neither becomes the other.
        static_assert(!std::is_convertible_v<Entry<VariableId>, Entry<Column>>);
        static_assert(!std::is_convertible_v<Entry<Column>, Entry<VariableId>>);
        static_assert(!std::is_constructible_v<Entry<Column>, Entry<VariableId>>);
        static_assert(std::is_trivially_copyable_v<Entry<VariableId>> && std::is_aggregate_v<Entry<VariableId>>);
        static_assert(sizeof(Entry<ConstraintId>) == 2 * sizeof(double));

        TEST(EntryTest, HoldsItsIdAndItsValue)
        {
            const Entry<VariableId> entry{
                .id = VariableId{3},
                .value = 2.5,
            };

            EXPECT_EQ(entry.id, VariableId{3});
            EXPECT_EQ(entry.value, 2.5);
        }

        TEST(EntryTest, TwoEntriesAreEqualWhereTheirIdsAndValuesAre)
        {
            const Entry<Row> first{
                .id = Row{1},
                .value = 2.0,
            };
            const Entry<Row> same{
                .id = Row{1},
                .value = 2.0,
            };
            const Entry<Row> other_value{
                .id = Row{1},
                .value = 3.0,
            };
            const Entry<Row> other_row{
                .id = Row{2},
                .value = 2.0,
            };

            EXPECT_EQ(first, same);
            EXPECT_NE(first, other_value);
            EXPECT_NE(first, other_row);
        }

        TEST(EntryTest, PrintsItsIdAndItsValueThroughEveryHook)
        {
            const Entry<ConstraintId> entry{
                .id = ConstraintId{4},
                .value = -0.1,
            };
            std::ostringstream stream;
            stream << entry;

            EXPECT_EQ(absl::StrCat(entry), "constraint 4: -0.1");
            EXPECT_EQ(std::format("{}", entry), "constraint 4: -0.1");
            EXPECT_EQ(stream.str(), "constraint 4: -0.1");
        }

        TEST(EntryTest, PrintsAValueWithEveryDigitItNeeds)
        {
            const Entry<Column> entry{
                .id = Column{0},
                .value = 1.0 / 3.0,
            };

            EXPECT_EQ(absl::StrCat(entry), "column 0: 0.3333333333333333");
        }
    } // namespace
} // namespace hylix
