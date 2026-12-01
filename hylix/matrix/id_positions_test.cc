// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstdint>
#include <string>
#include <type_traits>

#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/id_positions.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    namespace
    {
        static_assert(std::is_trivially_copyable_v<IdPositions<VariableId, Column>>);

        // Four variables given, the second removed.
        constexpr std::array<std::int32_t, 4> kColumns = {0, -1, 1, 2};

        TEST(IdPositionsTest, GivesThePositionOfEachLiveId)
        {
            const IdPositions<VariableId, Column> positions(kColumns);

            EXPECT_EQ(positions.position_of(VariableId{0}), Column{0});
            EXPECT_EQ(positions.position_of(VariableId{2}), Column{1});
            EXPECT_EQ(positions.position_of(VariableId{3}), Column{2});
        }

        TEST(IdPositionsTest, AnIdIsLiveWhereGivenAndNotRemoved)
        {
            const IdPositions<VariableId, Column> positions(kColumns);

            EXPECT_TRUE(positions.is_live(VariableId{0}));
            EXPECT_TRUE(positions.is_live(VariableId{3}));
            EXPECT_FALSE(positions.is_live(VariableId{1}));
            EXPECT_FALSE(positions.is_live(VariableId{4}));
            EXPECT_FALSE(positions.is_live(VariableId{}));
            EXPECT_EQ(positions.given_count(), 4U);
        }

        TEST(IdPositionsTest, SaysWhyAnIdIsNotLive)
        {
            const IdPositions<VariableId, Column> positions(kColumns);

            EXPECT_EQ(positions.why_not_live(VariableId{4}), "which was never given; 4 have been");
            EXPECT_EQ(positions.why_not_live(VariableId{1}), "which was removed");
            EXPECT_EQ(positions.why_not_live(VariableId{0}), "which is live");
        }

#if HYLIX_ASSERTIONS_ON

        TEST(IdPositionsDeathTest, AnIdNeverGivenDies)
        {
            const IdPositions<ConstraintId, Row> positions(kColumns);

            EXPECT_DEATH(static_cast<void>(positions.position_of(ConstraintId{4})),
                         "called `IdPositions::position_of` with constraint 4, which was never given; 4 have been");
        }

        TEST(IdPositionsDeathTest, ARemovedIdDies)
        {
            const IdPositions<VariableId, Column> positions(kColumns);

            EXPECT_DEATH(static_cast<void>(positions.position_of(VariableId{1})),
                         "called `IdPositions::position_of` with variable 1, which was removed");
        }

#endif
    } // namespace
} // namespace hylix
