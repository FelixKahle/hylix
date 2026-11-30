// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <format>
#include <sstream>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/model/variable_spec.h"

namespace hylix
{
    namespace
    {

        TEST(VariableSpecTest, TheDefaultIsAContinuousNonNegativeVariableOfNoCost)
        {
            const VariableSpec spec;

            EXPECT_EQ(spec.bounds, Bounds::non_negative());
            EXPECT_EQ(spec.type, VariableType::kContinuous);
            EXPECT_EQ(spec.objective, 0.0);
        }

        TEST(VariableSpecTest, DesignatedInitialisersSetWhatTheyName)
        {
            const VariableSpec spec{
                .bounds = Bounds::between(0.0, 10.0),
                .type = VariableType::kInteger,
            };

            EXPECT_EQ(spec.bounds, Bounds::between(0.0, 10.0));
            EXPECT_EQ(spec.type, VariableType::kInteger);
            EXPECT_EQ(spec.objective, 0.0);
        }

        TEST(VariableSpecTest, AVariableTypePrintsAsItsWordThroughEachWay)
        {
            std::ostringstream stream;
            stream << VariableType::kInteger;

            EXPECT_EQ(absl::StrCat(VariableType::kContinuous), "continuous");
            EXPECT_EQ(absl::StrCat(VariableType::kInteger), "integer");
            EXPECT_EQ(std::format("{}", VariableType::kContinuous), "continuous");
            EXPECT_EQ(std::format("{:>9}", VariableType::kInteger), "  integer");
            EXPECT_EQ(stream.str(), "integer");
        }

    } // namespace
} // namespace hylix
