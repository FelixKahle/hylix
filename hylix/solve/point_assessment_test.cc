// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What an assessment of a point is and how it prints. What a model finds of a point is tested through the model, in
// `model/model_start_test.cc`.

#include <format>
#include <sstream>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/point_assessment.h"

namespace hylix
{
    namespace
    {

        static_assert(std::formattable<PointAssessment, char>);

        TEST(PointAssessmentTest, EachAssessmentPrintsAsItsWord)
        {
            std::ostringstream stream;
            stream << PointAssessment::kFractional;

            EXPECT_EQ(absl::StrCat(PointAssessment::kFeasible), "feasible");
            EXPECT_EQ(std::format("{}", PointAssessment::kInfeasible), "infeasible");
            EXPECT_EQ(stream.str(), "fractional");
            EXPECT_EQ(std::format("[{:>12}]", PointAssessment::kFeasible), "[    feasible]");
        }

        TEST(PointAssessmentTest, AValueOfNoEnumeratorPrintsAsItsNumber)
        {
            EXPECT_EQ(absl::StrCat(static_cast<PointAssessment>(9)), "9");
        }

        TEST(PointAssessmentTest, AnAssessmentHashes)
        {
            EXPECT_NE(absl::Hash<PointAssessment>{}(PointAssessment::kFeasible),
                      absl::Hash<PointAssessment>{}(PointAssessment::kFractional));
        }

    } // namespace
} // namespace hylix
