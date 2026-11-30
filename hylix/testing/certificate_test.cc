// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The certificates themselves, on answers worked by hand: each accepts the right answer and refuses each way it can
// be wrong, so that a certificate passed by a solve says something.

#include <optional>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/model/objective_sense.h"
#include "hylix/testing/certificate.h"
#include "hylix/testing/hand_models.h"

namespace hylix::testing
{
    namespace
    {

        constexpr double kTolerance = 1e-9;

        // The optimal point of the hand-worked program, as a solve should read it back.
        PlainPoint worked_point(const HandModel& hand)
        {
            PlainPoint point{
                .values = hand.values,
                .activities = {},
                .objective = hand.objective.value_or(0.0),
            };
            for (const PlainRow& row : hand.model.rows)
            {
                point.activities.push_back(row_value(row, hand.values));
            }
            return point;
        }

        TEST(CertificateTest, TheWorkedAnswerOfTheProgramIsOptimalInBothSenses)
        {
            const HandModel minimised = program(ObjectiveSense::kMinimize);
            const HandModel maximised = program(ObjectiveSense::kMaximize);

            EXPECT_TRUE(check_optimal(minimised.model, worked_point(minimised), minimised.duals.value_or(PlainDuals{}),
                                      kTolerance));
            EXPECT_TRUE(check_optimal(maximised.model, worked_point(maximised), maximised.duals.value_or(PlainDuals{}),
                                      kTolerance));
        }

        TEST(CertificateTest, ADualOfTheWrongSignIsRefused)
        {
            const HandModel hand = program(ObjectiveSense::kMinimize);
            PlainDuals duals = hand.duals.value_or(PlainDuals{});
            duals.row_duals[0] = -duals.row_duals[0];

            EXPECT_FALSE(check_optimal(hand.model, worked_point(hand), duals, kTolerance));
        }

        TEST(CertificateTest, TheDualsOfOneSenseAreRefusedForTheOther)
        {
            const HandModel minimised = program(ObjectiveSense::kMinimize);
            const HandModel maximised = program(ObjectiveSense::kMaximize);

            EXPECT_FALSE(check_optimal(maximised.model, worked_point(maximised), minimised.duals.value_or(PlainDuals{}),
                                       kTolerance));
        }

        TEST(CertificateTest, AReducedCostThatIsNotTheCostLessTheDualsIsRefused)
        {
            const HandModel hand = program(ObjectiveSense::kMinimize);
            PlainDuals duals = hand.duals.value_or(PlainDuals{});
            duals.reduced_costs[2] = 2.0;

            EXPECT_FALSE(check_optimal(hand.model, worked_point(hand), duals, kTolerance));
        }

        TEST(CertificateTest, ANonzeroDualOfASlackRowIsRefused)
        {
            const HandModel hand = program(ObjectiveSense::kMinimize);
            PlainPoint point = worked_point(hand);
            // x = 2.5, y = 1.5 keeps r0 tight at 4 and leaves r1 slack at 1, where its dual of -0.5 should be 0.
            point.values = {2.5, 1.5, 0.0, 2.0};
            point.activities = {4.0, 1.0};
            point.objective = 2 * 2.5 + 3 * 1.5 - 2.0 + 10.0;

            EXPECT_FALSE(check_optimal(hand.model, point, hand.duals.value_or(PlainDuals{}), kTolerance));
        }

        TEST(CertificateTest, APointOutsideARowIsRefused)
        {
            const HandModel hand = program(ObjectiveSense::kMinimize);
            PlainPoint point = worked_point(hand);
            point.values[1] = 0.5;
            point.activities = {3.5, 2.5};
            point.objective = 6.0 + 1.5 - 2.0 + 10.0;

            EXPECT_FALSE(check_feasible(hand.model, point, kTolerance));
        }

        TEST(CertificateTest, AnActivityOrAnObjectiveThatIsNotThePointsIsRefused)
        {
            const HandModel hand = program(ObjectiveSense::kMinimize);
            PlainPoint wrong_activity = worked_point(hand);
            wrong_activity.activities[1] = 2.5;
            PlainPoint lost_offset = worked_point(hand);
            lost_offset.objective -= hand.model.offset;

            EXPECT_FALSE(check_feasible(hand.model, wrong_activity, kTolerance));
            EXPECT_FALSE(check_feasible(hand.model, lost_offset, kTolerance));
        }

