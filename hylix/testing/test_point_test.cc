// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "gtest/gtest.h"

#include "hylix/expression/evaluation.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/test_point.h"

namespace hylix::testing
{
    namespace
    {

        static_assert(Point<TestPoint>);

        TEST(TestPointTest, APointGivesTheValueWrittenForEachVariable)
        {
            const TestPoint point({1.5, -2.0, 0.0});

            EXPECT_EQ(point[Variable(VariableId{0})], 1.5);
            EXPECT_EQ(point[Variable(VariableId{1})], -2.0);
            EXPECT_EQ(point[Variable(VariableId{2})], 0.0);
        }

#if HYLIX_ASSERTIONS_ON
        TEST(TestPointDeathTest, AVariablePastThePointEndsTheProgram)
        {
            const TestPoint point({1.5, -2.0});

            EXPECT_DEATH(static_cast<void>(point[Variable(VariableId{2})]),
                         "called `TestPoint::operator\\[\\]` with variable 2, past a point of 2 values");
        }

        TEST(TestPointDeathTest, ADefaultVariableEndsTheProgram)
        {
            const TestPoint point({1.5});

            EXPECT_DEATH(static_cast<void>(point[Variable{}]),
                         "called `TestPoint::operator\\[\\]` with no variable, past a point of 1 values");
        }
#endif

    } // namespace
} // namespace hylix::testing
