// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstdint>
#include <limits>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/backend/row_assembly.h"
#include "hylix/foundation/attributes.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        // The merged row an assembly emits, as two columns.
        struct Emitted
        {
            std::vector<std::int32_t> columns;
            std::vector<double> values;
        };

        Emitted emit_from(RowAssembly& assembly)
        {
            Emitted emitted;
            assembly.emit(emitted.columns, emitted.values);
            return emitted;
        }

        TEST(RowAssemblyTest, ARowLeavesInTheOrderItsColumnsWereFirstNamed)
        {
            RowAssembly assembly;
            assembly.resize(6);

            assembly.add(Column{4}, 1.0);
            assembly.add(Column{1}, 2.0);
            assembly.add(Column{5}, 3.0);
            const Emitted emitted = emit_from(assembly);

            EXPECT_THAT(emitted.columns, ElementsAre(4, 1, 5));
            EXPECT_THAT(emitted.values, ElementsAre(1.0, 2.0, 3.0));
        }

        TEST(RowAssemblyTest, AColumnNamedTwiceLeavesOnceWithTheSumAtItsFirstPlace)
        {
            RowAssembly assembly;
            assembly.resize(3);

            assembly.add(Column{2}, 1.0);
            assembly.add(Column{0}, 4.0);
            assembly.add(Column{2}, 2.5);
            const Emitted emitted = emit_from(assembly);

            EXPECT_THAT(emitted.columns, ElementsAre(2, 0));
            EXPECT_THAT(emitted.values, ElementsAre(3.5, 4.0));
        }

        TEST(RowAssemblyTest, AColumnWhoseTermsCancelAndAnExactZeroDoNotLeave)
        {
            RowAssembly assembly;
            assembly.resize(3);

            assembly.add(Column{0}, 1.0);
            assembly.add(Column{1}, 0.0);
            assembly.add(Column{2}, 2.0);
            assembly.add(Column{0}, -1.0);
            const Emitted emitted = emit_from(assembly);

            EXPECT_THAT(emitted.columns, ElementsAre(2));
            EXPECT_THAT(emitted.values, ElementsAre(2.0));
        }

        TEST(RowAssemblyTest, EmittingResetsItForTheNextRow)
        {
            RowAssembly assembly;
            assembly.resize(3);
            assembly.add(Column{0}, 1.0);
            assembly.add(Column{1}, 1.0);
            emit_from(assembly);

            assembly.add(Column{1}, 5.0);
            const Emitted emitted = emit_from(assembly);

            EXPECT_THAT(emitted.columns, ElementsAre(1));
            EXPECT_THAT(emitted.values, ElementsAre(5.0));
        }

        TEST(RowAssemblyTest, AnEmptyRowEmitsNothing)
        {
            RowAssembly assembly;
            assembly.resize(2);

            const Emitted emitted = emit_from(assembly);

            EXPECT_THAT(emitted.columns, IsEmpty());
            EXPECT_THAT(emitted.values, IsEmpty());
        }

        TEST(RowAssemblyTest, ASumThatIsNotANumberLeavesAsItIs)
        {
            const double infinity = std::numeric_limits<double>::infinity();
            RowAssembly assembly;
            assembly.resize(2);

            assembly.add(Column{0}, infinity);
            assembly.add(Column{1}, infinity);
            assembly.add(Column{1}, -infinity);
            const Emitted emitted = emit_from(assembly);

            EXPECT_THAT(emitted.columns, ElementsAre(0, 1));
            EXPECT_EQ(emitted.values[0], infinity);
            EXPECT_TRUE(emitted.values[1] != emitted.values[1]);
        }

        TEST(RowAssemblyTest, ItHoldsAsManyColumnsAsItWasResizedTo)
        {
            RowAssembly assembly;

            assembly.resize(4);

            EXPECT_EQ(assembly.column_count(), 4);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(RowAssemblyDeathTest, AColumnPastTheOnesItHoldsDies)
        {
            RowAssembly assembly;
            assembly.resize(3);

            EXPECT_DEATH(assembly.add(Column{3}, 1.0), "called `RowAssembly::add` with column 3, past the 3 it holds");
        }

        TEST(RowAssemblyDeathTest, ResizingWithARowPendingDies)
        {
            RowAssembly assembly;
            assembly.resize(3);
            assembly.add(Column{0}, 1.0);

            EXPECT_DEATH(assembly.resize(5), "called `RowAssembly::resize` with 1 columns of a row not yet emitted");
        }

#endif

    } // namespace
} // namespace hylix
