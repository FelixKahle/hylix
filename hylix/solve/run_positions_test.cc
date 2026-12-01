// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstdint>
#include <string>
#include <type_traits>

#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"
#include "hylix/solve/run_positions.h"

namespace hylix
{
    namespace
    {

        static_assert(std::is_trivially_copyable_v<RunPositions>);

        // Four variables, the second removed, and two constraints.
        constexpr std::array<std::int32_t, 4> kColumns = {0, -1, 1, 2};
        constexpr std::array<std::int32_t, 2> kRows = {1, 0};

        TEST(RunPositionsTest, AVariableStandsAtItsColumn)
        {
            const RunPositions positions(kColumns, kRows);

            EXPECT_EQ(positions.position_of(VariableId{0}), Column{0});
            EXPECT_EQ(positions.position_of(VariableId{2}), Column{1});
            EXPECT_EQ(positions.position_of(VariableId{3}), Column{2});
            EXPECT_TRUE(positions.is_live(VariableId{3}));
            EXPECT_FALSE(positions.is_live(VariableId{1}));
        }

        TEST(RunPositionsTest, AConstraintStandsAtItsRow)
        {
            const RunPositions positions(kColumns, kRows);

            EXPECT_EQ(positions.position_of(ConstraintId{0}), Row{1});
            EXPECT_EQ(positions.position_of(ConstraintId{1}), Row{0});
            EXPECT_FALSE(positions.is_live(ConstraintId{2}));
            EXPECT_EQ(positions.why_not_live(ConstraintId{2}), "which was never given; 2 have been");
        }

#if HYLIX_ASSERTIONS_ON
        TEST(RunPositionsDeathTest, AnIdNotGivenWhenTheModelWasSolvedEndsTheProgram)
        {
            const RunPositions positions(kColumns, kRows);

            EXPECT_DEATH(static_cast<void>(positions.position_of(VariableId{4})),
                         "called `RunPositions::position_of` with variable 4, which was never given; 4 have been");
            EXPECT_DEATH(static_cast<void>(positions.position_of(ConstraintId{2})),
                         "called `RunPositions::position_of` with constraint 2, which was never given; 2 have been");
        }

        TEST(RunPositionsDeathTest, AnIdRemovedWhenTheModelWasSolvedEndsTheProgram)
        {
            const RunPositions positions(kColumns, kRows);

            EXPECT_DEATH(static_cast<void>(positions.position_of(VariableId{1})),
                         "called `RunPositions::position_of` with variable 1, which was removed");
        }
#endif

    } // namespace
} // namespace hylix
