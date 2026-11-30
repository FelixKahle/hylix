// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <format>
#include <sstream>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/model/objective_sense.h"

namespace hylix
{
    namespace
    {

        TEST(ObjectiveSenseTest, ASensePrintsAsItsWordThroughEachWay)
        {
            std::ostringstream stream;
            stream << ObjectiveSense::kMaximize;

            EXPECT_EQ(absl::StrCat(ObjectiveSense::kMinimize), "minimize");
            EXPECT_EQ(absl::StrCat(ObjectiveSense::kMaximize), "maximize");
            EXPECT_EQ(std::format("{}", ObjectiveSense::kMinimize), "minimize");
            EXPECT_EQ(std::format("{:>9}", ObjectiveSense::kMaximize), " maximize");
            EXPECT_EQ(stream.str(), "maximize");
        }

    } // namespace
} // namespace hylix