        TEST(CertificateTest, AFractionalValueOfAnIntegerVariableIsRefused)
        {
            const HandModel hand = knapsack();
            PlainPoint point = worked_point(hand);
            point.values[2] = 0.25;
            point.activities[0] += 4.0 * 0.25;
            point.objective += 7.0 * 0.25;

            EXPECT_TRUE(check_feasible(hand.model, worked_point(hand), kTolerance));
            EXPECT_FALSE(check_feasible(hand.model, point, kTolerance));
        }

        TEST(CertificateTest, MultipliersThatSumTheRowsToAContradictionProveInfeasibilityInEitherSign)
        {
            const PlainModel model = conflicting_rows().model;

            EXPECT_TRUE(check_dual_ray(model, {1.0, -1.0}, kTolerance));
            EXPECT_TRUE(check_dual_ray(model, {-2.0, 2.0}, kTolerance));
        }

        TEST(CertificateTest, MultipliersThatProveNothingAreRefused)
        {
            const PlainModel model = conflicting_rows().model;

            EXPECT_FALSE(check_dual_ray(model, {0.0, 0.0}, kTolerance));
            EXPECT_FALSE(check_dual_ray(model, {1.0, 1.0}, kTolerance));
            EXPECT_FALSE(check_dual_ray(model, {1.0, 0.0}, kTolerance));
            EXPECT_FALSE(check_dual_ray(model, {1.0}, kTolerance));
        }

        TEST(CertificateTest, AMultiplierOfARowAgainstTheBoundsOfAVariableProvesInfeasibility)
        {
            // 0 <= x <= 1 and x >= 2: the row alone, held to x's bounds, cannot reach 2.
            const PlainModel model = infeasible_program().model;

            EXPECT_TRUE(check_dual_ray(model, {1.0}, kTolerance));
            EXPECT_TRUE(check_dual_ray(model, {-0.5}, kTolerance));
            EXPECT_FALSE(check_dual_ray(program(ObjectiveSense::kMinimize).model, {1.0, -1.0}, kTolerance));
        }

        TEST(CertificateTest, ADirectionAlongWhichTheObjectiveFallsWithoutEndIsARay)
        {
            const PlainModel model = unbounded_program().model;

            EXPECT_TRUE(check_primal_ray(model, {1.0, 1.0}, kTolerance));
            EXPECT_TRUE(check_primal_ray(model, {2.0, 3.0}, kTolerance));
        }

        TEST(CertificateTest, ADirectionThatBreaksARowOrABoundOrDoesNotImproveIsNoRay)
        {
            const PlainModel model = unbounded_program().model;
            PlainModel maximised = model;
            maximised.maximise = true;

            EXPECT_FALSE(check_primal_ray(model, {1.0, 0.0}, kTolerance));
            EXPECT_FALSE(check_primal_ray(model, {-1.0, -1.0}, kTolerance));
            EXPECT_FALSE(check_primal_ray(model, {0.0, 1.0}, kTolerance));
            EXPECT_FALSE(check_primal_ray(maximised, {1.0, 1.0}, kTolerance));
            EXPECT_FALSE(check_primal_ray(model, {1.0}, kTolerance));
        }

        TEST(CertificateTest, APointWithinTheBoundsAndRowsIsWithinWhateverItsActivities)
        {
            const HandModel hand = program(ObjectiveSense::kMinimize);

            EXPECT_TRUE(check_within(hand.model, hand.values, kTolerance));
            EXPECT_FALSE(check_within(hand.model, {3.0, 0.5, 0.0, 2.0}, kTolerance));
            EXPECT_FALSE(check_within(hand.model, {3.0, 1.0, -1.0, 2.0}, kTolerance));
        }

