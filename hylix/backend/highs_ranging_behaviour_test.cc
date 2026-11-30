// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's ranging that `Model::ranging` rests on, each fact pinned by a test that calls HiGHS
// itself: when HiGHS computes it and when it refuses; what each record holds at each end, worked by hand on the
// program of the hand models; how it marks an end it has none for; how it numbers what enters and leaves; and which
// states leave a model status that says optimal beside an invert HiGHS no longer has.
//
// The model is the program of the hand models, handed to HiGHS through its own calls; nothing of the library's
// wrapper is used. Every solve sets a time limit far above what its model needs.

#include <cstddef>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsRanging.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/model/objective_sense.h"
#include "hylix/testing/hand_models.h"
#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {
        // How far a number of the ranging may lie from the one worked by hand.
        constexpr double kTolerance = 1e-7;

        // The places of the program's columns and rows; what enters or leaves is numbered over the columns and then
        // the rows, so row r is `kColumnCount + r`.
        constexpr HighsInt kX = 0;
        constexpr HighsInt kY = 1;
        constexpr HighsInt kZ = 2;
        constexpr HighsInt kW = 3;
        constexpr HighsInt kColumnCount = 4;
        constexpr HighsInt kR0 = kColumnCount;
        constexpr HighsInt kR1 = kColumnCount + 1;

        // What HiGHS marks as no element entering or leaving.
        constexpr HighsInt kNoElement = -1;

        // One end of a record, read at `place`.
        struct End
        {
            double value;
            double objective;
            HighsInt entering;
            HighsInt leaving;
        };

        End end_of(const HighsRangingRecord& record, const std::size_t place)
        {
            return End{
                .value = record.value_.at(place),
                .objective = record.objective_.at(place),
                .entering = record.in_var_.at(place),
                .leaving = record.ou_var_.at(place),
            };
        }

        // Expects `end` to be the one worked by hand.
        void expect_end(const End& end, const double value, const double objective, const HighsInt entering,
                        const HighsInt leaving)
        {
            EXPECT_NEAR(end.value, value, kTolerance);
            EXPECT_NEAR(end.objective, objective, kTolerance);
            EXPECT_EQ(end.entering, entering);
            EXPECT_EQ(end.leaving, leaving);
        }

        // The program of the hand models in `sense`, solved by the simplex method with presolve as `presolve` says:
        // minimised, x = 3, y = 1, z = 0, w = 2 at the objective 7, x and y basic, r0 at its lower bound and r1 at its
        // upper.
        void solve_program(Highs& highs, const ObjectiveSense sense, const bool presolve)
        {
            ASSERT_TRUE(testing::pass_plain(highs, testing::program(sense).model));
            if (!presolve)
            {
                ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            }
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
        }

        // The ranging of `highs`, which must be computed.
        HighsRanging ranging_of(Highs& highs)
        {
            HighsRanging ranging;
            EXPECT_EQ(highs.getRanging(ranging), HighsStatus::kOk);
            EXPECT_TRUE(ranging.valid);
            return ranging;
        }

        TEST(HighsRangingBehaviourTest, BeforeARunRangingIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::program(ObjectiveSense::kMinimize).model));

            HighsRanging ranging;
            EXPECT_EQ(highs.getRanging(ranging), HighsStatus::kError);
            EXPECT_FALSE(ranging.valid);
        }

        // A record of the bounds holds an entry per column, or per row, at each end. A record of the costs holds one
        // per column and one per row besides, which HiGHS fills for no row: only the first entries, one per column,
        // are the costs'.
        TEST(HighsRangingBehaviourTest, AfterAnOptimalSimplexRunEachRecordHoldsAnEntryPerElement)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));

            const HighsRanging ranging = ranging_of(highs);

            for (const HighsRangingRecord* const record : {&ranging.col_cost_up, &ranging.col_cost_dn})
            {
                EXPECT_EQ(record->value_.size(), 6U);
                EXPECT_EQ(record->objective_.size(), 6U);
                EXPECT_EQ(record->in_var_.size(), 6U);
                EXPECT_EQ(record->ou_var_.size(), 6U);
            }
            for (const HighsRangingRecord* const record : {&ranging.col_bound_up, &ranging.col_bound_dn})
            {
                EXPECT_EQ(record->value_.size(), 4U);
                EXPECT_EQ(record->objective_.size(), 4U);
                EXPECT_EQ(record->in_var_.size(), 4U);
                EXPECT_EQ(record->ou_var_.size(), 4U);
            }
            for (const HighsRangingRecord* const record : {&ranging.row_bound_up, &ranging.row_bound_dn})
            {
                EXPECT_EQ(record->value_.size(), 2U);
                EXPECT_EQ(record->in_var_.size(), 2U);
            }
        }

        // The cost of x moves within [-3, 3]: at 3 the dual of r1 reaches 0, r1 enters and x leaves, which falls to
        // 0 as y rises to 4; at -3 the dual of r0 reaches 0, r0 enters and x leaves at its upper bound 5. The
        // objective at each end is 7 plus the change of the cost times x = 3. The cost of y rises without end and
        // falls to 2, where r1 enters and x leaves.
        TEST(HighsRangingBehaviourTest, TheCostOfABasicVariableMovesUntilADualOfARowReachesZero)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));

            const HighsRanging ranging = ranging_of(highs);

            expect_end(end_of(ranging.col_cost_up, kX), 3.0, 10.0, kR1, kX);
            expect_end(end_of(ranging.col_cost_dn, kX), -3.0, -8.0, kR0, kX);
            expect_end(end_of(ranging.col_cost_dn, kY), 2.0, 6.0, kR1, kX);
            EXPECT_EQ(end_of(ranging.col_cost_up, kY).value, kHighsInf);
            EXPECT_EQ(end_of(ranging.col_cost_up, kY).entering, kNoElement);
        }

        // z rests at its lower bound with the reduced cost 1: its cost falls by 1 before z enters, and nothing leaves,
        // as z stands in no row; it rises without end. w rests at its upper bound with the reduced cost -1: its cost
        // rises by 1 before w moves to its other bound, entering and leaving at once; it falls without end, where
        // HiGHS still names w as entering.
        TEST(HighsRangingBehaviourTest, TheCostOfANonbasicVariableMovesByItsReducedCost)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));

            const HighsRanging ranging = ranging_of(highs);

            expect_end(end_of(ranging.col_cost_dn, kZ), 0.0, 7.0, kZ, kNoElement);
            EXPECT_EQ(end_of(ranging.col_cost_up, kZ).value, kHighsInf);
            EXPECT_EQ(end_of(ranging.col_cost_up, kZ).objective, 7.0);
            EXPECT_EQ(end_of(ranging.col_cost_up, kZ).entering, kNoElement);
            EXPECT_EQ(end_of(ranging.col_cost_up, kZ).leaving, kNoElement);
            expect_end(end_of(ranging.col_cost_up, kW), 0.0, 9.0, kW, kW);
            EXPECT_EQ(end_of(ranging.col_cost_dn, kW).value, -kHighsInf);
            EXPECT_EQ(end_of(ranging.col_cost_dn, kW).objective, -kHighsInf);
            EXPECT_EQ(end_of(ranging.col_cost_dn, kW).entering, kW);
        }

        // The upper bound of r1 moves within [-4, 4]: x = (4 + U) / 2 and y = (4 - U) / 2 meet their lower bounds
        // there, so y leaves at 4 and x at -4; the objective is 8 - U / 2. The lower bound of r0 moves within [2, 8]:
        // x = (L + 2) / 2 meets its upper bound 5 at 8 and y = (L - 2) / 2 its lower bound at 2; the objective is
        // 2.5 L - 3.
        TEST(HighsRangingBehaviourTest, TheBoundOfATightRowMovesUntilABasicVariableMeetsABound)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));

            const HighsRanging ranging = ranging_of(highs);

            EXPECT_NEAR(ranging.row_bound_up.value_.at(1), 4.0, kTolerance);
            EXPECT_NEAR(ranging.row_bound_up.objective_.at(1), 6.0, kTolerance);
            EXPECT_EQ(ranging.row_bound_up.ou_var_.at(1), kY);
            EXPECT_NEAR(ranging.row_bound_dn.value_.at(1), -4.0, kTolerance);
            EXPECT_NEAR(ranging.row_bound_dn.objective_.at(1), 10.0, kTolerance);
            EXPECT_EQ(ranging.row_bound_dn.ou_var_.at(1), kX);
            EXPECT_NEAR(ranging.row_bound_up.value_.at(0), 8.0, kTolerance);
            EXPECT_NEAR(ranging.row_bound_up.objective_.at(0), 17.0, kTolerance);
            EXPECT_EQ(ranging.row_bound_up.ou_var_.at(0), kX);
            EXPECT_NEAR(ranging.row_bound_dn.value_.at(0), 2.0, kTolerance);
            EXPECT_NEAR(ranging.row_bound_dn.objective_.at(0), 2.0, kTolerance);
            EXPECT_EQ(ranging.row_bound_dn.ou_var_.at(0), kY);
        }

        // w at its upper bound 2 can be pushed down to its lower bound 0, where it enters and leaves at once, at the
        // objective 9; pushed up it moves without end. z, in no row, moves without end both ways.
        TEST(HighsRangingBehaviourTest, TheBoundOfANonbasicVariableStopsAtItsOtherBound)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));

            const HighsRanging ranging = ranging_of(highs);

            expect_end(end_of(ranging.col_bound_dn, kW), 0.0, 9.0, kW, kW);
            EXPECT_EQ(end_of(ranging.col_bound_up, kW).value, kHighsInf);
            EXPECT_EQ(end_of(ranging.col_bound_up, kW).entering, kNoElement);
            EXPECT_EQ(end_of(ranging.col_bound_up, kZ).value, kHighsInf);
            EXPECT_EQ(end_of(ranging.col_bound_dn, kZ).value, -kHighsInf);
            EXPECT_EQ(end_of(ranging.col_bound_dn, kZ).leaving, kNoElement);
        }

        // For a maximised model HiGHS turns the cost records: the cost of y, -3 here, falls without end and rises to
        // -2, where the objective is -6.
        TEST(HighsRangingBehaviourTest, TheCostRangingOfAMaximisedModelIsInItsOwnSense)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMaximize, false));

            const HighsRanging ranging = ranging_of(highs);

            EXPECT_NEAR(end_of(ranging.col_cost_up, kY).value, -2.0, kTolerance);
            EXPECT_NEAR(end_of(ranging.col_cost_up, kY).objective, -6.0, kTolerance);
            EXPECT_EQ(end_of(ranging.col_cost_up, kY).entering, kR1);
            EXPECT_EQ(end_of(ranging.col_cost_dn, kY).value, -kHighsInf);
        }

        TEST(HighsRangingBehaviourTest, RangingIsComputedAfterARunWithPresolve)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, true));

            const HighsRanging ranging = ranging_of(highs);

            expect_end(end_of(ranging.col_cost_up, kX), 3.0, 10.0, kR1, kX);
        }

        // The ranging reads the matrix column-wise and the invert of the run; turning the matrix keeps both, and the
        // model's status.
        TEST(HighsRangingBehaviourTest, TurningTheMatrixKeepsTheStatusAndTheInvert)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));

            ASSERT_EQ(highs.ensureRowwise(), HighsStatus::kOk);
            ASSERT_EQ(highs.ensureColwise(), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_TRUE(highs.hasInvert());
            EXPECT_TRUE(highs.getBasis().valid);
            expect_end(end_of(ranging_of(highs).col_cost_up, kX), 3.0, 10.0, kR1, kX);
        }

        // `setBasis` drops the invert but keeps the model status of the last run, so HiGHS's own test of an optimal
        // status would let a ranging read an invert it no longer has: the library asks for the invert too.
        TEST(HighsRangingBehaviourTest, ABasisSetAfterAnOptimalRunKeepsTheStatusAndDropsTheInvert)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));
            const HighsBasis basis = highs.getBasis();

            ASSERT_EQ(highs.setBasis(basis), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_FALSE(highs.hasInvert());
        }

        // Without presolve the barrier method leaves the simplex method's factor and values as an earlier run left
        // them, beside the basis of its crossover and an optimal status: a ranging then reads the earlier run. Here
        // r0 moved to 6 puts x at 4 and the objective at 12, but the end of the cost of x is computed from x at 3, as
        // the earlier run left it: 12 + 3, where the model's is 12 + 4. The barrier method counts its iterations, so
        // the library asks for none.
        TEST(HighsRangingBehaviourTest, ABarrierRunKeepsTheFactorAndValuesOfAnEarlierSimplexRun)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(solve_program(highs, ObjectiveSense::kMinimize, false));
            ASSERT_EQ(highs.changeRowBounds(0, 6.0, kHighsInf), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("solver", "ipm"), HighsStatus::kOk);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            ASSERT_NEAR(highs.getInfo().objective_function_value, 12.0, kTolerance);

            EXPECT_TRUE(highs.getBasis().valid);
            EXPECT_TRUE(highs.hasInvert());
            EXPECT_GT(highs.getInfo().ipm_iteration_count, 0);
            EXPECT_NEAR(end_of(ranging_of(highs).col_cost_up, kX).objective, 15.0, kTolerance);
        }

        TEST(HighsRangingBehaviourTest, TheBarrierMethodWithoutCrossoverLeavesNoValidBasis)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::program(ObjectiveSense::kMinimize).model));
            ASSERT_EQ(highs.setOptionValue("solver", "ipm"), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("run_crossover", "off"), HighsStatus::kOk);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);

            EXPECT_FALSE(highs.getBasis().valid);
        }

        TEST(HighsRangingBehaviourTest, ATreeSearchLeavesNoValidBasis)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::knapsack().model));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);

            EXPECT_FALSE(highs.getBasis().valid);
        }
    } // namespace
} // namespace hylix
