// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's assessment of a point that `Model::assess` rests on, each fact pinned by a test that calls
// HiGHS itself: what `assessLpPrimalSolution` needs of the point it is handed, which tolerance it judges a
// continuous and a mixed-integer model by, what its three answers mean together, and that it changes nothing of the
// solver.
//
// The models are the hand models of the test library, handed to HiGHS through its own calls; nothing of the library's
// wrapper is used. Nothing here solves.

#include <string>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsLpUtils.h"
#include "highs/lp_data/HighsStatus.h"

#include "hylix/model/objective_sense.h"
#include "hylix/testing/hand_models.h"
#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAreArray;

        // What HiGHS answered an assessment.
        struct Assessment
        {
            HighsStatus status;
            bool valid;
            bool integral;
            bool feasible;
        };

        // The assessment of `values` with the row values `row_values`.
        Assessment assess_with_rows(const Highs& highs, const std::vector<double>& values,
                                    const std::vector<double>& row_values)
        {
            HighsSolution point;
            point.col_value = values;
            point.row_value = row_values;
            point.value_valid = true;
            Assessment assessment{
                .status = HighsStatus::kError,
                .valid = false,
                .integral = false,
                .feasible = false,
            };
            assessment.status = assessLpPrimalSolution("", highs.getOptions(), highs.getLp(), point, assessment.valid,
                                                       assessment.integral, assessment.feasible);
            return assessment;
        }

        // The assessment of `values`, the row values computed by HiGHS's own sum, which reads the matrix column-wise.
        Assessment assess(Highs& highs, const std::vector<double>& values)
        {
            EXPECT_EQ(highs.ensureColwise(), HighsStatus::kOk);
            std::vector<double> row_values;
            EXPECT_EQ(calculateRowValuesQuad(highs.getLp(), values, row_values), HighsStatus::kOk);
            return assess_with_rows(highs, values, row_values);
        }

        // The program of the hand models, unsolved.
        void make_program(Highs& highs)
        {
            ASSERT_TRUE(testing::pass_plain(highs, testing::program(ObjectiveSense::kMinimize).model));
        }

        // The knapsack of the hand models, unsolved: six binaries within weights 5, 7, 4, 5, 6, 3 summing to at most
        // 15.
        void make_knapsack(Highs& highs)
        {
            ASSERT_TRUE(testing::pass_plain(highs, testing::knapsack().model));
        }

        TEST(HighsAssessBehaviourTest, AFeasiblePointIsValidIntegralAndFeasible)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_program(highs));

            const Assessment assessment = assess(highs, {3.0, 1.0, 0.0, 2.0});

            EXPECT_EQ(assessment.status, HighsStatus::kOk);
            EXPECT_TRUE(assessment.valid);
            EXPECT_TRUE(assessment.integral);
            EXPECT_TRUE(assessment.feasible);
        }

        TEST(HighsAssessBehaviourTest, APointOutsideARowOrABoundIsIntegralButNotFeasible)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_program(highs));

            const Assessment outside_row = assess(highs, {3.0, 0.5, 0.0, 2.0});
            const Assessment outside_bound = assess(highs, {3.0, 1.0, -1.0, 2.0});

            for (const Assessment& assessment : {outside_row, outside_bound})
            {
                EXPECT_EQ(assessment.status, HighsStatus::kWarning);
                EXPECT_TRUE(assessment.valid);
                EXPECT_TRUE(assessment.integral);
                EXPECT_FALSE(assessment.feasible);
            }
        }

        // `valid` says only whether the row values handed in are the point's: a point is assessed against them, so
        // the library computes them by HiGHS's own sum.
        TEST(HighsAssessBehaviourTest, RowValuesThatAreNotThePointsMakeTheAssessmentInvalid)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_program(highs));
            ASSERT_EQ(highs.ensureColwise(), HighsStatus::kOk);

            const Assessment assessment = assess_with_rows(highs, {3.0, 1.0, 0.0, 2.0}, {4.0, 3.0});

            EXPECT_EQ(assessment.status, HighsStatus::kWarning);
            EXPECT_FALSE(assessment.valid);
            EXPECT_FALSE(assessment.feasible);
        }

        TEST(HighsAssessBehaviourTest, APointThatIsNotValidIsRefused)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_program(highs));
            HighsSolution point;
            point.col_value = {3.0, 1.0, 0.0, 2.0};
            point.row_value = {4.0, 2.0};
            point.value_valid = false;
            bool valid = true;
            bool integral = true;
            bool feasible = true;

            EXPECT_EQ(assessLpPrimalSolution("", highs.getOptions(), highs.getLp(), point, valid, integral, feasible),
                      HighsStatus::kError);
            EXPECT_FALSE(feasible);
        }

        // A continuous model is judged by the primal feasibility tolerance, 1e-7 unless changed.
        TEST(HighsAssessBehaviourTest, AContinuousModelIsJudgedByThePrimalFeasibilityTolerance)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_program(highs));

            EXPECT_TRUE(assess(highs, {3.0, 1.0, -5e-8, 2.0}).feasible);
            EXPECT_FALSE(assess(highs, {3.0, 1.0, -2e-7, 2.0}).feasible);
            ASSERT_EQ(highs.setOptionValue("primal_feasibility_tolerance", 1e-6), HighsStatus::kOk);
            EXPECT_TRUE(assess(highs, {3.0, 1.0, -2e-7, 2.0}).feasible);
        }

        // A mixed-integer model is judged by the tolerance of the tree search, 1e-6 unless changed, for its bounds and
        // rows as for its integrality.
        TEST(HighsAssessBehaviourTest, AMixedIntegerModelIsJudgedByTheMipFeasibilityTolerance)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_knapsack(highs));

            EXPECT_TRUE(assess(highs, {1.0 + 2e-7, 1.0, 0.0, 0.0, 0.0, 1.0}).feasible);
            const Assessment beyond = assess(highs, {1.0 + 2e-6, 1.0, 0.0, 0.0, 0.0, 1.0});
            EXPECT_FALSE(beyond.feasible);
            EXPECT_FALSE(beyond.integral);
        }

        // Under `solve_relaxation` a mixed-integer model is judged as continuous, as a run with that setting solves
        // it: its kinds are not asked.
        TEST(HighsAssessBehaviourTest, UnderTheRelaxationAMixedIntegerModelIsJudgedAsContinuous)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_knapsack(highs));
            const std::vector<double> half = {1.0, 1.0, 0.5, 0.0, 0.0, 0.0};
            ASSERT_FALSE(assess(highs, half).integral);

            ASSERT_EQ(highs.setOptionValue("solve_relaxation", true), HighsStatus::kOk);
            const Assessment relaxed = assess(highs, half);

            EXPECT_TRUE(relaxed.integral);
            EXPECT_TRUE(relaxed.feasible);
        }

        TEST(HighsAssessBehaviourTest, AFractionalValueIsNeitherIntegralNorFeasible)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_knapsack(highs));

            const Assessment assessment = assess(highs, {1.0, 1.0, 0.5, 0.0, 0.0, 0.0});

            EXPECT_EQ(assessment.status, HighsStatus::kWarning);
            EXPECT_TRUE(assessment.valid);
            EXPECT_FALSE(assessment.integral);
            EXPECT_FALSE(assessment.feasible);
        }

        TEST(HighsAssessBehaviourTest, AnIntegralPointOutsideARowIsIntegralButNotFeasible)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_knapsack(highs));

            const Assessment assessment = assess(highs, {1.0, 1.0, 1.0, 1.0, 1.0, 1.0});

            EXPECT_TRUE(assessment.integral);
            EXPECT_FALSE(assessment.feasible);
        }

        TEST(HighsAssessBehaviourTest, AnAssessmentChangesNothingTheSolverHolds)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make_knapsack(highs));
            const std::vector<double> start = {1.0, 1.0, 0.0, 0.0, 0.0, 1.0};
            HighsSolution point;
            point.col_value = start;
            ASSERT_NE(highs.setSolution(point), HighsStatus::kError);

            static_cast<void>(assess(highs, {0.0, 0.0, 1.0, 1.0, 0.0, 0.0}));

            EXPECT_TRUE(highs.getSolution().value_valid);
            EXPECT_THAT(highs.getSolution().col_value, ElementsAreArray(start));
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kNotset);
        }
    } // namespace
} // namespace hylix