        TEST(CertificateTest, ASubsystemKeepsTheBoundsItsMembersNameAndFreesTheRest)
        {
            const PlainModel model = program(ObjectiveSense::kMinimize).model;

            const PlainModel subsystem = subsystem_of(model, {{.place = 1, .lower = false, .upper = true}},
                                                      {{.place = 0, .lower = false, .upper = true}});

            ASSERT_EQ(subsystem.rows.size(), 1U);
            EXPECT_EQ(subsystem.rows[0].upper, 2.0);
            EXPECT_EQ(subsystem.rows[0].lower, -kNoBound);
            ASSERT_EQ(subsystem.columns.size(), 4U);
            EXPECT_EQ(subsystem.columns[0].lower, -kNoBound);
            EXPECT_EQ(subsystem.columns[0].upper, 5.0);
            EXPECT_EQ(subsystem.columns[3].upper, kNoBound);
        }

        TEST(CertificateTest, TheTwoRowsThatExcludeEachOtherAreAnIrreducibleInfeasibleSubsystem)
        {
            const PlainModel model = conflicting_rows().model;
            const std::vector<PlainMember> rows = {
                {.place = 0, .lower = true, .upper = false},
                {.place = 1, .lower = false, .upper = true},
            };

            // Without the lower bound of r0, x = y = 0 meets r1; without the upper bound of r1, x = 4, y = 0 meets r0.
            EXPECT_TRUE(
                check_irreducible_infeasible(model, rows, {}, {1.0, -1.0}, {{0.0, 0.0}, {4.0, 0.0}}, kTolerance));
        }

        TEST(CertificateTest, ASubsystemWithABoundItDoesNotNeedOrAWrongWitnessIsRefused)
        {
            const PlainModel model = conflicting_rows().model;
            const std::vector<PlainMember> rows = {
                {.place = 0, .lower = true, .upper = false},
                {.place = 1, .lower = false, .upper = true},
            };
            const std::vector<PlainMember> needless = {{.place = 0, .lower = true, .upper = false}};

            // The lower bound of x is not needed: no point within the subsystem without it exists to show it is.
            EXPECT_FALSE(check_irreducible_infeasible(model, rows, needless, {1.0, -1.0},
                                                      {{0.0, 0.0}, {4.0, 0.0}, {-1.0, 0.0}}, kTolerance));
            EXPECT_FALSE(
                check_irreducible_infeasible(model, rows, {}, {1.0, -1.0}, {{4.0, 0.0}, {0.0, 0.0}}, kTolerance));
            EXPECT_FALSE(check_irreducible_infeasible(model, rows, {}, {1.0, -1.0}, {{0.0, 0.0}}, kTolerance));
            EXPECT_FALSE(check_irreducible_infeasible(model, {rows[0]}, {}, {1.0}, {{0.0, 0.0}}, kTolerance));
        }

        TEST(CertificateTest, TheCrossingBoundsOfOneVariableAreAnIrreducibleInfeasibleSubsystem)
        {
            const PlainModel model = crossing_bounds().model;
            const std::vector<PlainMember> both = {{.place = 0, .lower = true, .upper = true}};
            const std::vector<PlainMember> lower_alone = {{.place = 0, .lower = true, .upper = false}};

            // Without its lower bound x = 1 is within; without its upper bound x = 3.
            EXPECT_TRUE(check_irreducible_infeasible(model, {}, both, {}, {{1.0, 0.0}, {3.0, 0.0}}, kTolerance));
            EXPECT_FALSE(check_irreducible_infeasible(model, {}, lower_alone, {}, {{1.0, 0.0}}, kTolerance));
            EXPECT_FALSE(check_irreducible_infeasible(model, {}, both, {1.0}, {{1.0, 0.0}, {3.0, 0.0}}, kTolerance));
        }

        TEST(CertificateTest, EnumerationFindsTheWorkedOptimumOfTheKnapsack)
        {
            EXPECT_EQ(best_by_enumeration(knapsack().model, kTolerance), std::optional<double>(27.0));
        }

        TEST(CertificateTest, EnumerationOfAModelWithNoIntegerPointFindsNone)
        {
            HandModel hand = knapsack();
            hand.model.rows[0].lower = 16.0;
            hand.model.rows[0].upper = 16.0;
            hand.model.rows[0].entries.resize(1);

            EXPECT_EQ(best_by_enumeration(hand.model, kTolerance), std::nullopt);
        }

    } // namespace
} // namespace hylix::testing
