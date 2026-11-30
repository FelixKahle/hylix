// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's rays that `Model::dual_ray` and `Model::primal_ray` rest on, each fact pinned by a test
// that calls HiGHS itself: when a ray is recorded after a run, that asking with null only reports it, that a recorded
// ray beside its factor is given without a run, and when HiGHS would run a solve of its own to make one, with which
// settings and what it leaves behind; the sign of what it writes, held to a certificate from the model's data; and the
// cases where there is none. The library asks only where a ray is recorded beside its factor.
//
// The models are the hand models of the test library, handed to HiGHS through its own calls; nothing of the library's
// wrapper is used. Every solve sets a time limit, and a tree search a node limit, far above what its model needs.

#include <cstddef>
#include <string>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsInfo.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/model/objective_sense.h"
#include "hylix/testing/certificate.h"
#include "hylix/testing/hand_models.h"
#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {
        using ::testing::DoubleNear;
        using ::testing::ElementsAre;
        using testing::PlainModel;

        // How far a value of a ray may lie from the one worked by hand, and the tolerance of a certificate.
        constexpr double kTolerance = 1e-7;

        // A solver that holds `plain`, quiet and bounded, with presolve as `presolve` says.
        void make(Highs& highs, const PlainModel& plain, const bool presolve)
        {
            ASSERT_TRUE(testing::pass_plain(highs, plain));
            if (!presolve)
            {
                ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            }
        }

        // The dual ray HiGHS gives, asked for its values; empty where it has none.
        std::vector<double> dual_ray_of(Highs& highs)
        {
            bool has_ray = false;
            std::vector<double> values(static_cast<std::size_t>(highs.getNumRow()), 0.0);
            EXPECT_EQ(highs.getDualRay(has_ray, values.data()), HighsStatus::kOk);
            return has_ray ? values : std::vector<double>{};
        }

        // The primal ray HiGHS gives, asked for its values; empty where it has none.
        std::vector<double> primal_ray_of(Highs& highs)
        {
            bool has_ray = false;
            std::vector<double> values(static_cast<std::size_t>(highs.getNumCol()), 0.0);
            EXPECT_EQ(highs.getPrimalRay(has_ray, values.data()), HighsStatus::kOk);
            return has_ray ? values : std::vector<double>{};
        }

        // Whether HiGHS holds a dual ray in hand, asked without values, which runs nothing.
        bool has_dual_ray_in_hand(Highs& highs)
        {
            bool has_ray = false;
            EXPECT_EQ(highs.getDualRay(has_ray, nullptr), HighsStatus::kOk);
            return has_ray;
        }

        // Whether HiGHS holds a primal ray in hand, asked without values, which runs nothing.
        bool has_primal_ray_in_hand(Highs& highs)
        {
            bool has_ray = false;
            EXPECT_EQ(highs.getPrimalRay(has_ray, nullptr), HighsStatus::kOk);
            return has_ray;
        }

        TEST(HighsRayBehaviourTest, AnInfeasibleRunWithoutPresolveLeavesADualRayInHandThatCostsNoSolve)
        {
            const PlainModel plain = testing::conflicting_rows().model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, false));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
            const HighsInt iterations = highs.getInfo().simplex_iteration_count;

            EXPECT_TRUE(has_dual_ray_in_hand(highs));
            const std::vector<double> ray = dual_ray_of(highs);

            EXPECT_TRUE(testing::check_dual_ray(plain, ray, kTolerance));
            EXPECT_THAT(ray, ElementsAre(DoubleNear(1.0, kTolerance), DoubleNear(-1.0, kTolerance)));
            EXPECT_EQ(highs.getInfo().simplex_iteration_count, iterations);
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
        }

        // The multipliers have the signs of the duals of a minimised model, whatever the sense: not negative on a row
        // whose lower bound the proof uses, not positive on one whose upper bound it uses.
        TEST(HighsRayBehaviourTest, TheSignsOfADualRayAreThoseOfAMinimisedModelInEitherSense)
        {
            PlainModel plain = testing::conflicting_rows().model;
            plain.maximise = true;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, false));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);

            const std::vector<double> ray = dual_ray_of(highs);

            EXPECT_TRUE(testing::check_dual_ray(plain, ray, kTolerance));
            EXPECT_THAT(ray, ElementsAre(DoubleNear(1.0, kTolerance), DoubleNear(-1.0, kTolerance)));
        }

        // What a call of HiGHS left of the solver that a solve would change.
        struct SolverState
        {
            double run_time;
            HighsInt simplex_iterations;
            HighsModelStatus model_status;
            std::vector<double> costs;
        };

        SolverState state_of(const Highs& highs)
        {
            return SolverState{
                .run_time = highs.getRunTime(),
                .simplex_iterations = highs.getInfo().simplex_iteration_count,
                .model_status = highs.getModelStatus(),
                .costs = highs.getLp().col_cost_,
            };
        }

        void expect_same_state(const SolverState& before, const SolverState& after)
        {
            EXPECT_EQ(after.run_time, before.run_time);
            EXPECT_EQ(after.simplex_iterations, before.simplex_iterations);
            EXPECT_EQ(after.model_status, before.model_status);
            EXPECT_EQ(after.costs, before.costs);
        }

        // Asked with null, HiGHS only reports whether it records a ray: no solve runs, though no ray is at hand and the
        // model is infeasible, where asked with an array it would solve.
        TEST(HighsRayBehaviourTest, AskedWithNullHighsOnlyReportsWhetherItRecordsARay)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::infeasible_program().model, true));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            const SolverState before = state_of(highs);

            EXPECT_FALSE(has_dual_ray_in_hand(highs));
            EXPECT_FALSE(has_primal_ray_in_hand(highs));

            expect_same_state(before, state_of(highs));
        }

        // A ray recorded beside the factor of its run is given by a copy or one solve with the factor: no run.
        TEST(HighsRayBehaviourTest, ARecordedRayWithAFactorIsGivenWithoutARun)
        {
            Highs infeasible;
            ASSERT_NO_FATAL_FAILURE(make(infeasible, testing::conflicting_rows().model, false));
            ASSERT_EQ(infeasible.run(), HighsStatus::kOk);
            Highs unbounded;
            ASSERT_NO_FATAL_FAILURE(make(unbounded, testing::unbounded_program().model, false));
            ASSERT_EQ(unbounded.run(), HighsStatus::kOk);
            ASSERT_TRUE(infeasible.hasInvert() && unbounded.hasInvert());
            const SolverState infeasible_before = state_of(infeasible);
            const SolverState unbounded_before = state_of(unbounded);

            EXPECT_FALSE(dual_ray_of(infeasible).empty());
            EXPECT_FALSE(primal_ray_of(unbounded).empty());

            expect_same_state(infeasible_before, state_of(infeasible));
            expect_same_state(unbounded_before, state_of(unbounded));
        }

        // A run that ends before the simplex method, as on a pair of bounds that crosses, leaves no factor and no ray;
        // asked for one with an array, HiGHS would solve and then assert that a factor followed, which it does not.
        TEST(HighsRayBehaviourTest, ARunThatNeverReachesTheSimplexMethodLeavesNoFactorAndNoRay)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::crossing_bounds().model, false));
            ASSERT_NE(highs.run(), HighsStatus::kError);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);

            EXPECT_FALSE(highs.hasInvert());
            EXPECT_FALSE(has_dual_ray_in_hand(highs));
        }

        // An edit drops the record of the ray.
        TEST(HighsRayBehaviourTest, AnEditDropsARecordedRay)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::conflicting_rows().model, false));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_TRUE(has_dual_ray_in_hand(highs));

            ASSERT_EQ(highs.changeColBounds(0, 0.0, 9.0), HighsStatus::kOk);

            EXPECT_FALSE(has_dual_ray_in_hand(highs));
        }

        TEST(HighsRayBehaviourTest, AnInfeasibleRunWithPresolveLeavesNoDualRayInHand)
        {
            const PlainModel plain = testing::infeasible_program().model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, true));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);

            EXPECT_FALSE(has_dual_ray_in_hand(highs));
        }

        // Asked for its values with no ray in hand, HiGHS solves the model once more, with zero costs, presolve off,
        // the simplex method and its relaxation, and puts back the costs and the settings it changed.
        TEST(HighsRayBehaviourTest, ADualRayNotInHandIsMadeByASolveOfItsOwnThatLeavesTheCostsAndSettings)
        {
            const PlainModel plain = testing::infeasible_program().model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, true));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            const std::vector<double> ray = dual_ray_of(highs);

            EXPECT_TRUE(testing::check_dual_ray(plain, ray, kTolerance));
            EXPECT_THAT(ray, ElementsAre(DoubleNear(1.0, kTolerance)));
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
            EXPECT_THAT(highs.getLp().col_cost_, ElementsAre(1.0));
            std::string presolve;
            ASSERT_EQ(highs.getOptionValue("presolve", presolve), HighsStatus::kOk);
            EXPECT_EQ(presolve, "choose");
            EXPECT_TRUE(has_dual_ray_in_hand(highs));
        }

        // The costs HiGHS put back reach the simplex method too: a solve after the model is made feasible minimises
        // the model's own objective.
        TEST(HighsRayBehaviourTest, AfterADualRayMadeByASolveTheModelSolvesWithItsOwnCosts)
        {
            const PlainModel plain = testing::conflicting_rows().model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, true));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_FALSE(dual_ray_of(highs).empty());

            ASSERT_EQ(highs.changeRowBounds(1, -kHighsInf, 10.0), HighsStatus::kOk);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, 4.0, kTolerance);
        }

        TEST(HighsRayBehaviourTest, AnOptimalRunHasNoDualRayAndAskingForOneSolvesNothing)
        {
            const PlainModel plain = testing::program(ObjectiveSense::kMinimize).model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, false));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            const HighsInt iterations = highs.getInfo().simplex_iteration_count;

            EXPECT_TRUE(dual_ray_of(highs).empty());
            EXPECT_TRUE(primal_ray_of(highs).empty());

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_EQ(highs.getInfo().simplex_iteration_count, iterations);
            EXPECT_TRUE(highs.getBasis().valid);
        }

        // Asked of a feasible model, the solve of its own finds no ray, and HiGHS forgets the model's status.
        TEST(HighsRayBehaviourTest, ADualRayOfAModelNotSolvedSolvesItAndForgetsItsStatusWhereThereIsNone)
        {
            const PlainModel plain = testing::program(ObjectiveSense::kMinimize).model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, true));

            EXPECT_TRUE(dual_ray_of(highs).empty());

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kNotset);
            EXPECT_GT(highs.getInfo().simplex_iteration_count, 0);
            EXPECT_THAT(highs.getLp().col_cost_, ElementsAre(2.0, 3.0, 1.0, -1.0));
        }

        TEST(HighsRayBehaviourTest, AModelWithNoRowHasNoRayOfEitherKind)
        {
            PlainModel plain = testing::crossing_bounds().model;
            plain.rows.clear();
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, true));
            ASSERT_NE(highs.run(), HighsStatus::kError);

            EXPECT_TRUE(dual_ray_of(highs).empty());
            EXPECT_TRUE(primal_ray_of(highs).empty());
        }

        TEST(HighsRayBehaviourTest, AnUnboundedRunWithoutPresolveLeavesAPrimalRayInHand)
        {
            const PlainModel plain = testing::unbounded_program().model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, false));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kUnbounded);
            const HighsInt iterations = highs.getInfo().simplex_iteration_count;

            EXPECT_TRUE(has_primal_ray_in_hand(highs));
            const std::vector<double> ray = primal_ray_of(highs);

            EXPECT_TRUE(testing::check_primal_ray(plain, ray, kTolerance));
            EXPECT_THAT(ray, ElementsAre(DoubleNear(1.0, kTolerance), DoubleNear(1.0, kTolerance)));
            EXPECT_EQ(highs.getInfo().simplex_iteration_count, iterations);
        }

        // The direction improves the objective in the model's own sense.
        TEST(HighsRayBehaviourTest, APrimalRayOfAMaximisedModelIncreasesItsObjective)
        {
            PlainModel plain = testing::unbounded_program().model;
            plain.maximise = true;
            plain.columns[0].cost = 1.0;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, false));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kUnbounded);

            const std::vector<double> ray = primal_ray_of(highs);

            EXPECT_TRUE(testing::check_primal_ray(plain, ray, kTolerance));
            EXPECT_THAT(ray, ElementsAre(DoubleNear(1.0, kTolerance), DoubleNear(1.0, kTolerance)));
        }

        TEST(HighsRayBehaviourTest, APrimalRayNotInHandIsMadeByASolveOfItsOwn)
        {
            const PlainModel plain = testing::unbounded_program().model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, true));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            const HighsModelStatus status = highs.getModelStatus();
            ASSERT_TRUE(status == HighsModelStatus::kUnbounded || status == HighsModelStatus::kUnboundedOrInfeasible);

            const std::vector<double> ray = primal_ray_of(highs);

            EXPECT_TRUE(testing::check_primal_ray(plain, ray, kTolerance));
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kUnbounded);
            std::string presolve;
            ASSERT_EQ(highs.getOptionValue("presolve", presolve), HighsStatus::kOk);
            EXPECT_EQ(presolve, "choose");
        }

        TEST(HighsRayBehaviourTest, AnInfeasibleModelHasNoPrimalRayAndAnUnboundedOneNoDualRay)
        {
            Highs infeasible;
            ASSERT_NO_FATAL_FAILURE(make(infeasible, testing::conflicting_rows().model, false));
            ASSERT_EQ(infeasible.run(), HighsStatus::kOk);
            Highs unbounded;
            ASSERT_NO_FATAL_FAILURE(make(unbounded, testing::unbounded_program().model, false));
            ASSERT_EQ(unbounded.run(), HighsStatus::kOk);

            EXPECT_TRUE(primal_ray_of(infeasible).empty());
            EXPECT_TRUE(dual_ray_of(unbounded).empty());
        }

        // For a mixed-integer model the solve of its own is of the continuous relaxation, so a ray proves the
        // relaxation infeasible, and a model infeasible by its integrality alone has none.
        TEST(HighsRayBehaviourTest, ADualRayOfAMixedIntegerModelIsOneOfItsRelaxation)
        {
            PlainModel relaxation_infeasible = testing::conflicting_rows().model;
            relaxation_infeasible.columns[0].integer = true;
            // 2x = 1 with x integer in [0, 1]: x = 0.5 meets the relaxation.
            PlainModel integrality_infeasible{
                .maximise = false,
                .offset = 0.0,
                .columns = {{.cost = 1.0, .lower = 0.0, .upper = 1.0, .integer = true}},
                .rows = {{.entries = {{.variable = 0, .coefficient = 2.0}}, .lower = 1.0, .upper = 1.0}},
            };
            Highs first;
            ASSERT_NO_FATAL_FAILURE(make(first, relaxation_infeasible, true));
            ASSERT_EQ(first.run(), HighsStatus::kOk);
            Highs second;
            ASSERT_NO_FATAL_FAILURE(make(second, integrality_infeasible, true));
            ASSERT_EQ(second.run(), HighsStatus::kOk);
            ASSERT_EQ(second.getModelStatus(), HighsModelStatus::kInfeasible);

            EXPECT_TRUE(testing::check_dual_ray(relaxation_infeasible, dual_ray_of(first), kTolerance));
            EXPECT_TRUE(dual_ray_of(second).empty());
            EXPECT_EQ(second.getModelStatus(), HighsModelStatus::kNotset);
        }
    } // namespace
} // namespace hylix
