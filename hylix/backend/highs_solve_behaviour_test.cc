// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's runs that `solve` and its outcomes rest on, each fact pinned by a test that calls HiGHS
// itself: the model status and the status of the primal point for each way a run ends, the signs of the
// duals, which methods ask the interrupt callback and with what, and how the callback carries the
// log. No test here uses the library.
//
// Every solve sets a time limit far above what its model needs, and a mixed-integer one a node limit too; every
// solver here solves on the calling thread's scheduler of one thread.

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsCallback.h"
#include "highs/lp_data/HighsInfo.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {

        using ::testing::DoubleNear;
        using ::testing::ElementsAre;
        using ::testing::EndsWith;

        // How far an answer of the solver may lie from the one worked by hand.
        constexpr double kTolerance = 1e-7;

        // Adds a row of `columns` with `coefficients` within `[lower, upper]`.
        template<std::size_t kLength>
            requires(kLength >= 1)
        void add_row(Highs& highs, const double lower, const double upper, const std::array<HighsInt, kLength>& columns,
                     const std::array<double, kLength>& coefficients)
        {
            ASSERT_EQ(highs.addRow(lower, upper, static_cast<HighsInt>(kLength), columns.data(), coefficients.data()),
                      HighsStatus::kOk);
        }

        // Makes `highs` hold a program solved by the simplex method in a few iterations, presolve off:
        //
        //     minimise 2x + 3y + z - w
        //     r0: x + y >= 4
        //     r1: x - y <= 2
        //     0 <= x <= 5, y >= 0, z >= 0, 0 <= w <= 2
        //
        // At the optimum r0 and r1 are tight, x = 3, y = 1, z = 0 at its lower bound, w = 2 at its upper bound,
        // and the objective is 2 * 3 + 3 * 1 - 2 = 7.
        //
        // The duals, worked by hand. HiGHS's reduced cost of a column is its cost less the duals times its column,
        // `d = c - A^T y`. x and y are basic, so their reduced costs are 0: 2 = y0 + y1 and 3 = y0 - y1, so the dual
        // of r0 is 2.5 and that of r1 is -0.5. z and w stand in no row: their reduced costs are their costs, 1 and
        // -1.
        void make_program(Highs& highs, const ObjSense sense)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            const double sign = sense == ObjSense::kMinimize ? 1.0 : -1.0;
            ASSERT_EQ(highs.addCol(sign * 2.0, 0.0, 5.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(sign * 3.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(sign * 1.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(sign * -1.0, 0.0, 2.0, 0, nullptr, nullptr), HighsStatus::kOk);
            add_row<2>(highs, 4.0, kHighsInf, {0, 1}, {1.0, 1.0});
            add_row<2>(highs, -kHighsInf, 2.0, {0, 1}, {1.0, -1.0});
            ASSERT_EQ(highs.changeObjectiveSense(sense), HighsStatus::kOk);
        }

        // Makes `highs` hold a knapsack of six binaries: maximise the values 10, 13, 7, 8, 9, 4 within the weights
        // 5, 7, 4, 5, 6, 3 summing to at most 15, presolve off. The optimum is 27, of the items of weights 5, 7 and
        // 3.
        void make_knapsack(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            const std::array<double, 6> values = {10.0, 13.0, 7.0, 8.0, 9.0, 4.0};
            for (const double value : values)
            {
                ASSERT_EQ(highs.addCol(value, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            const std::array<HighsVarType, 6> kinds = {
                HighsVarType::kInteger, HighsVarType::kInteger, HighsVarType::kInteger,
                HighsVarType::kInteger, HighsVarType::kInteger, HighsVarType::kInteger,
            };
            ASSERT_EQ(highs.changeColsIntegrality(0, 5, kinds.data()), HighsStatus::kOk);
            add_row<6>(highs, -kHighsInf, 15.0, {0, 1, 2, 3, 4, 5}, {5.0, 7.0, 4.0, 5.0, 6.0, 3.0});
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);
        }

        // Turns off every heuristic of the tree search and its cuts, so that no feasible point is found but by
        // branching.
        void without_heuristics(Highs& highs)
        {
            ASSERT_EQ(highs.setOptionValue("mip_heuristic_effort", 0.0), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("mip_heuristic_run_feasibility_jump", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("mip_heuristic_run_rins", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("mip_heuristic_run_rens", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("mip_heuristic_run_root_reduced_cost", false), HighsStatus::kOk);
        }

        // Makes `highs` hold a knapsack whose values are its weights and five more, of 24 binaries, presolve off: a
        // model whose relaxation leaves a gap that only branching closes. The weights are `10 + (37 i mod 41)`, and
        // the capacity is half their sum.
        void make_correlated_knapsack(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            constexpr HighsInt kItems = 24;
            std::vector<HighsInt> columns;
            std::vector<double> weights;
            double total = 0.0;
            for (HighsInt item = 0; item < kItems; ++item)
            {
                const double weight = 10.0 + static_cast<double>((37 * item) % 41);
                ASSERT_EQ(highs.addCol(weight + 5.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
                ASSERT_EQ(highs.changeColIntegrality(item, HighsVarType::kInteger), HighsStatus::kOk);
                columns.push_back(item);
                weights.push_back(weight);
                total += weight;
            }
            ASSERT_EQ(highs.addRow(-kHighsInf, std::floor(total / 2.0), kItems, columns.data(), weights.data()),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);
        }

        // Makes `highs` hold a subset sum of twelve binaries, presolve off: the weights are the primes from 3 to 41,
        // which must sum to exactly 118, half their sum, and nothing is minimised. A rounding of its relaxation
        // seldom meets the equation, so with the heuristics off a feasible point is found only by branching.
        void make_subset_sum(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            const std::array<double, 12> weights = {
                3.0, 5.0, 7.0, 11.0, 13.0, 17.0, 19.0, 23.0, 29.0, 31.0, 37.0, 41.0,
            };
            std::array<HighsInt, 12> columns{};
            for (HighsInt item = 0; item < 12; ++item)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
                ASSERT_EQ(highs.changeColIntegrality(item, HighsVarType::kInteger), HighsStatus::kOk);
                columns[static_cast<std::size_t>(item)] = item;
            }
            add_row<12>(highs, 118.0, 118.0, columns, weights);
        }

        // Makes `highs` hold a model whose rows have no integer point and whose relaxation is feasible:
        // 2a + 2b = 3 with a and b integer in [0, 5]. No rounding finds a feasible point.
        void make_integer_infeasible(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(1.0, 0.0, 5.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(1.0, 0.0, 5.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsVarType, 2> kinds = {HighsVarType::kInteger, HighsVarType::kInteger};
            ASSERT_EQ(highs.changeColsIntegrality(0, 1, kinds.data()), HighsStatus::kOk);
            add_row<2>(highs, 3.0, 3.0, {0, 1}, {2.0, 2.0});
        }

        // What a run ended on: the status `run` returned, the model status and the status of the primal point.
        struct RunEnd
        {
            HighsStatus status;
            HighsModelStatus model_status;
            HighsInt primal_solution_status;
        };

        RunEnd run(Highs& highs)
        {
            const HighsStatus status = highs.run();
            return RunEnd{
                .status = status,
                .model_status = highs.getModelStatus(),
                .primal_solution_status = highs.getInfo().primal_solution_status,
            };
        }

        // Makes the callback of `highs` ask to stop at its first call of `callback_type`, and counts the calls.
        void stop_at_first_call(Highs& highs, const int callback_type, int& calls)
        {
            ASSERT_EQ(highs.setCallback(
                          [&calls](const int /*type*/, const std::string& /*message*/,
                                   const HighsCallbackOutput* /*output*/, HighsCallbackInput* input, void* /*data*/)
            {
                ++calls;
                input->user_interrupt = true;
            }),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.startCallback(callback_type), HighsStatus::kOk);
        }

        // The model status and the status of the primal point for each way a run ends.

        TEST(HighsSolveBehaviourTest, AnOptimalProgramHasAFeasiblePrimalAndDualPoint)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kOk);
            EXPECT_EQ(end.model_status, HighsModelStatus::kOptimal);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusFeasible);
            EXPECT_EQ(highs.getInfo().dual_solution_status, kSolutionStatusFeasible);
            EXPECT_TRUE(highs.getSolution().value_valid);
            EXPECT_TRUE(highs.getSolution().dual_valid);
        }

        TEST(HighsSolveBehaviourTest, ATimeLimitOfZeroStopsAProgramWithAWarning)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("time_limit", 0.0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kWarning);
            EXPECT_EQ(end.model_status, HighsModelStatus::kTimeLimit);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusInfeasible);
        }

        TEST(HighsSolveBehaviourTest, AnIterationLimitOfZeroStopsAProgramWithAWarning)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("simplex_iteration_limit", 0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kWarning);
            EXPECT_EQ(end.model_status, HighsModelStatus::kIterationLimit);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusInfeasible);
        }

        // A node limit of zero stops a tree search before its root has found a point, whatever the model; a small
        // model is solved at its root before a limit of one node or more is reached.
        TEST(HighsSolveBehaviourTest, ANodeLimitOfZeroStopsATreeSearchBeforeItHasAPoint)
        {
            Highs highs;
            make_subset_sum(highs);
            without_heuristics(highs);
            ASSERT_EQ(highs.setOptionValue("mip_max_nodes", 0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kWarning);
            EXPECT_EQ(end.model_status, HighsModelStatus::kSolutionLimit);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusNone);
            EXPECT_FALSE(highs.getSolution().value_valid);
        }

        TEST(HighsSolveBehaviourTest, ALimitOnImprovingSolutionsStopsATreeSearchWithItsIncumbent)
        {
            Highs highs;
            make_correlated_knapsack(highs);
            without_heuristics(highs);
            ASSERT_EQ(highs.setOptionValue("mip_max_improving_sols", 1), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kWarning);
            EXPECT_EQ(end.model_status, HighsModelStatus::kSolutionLimit);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusFeasible);
        }

        TEST(HighsSolveBehaviourTest, AnObjectiveTargetReachedStopsATreeSearchWithItsIncumbent)
        {
            Highs highs;
            make_correlated_knapsack(highs);
            ASSERT_EQ(highs.setOptionValue("objective_target", 1.0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kOk);
            EXPECT_EQ(end.model_status, HighsModelStatus::kObjectiveTarget);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusFeasible);
        }

        // The dual simplex method of a minimised program ends the run once its dual objective lies above the bound,
        // which it checks between its iterations, after each factorisation. Minimise x + y within x + y >= 15 and
        // 5 <= x, y <= 10: the start at the lower bounds is dual feasible, of dual objective 10, above the bound 1
        // before the first iteration; the optimum is 15.
        TEST(HighsSolveBehaviourTest, AnObjectiveBoundBelowTheDualObjectiveStopsTheDualSimplexOfAMinimisedProgram)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(1.0, 5.0, 10.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(1.0, 5.0, 10.0, 0, nullptr, nullptr), HighsStatus::kOk);
            add_row<2>(highs, 15.0, kHighsInf, {0, 1}, {1.0, 1.0});
            ASSERT_EQ(highs.setOptionValue("objective_bound", 1.0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.model_status, HighsModelStatus::kObjectiveBound);
        }

        // The check falls between iterations alone: the program, of optimum 7, reaches it in so few iterations that
        // its dual objective passes the bound 5 only at the end, and the run ends optimal.
        TEST(HighsSolveBehaviourTest, ADualSimplexThatPassesTheObjectiveBoundAtItsOptimumEndsOptimal)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("objective_bound", 5.0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.model_status, HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, 7.0, kTolerance);
        }

        // The dual simplex method reads the bound of a minimised program alone: a maximised one, of optimum -7, is
        // solved to its optimum past a bound of -100.
        TEST(HighsSolveBehaviourTest, AnObjectiveBoundDoesNothingToTheDualSimplexOfAMaximisedProgram)
        {
            Highs highs;
            make_program(highs, ObjSense::kMaximize);
            ASSERT_EQ(highs.setOptionValue("objective_bound", -100.0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.model_status, HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, -7.0, kTolerance);
        }

        // The tree search prunes its nodes by the bound but keeps every point it finds: a bound no packing of the
        // knapsack beats still ends the search optimal at 27.
        TEST(HighsSolveBehaviourTest, ATreeSearchKeepsThePointsItFindsPastTheObjectiveBound)
        {
            Highs highs;
            make_knapsack(highs);
            ASSERT_EQ(highs.setOptionValue("objective_bound", -28.0), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.model_status, HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, 27.0, kTolerance);
        }

        // Scaling the costs of the program, of at most 3 in size, by 2^100 would make them pass the infinite cost:
        // the run is refused before it starts, and sets no model status.
        TEST(HighsSolveBehaviourTest, AUserScaleThatWouldMakeACostInfiniteRefusesTheRun)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("user_objective_scale", 100), HighsStatus::kOk);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kError);
            EXPECT_EQ(end.model_status, HighsModelStatus::kNotset);
        }

        TEST(HighsSolveBehaviourTest, AnInterruptOfTheSimplexMethodStopsTheRunWithAWarning)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            int calls = 0;
            stop_at_first_call(highs, kCallbackSimplexInterrupt, calls);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kWarning);
            EXPECT_EQ(end.model_status, HighsModelStatus::kInterrupt);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusInfeasible);
            EXPECT_EQ(calls, 1);
        }

        TEST(HighsSolveBehaviourTest, AnInterruptOfATreeSearchWithNoIncumbentStopsItWithoutAPoint)
        {
            Highs highs;
            make_subset_sum(highs);
            without_heuristics(highs);
            int calls = 0;
            stop_at_first_call(highs, kCallbackMipInterrupt, calls);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kWarning);
            EXPECT_EQ(end.model_status, HighsModelStatus::kInterrupt);
            EXPECT_EQ(end.primal_solution_status, kSolutionStatusNone);
            EXPECT_EQ(calls, 1);
        }

        TEST(HighsSolveBehaviourTest, AnInfeasibleProgramIsReportedInfeasible)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            add_row<1>(highs, 2.0, kHighsInf, {0}, {1.0});

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kOk);
            EXPECT_EQ(end.model_status, HighsModelStatus::kInfeasible);
        }

        TEST(HighsSolveBehaviourTest, AnUnboundedProgramIsReportedUnbounded)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(-1.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(0.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            add_row<2>(highs, -kHighsInf, 1.0, {0, 1}, {1.0, -1.0});

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kOk);
            EXPECT_EQ(end.model_status, HighsModelStatus::kUnbounded);
        }

        TEST(HighsSolveBehaviourTest, AnIntegerInfeasibleModelIsReportedInfeasible)
        {
            Highs highs;
            make_integer_infeasible(highs);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kOk);
            EXPECT_EQ(end.model_status, HighsModelStatus::kInfeasible);
        }

        // Makes the callback of `highs` sleep `pause` at its first question of the interrupt type `type`, and never
        // ask to stop: a lower bound on the run's time that holds whatever the machine's load.
        void pause_at_first_question(Highs& highs, const int type, const std::chrono::milliseconds pause)
        {
            ASSERT_EQ(highs.setCallback(
                          [pause, paused = false](const int /*type*/, const std::string& /*message*/,
                                                  const HighsCallbackOutput* /*output*/, HighsCallbackInput* input,
                                                  void* /*data*/) mutable
            {
                if (!paused)
                {
                    paused = true;
                    std::this_thread::sleep_for(pause);
                }
                input->user_interrupt = false;
            }),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.startCallback(type), HighsStatus::kOk);
        }

        // Runs `highs` once with a pause of 1.1 seconds at its first question of `type`, so that its run clock is past
        // 1.1 seconds for certain, then sets its time limit to 1 second and makes it start cold.
        void spend_past_the_limit(Highs& highs, const int type)
        {
            pause_at_first_question(highs, type, std::chrono::milliseconds(1100));
            ASSERT_NE(highs.run(), HighsStatus::kError);
            ASSERT_GE(highs.getRunTime(), 1.1);
            ASSERT_EQ(highs.setCallback(HighsCallbackFunctionType{}), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("time_limit", 1.0), HighsStatus::kOk);
            ASSERT_EQ(highs.clearSolver(), HighsStatus::kOk);
        }

        // HiGHS's run clock is not reset by a run: the time it reports is that of every run since the solver was made,
        // or since its clocks were last zeroed. The second run pauses two milliseconds, so its time is not nothing.
        TEST(HighsSolveBehaviourTest, TheRunTimeCountsEveryRunSinceTheSolverWasMade)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);
            const double first = highs.getRunTime();
            pause_at_first_question(highs, kCallbackSimplexInterrupt, std::chrono::milliseconds(2));
            ASSERT_EQ(highs.clearSolver(), HighsStatus::kOk);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            EXPECT_GE(highs.getRunTime(), first + 0.002);
        }

        // A continuous model's time limit is held to that clock: after a first run of more than a second, a second
        // run under a limit of a second stops at once.
        TEST(HighsSolveBehaviourTest, AContinuousModelsTimeLimitIsHeldToTheTimeOfEveryRun)
        {
            Highs program;
            make_program(program, ObjSense::kMinimize);
            spend_past_the_limit(program, kCallbackSimplexInterrupt);

            EXPECT_EQ(run(program).model_status, HighsModelStatus::kTimeLimit);
        }

        // The tree search holds its time limit to a clock of its own, started with its run: a second run has its
        // whole second, of which a tiny model needs a fraction.
        TEST(HighsSolveBehaviourTest, ATreeSearchsTimeLimitIsHeldToItsOwnRun)
        {
            Highs knapsack;
            make_knapsack(knapsack);
            spend_past_the_limit(knapsack, kCallbackMipInterrupt);

            EXPECT_EQ(run(knapsack).model_status, HighsModelStatus::kOptimal);
        }

        // With the clocks zeroed, a continuous model's second run has its whole second, of which it needs a fraction.
        TEST(HighsSolveBehaviourTest, ZeroingTheClocksHoldsATimeLimitToTheRunAlone)
        {
            Highs program;
            make_program(program, ObjSense::kMinimize);
            spend_past_the_limit(program, kCallbackSimplexInterrupt);

            program.zeroAllClocks();

            EXPECT_EQ(run(program).model_status, HighsModelStatus::kOptimal);
        }

        // A tree search reports its gap as a fraction, 0 at the optimum, and its node count.
        TEST(HighsSolveBehaviourTest, AnOptimalTreeSearchReportsItsGapAsAFractionAndItsNodes)
        {
            Highs highs;
            make_knapsack(highs);

            const RunEnd end = run(highs);

            ASSERT_EQ(end.model_status, HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, 27.0, kTolerance);
            EXPECT_NEAR(highs.getInfo().mip_dual_bound, 27.0, kTolerance);
            EXPECT_EQ(highs.getInfo().mip_gap, 0.0);
            EXPECT_GE(highs.getInfo().mip_node_count, 1);
            EXPECT_FALSE(highs.getSolution().dual_valid);
        }

        // The signs of the duals. HiGHS's reduced cost is `d = c - A^T y` for a minimised model, so a
        // tight row `>=` has a dual that is not negative and a tight row `<=` one that is not positive.
        TEST(HighsSolveBehaviourTest, TheDualsOfAMinimisedProgramAreThoseWorkedByHand)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            EXPECT_NEAR(highs.getInfo().objective_function_value, 7.0, kTolerance);
            EXPECT_THAT(highs.getSolution().col_value,
                        ElementsAre(DoubleNear(3.0, kTolerance), DoubleNear(1.0, kTolerance),
                                    DoubleNear(0.0, kTolerance), DoubleNear(2.0, kTolerance)));
            EXPECT_THAT(highs.getSolution().row_dual,
                        ElementsAre(DoubleNear(2.5, kTolerance), DoubleNear(-0.5, kTolerance)));
            EXPECT_THAT(highs.getSolution().col_dual,
                        ElementsAre(DoubleNear(0.0, kTolerance), DoubleNear(0.0, kTolerance),
                                    DoubleNear(1.0, kTolerance), DoubleNear(-1.0, kTolerance)));
        }

        // The same program with every cost negated and maximised: the same point, and HiGHS's duals are those of
        // `d = c - A^T y` with the negated costs, every sign turned.
        TEST(HighsSolveBehaviourTest, TheDualsOfAMaximisedProgramAreTheMinimisedOnesNegated)
        {
            Highs highs;
            make_program(highs, ObjSense::kMaximize);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            EXPECT_NEAR(highs.getInfo().objective_function_value, -7.0, kTolerance);
            EXPECT_THAT(highs.getSolution().row_dual,
                        ElementsAre(DoubleNear(-2.5, kTolerance), DoubleNear(0.5, kTolerance)));
            EXPECT_THAT(highs.getSolution().col_dual,
                        ElementsAre(DoubleNear(0.0, kTolerance), DoubleNear(0.0, kTolerance),
                                    DoubleNear(-1.0, kTolerance), DoubleNear(1.0, kTolerance)));
        }

        // Which methods ask the interrupt callback, how often, and with what data.

        // What one call of an interrupt callback was handed.
        struct InterruptCall
        {
            int type;
            HighsInt simplex_iterations;
            HighsInt ipm_iterations;
            std::int64_t mip_nodes;
            double objective;
            double mip_dual_bound;
            double mip_gap;
            double running_time;
        };

        // Makes `highs` record every call of the four interrupt types, and never stop.
        void record_interrupts(Highs& highs, std::vector<InterruptCall>& calls)
        {
            ASSERT_EQ(highs.setCallback(
                          [&calls](const int type, const std::string& /*message*/, const HighsCallbackOutput* output,
                                   HighsCallbackInput* input, void* /*data*/)
            {
                calls.push_back(InterruptCall{
                    .type = type,
                    .simplex_iterations = output->simplex_iteration_count,
                    .ipm_iterations = output->ipm_iteration_count,
                    .mip_nodes = output->mip_node_count,
                    .objective = output->objective_function_value,
                    .mip_dual_bound = output->mip_dual_bound,
                    .mip_gap = output->mip_gap,
                    .running_time = output->running_time,
                });
                input->user_interrupt = false;
            }),
                      HighsStatus::kOk);
            for (const int type :
                 {kCallbackSimplexInterrupt, kCallbackIpmInterrupt, kCallbackMipInterrupt, kCallbackQpInterrupt})
            {
                ASSERT_EQ(highs.startCallback(type), HighsStatus::kOk);
            }
        }

        // The simplex method asks about once an iteration, with its iteration count and nothing else.
        TEST(HighsSolveBehaviourTest, TheSimplexMethodAsksWithItsIterationCountAlone)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            std::vector<InterruptCall> calls;
            record_interrupts(highs, calls);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            ASSERT_FALSE(calls.empty());
            for (const InterruptCall& call : calls)
            {
                EXPECT_EQ(call.type, kCallbackSimplexInterrupt);
                EXPECT_GE(call.simplex_iterations, 0);
                EXPECT_EQ(call.ipm_iterations, -1);
                EXPECT_EQ(call.mip_nodes, -1);
                EXPECT_EQ(call.objective, -kHighsInf);
                EXPECT_EQ(call.running_time, -1.0);
            }
            EXPECT_GE(calls.size(), static_cast<std::size_t>(highs.getInfo().simplex_iteration_count));
        }

        // The barrier method asks with its iteration count in its main loop, and with no count, -1, from its linear
        // solver, its basis and its crossover; with nothing else either way.
        TEST(HighsSolveBehaviourTest, TheBarrierMethodAsksWithItsIterationCountAlone)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("solver", "ipx"), HighsStatus::kOk);
            std::vector<InterruptCall> calls;
            record_interrupts(highs, calls);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            std::size_t barrier_calls = 0;
            std::size_t counted_calls = 0;
            for (const InterruptCall& call : calls)
            {
                if (call.type != kCallbackIpmInterrupt)
                {
                    continue;
                }
                ++barrier_calls;
                counted_calls += call.ipm_iterations >= 0 ? 1 : 0;
                EXPECT_GE(call.ipm_iterations, -1);
                EXPECT_EQ(call.simplex_iterations, -1);
                EXPECT_EQ(call.mip_nodes, -1);
                EXPECT_EQ(call.running_time, -1.0);
            }
            EXPECT_GT(counted_calls, 0);
            EXPECT_GT(barrier_calls, counted_calls);
        }

        // The tree search asks with its nodes, its bounds, its gap and its running time; the simplex method of its
        // relaxations asks too.
        TEST(HighsSolveBehaviourTest, TheTreeSearchAsksWithItsProgress)
        {
            Highs highs;
            make_knapsack(highs);
            std::vector<InterruptCall> calls;
            record_interrupts(highs, calls);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            std::size_t tree_calls = 0;
            for (const InterruptCall& call : calls)
            {
                if (call.type != kCallbackMipInterrupt)
                {
                    continue;
                }
                ++tree_calls;
                EXPECT_GE(call.mip_nodes, 0);
                EXPECT_GE(call.running_time, 0.0);
                EXPECT_EQ(call.simplex_iterations, -1);
                EXPECT_FALSE(std::isnan(call.mip_gap));
            }
            EXPECT_GT(tree_calls, 0);
        }

        // The first-order method never asks: a run of it with every interrupt type started ends on its own.
        TEST(HighsSolveBehaviourTest, TheFirstOrderMethodNeverAsks)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("solver", "pdlp"), HighsStatus::kOk);
            std::vector<InterruptCall> calls;
            record_interrupts(highs, calls);

            const RunEnd end = run(highs);

            EXPECT_NE(end.status, HighsStatus::kError);
            EXPECT_EQ(end.model_status, HighsModelStatus::kOptimal);
            EXPECT_TRUE(calls.empty());
        }

        // A stop asked at the first call ends the barrier method at once.
        TEST(HighsSolveBehaviourTest, AStopAskedOfTheBarrierMethodEndsItAtOnce)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("solver", "ipx"), HighsStatus::kOk);
            int calls = 0;
            stop_at_first_call(highs, kCallbackIpmInterrupt, calls);

            const RunEnd end = run(highs);

            EXPECT_EQ(end.status, HighsStatus::kWarning);
            EXPECT_EQ(end.model_status, HighsModelStatus::kInterrupt);
            EXPECT_EQ(calls, 1);
        }

        // The callback and the log: a line logged reaches the callback as `kCallbackLogging`, with no input to
        // write and its kind in the output, and its text ends with its line end.
        TEST(HighsSolveBehaviourTest, ALoggedLineReachesTheCallbackWithItsKindAndNoInput)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            ASSERT_EQ(highs.setOptionValue("output_flag", true), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("log_to_console", false), HighsStatus::kOk);
            std::vector<std::string> lines;
            bool every_input_null = true;
            bool every_kind_known = true;
            ASSERT_EQ(highs.setCallback(
                          [&](const int type, const std::string& message, const HighsCallbackOutput* output,
                              HighsCallbackInput* input, void* /*data*/)
            {
                if (type != kCallbackLogging)
                {
                    return;
                }
                lines.push_back(message);
                every_input_null = every_input_null && input == nullptr;
                const HighsLogType kind = output->log_type;
                every_kind_known = every_kind_known &&
                    (kind == HighsLogType::kInfo || kind == HighsLogType::kDetailed || kind == HighsLogType::kVerbose ||
                     kind == HighsLogType::kWarning || kind == HighsLogType::kError);
            }),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.startCallback(kCallbackLogging), HighsStatus::kOk);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            ASSERT_FALSE(lines.empty());
            EXPECT_TRUE(every_input_null);
            EXPECT_TRUE(every_kind_known);
            EXPECT_THAT(lines.back(), EndsWith("\n"));
        }

        // The lines `highs` logs through its callback in one run of its program, its log on and off the console.
        std::vector<std::string> lines_of_a_run(Highs& highs)
        {
            make_program(highs, ObjSense::kMinimize);
            EXPECT_EQ(highs.setOptionValue("output_flag", true), HighsStatus::kOk);
            EXPECT_EQ(highs.setOptionValue("log_to_console", false), HighsStatus::kOk);
            std::vector<std::string> lines;
            EXPECT_EQ(highs.setCallback(
                          [&lines](const int type, const std::string& message, const HighsCallbackOutput* /*output*/,
                                   HighsCallbackInput* /*input*/, void* /*data*/)
            {
                if (type == kCallbackLogging)
                {
                    lines.push_back(message);
                }
            }),
                      HighsStatus::kOk);
            EXPECT_EQ(highs.startCallback(kCallbackLogging), HighsStatus::kOk);
            EXPECT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);
            return lines;
        }

        // HiGHS logs its header, `Running HiGHS` and its version, once in a process: at the first call of any solver
        // whose log is on. A solver made after that logs no header.
        TEST(HighsSolveBehaviourTest, TheHeaderIsLoggedOnceInAProcess)
        {
            Highs first;
            lines_of_a_run(first);
            Highs second;

            const std::vector<std::string> lines = lines_of_a_run(second);

            ASSERT_FALSE(lines.empty());
            for (const std::string& line : lines)
            {
                EXPECT_EQ(line.find("Running HiGHS"), std::string::npos) << line;
            }
        }

        // Makes `highs` hand each line of its banner it logs to `count`, its log off while the callback is set so that
        // setting it logs nothing, then on, to the callback alone.
        void count_banner_lines(Highs& highs, int& count)
        {
            ASSERT_EQ(highs.setOptionValue("output_flag", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("log_to_console", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setCallback(
                          [&count](const int type, const std::string& message, const HighsCallbackOutput* /*output*/,
                                   HighsCallbackInput* /*input*/, void* /*data*/)
            {
                if (type == kCallbackLogging && message.find("Running HiGHS") != std::string::npos)
                {
                    ++count;
                }
            }),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.startCallback(kCallbackLogging), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("output_flag", true), HighsStatus::kOk);
        }

        // When HiGHS writes its banner, read in a fresh process, where it has written none: not when a solver is made
        // or an option is set, and not at a call of a solver whose log is off, which leaves it to come; at the first
        // call that can log of a solver whose log is on, the naming of the model among them; and never again in the
        // process, neither at a later call nor by another solver. `Highs::logHeader` writes it under a `std::once_flag`
        // of static storage, after it returns early where `output_flag` is off.
        TEST(HighsSolveBehaviourDeathTest, TheBannerIsWrittenAtTheFirstCallThatCanLogOfASolverWhoseLogIsOn)
        {
            GTEST_FLAG_SET(death_test_style, "threadsafe");

            EXPECT_EXIT(
                {
                    int first_count = 0;
                    Highs first;
                    count_banner_lines(first, first_count);
                    const int after_the_options = first_count;
                    static_cast<void>(first.passModelName("first"));
                    const int after_the_first_call = first_count;
                    static_cast<void>(first.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr));
                    const int after_a_second_call = first_count;
                    int second_count = 0;
                    Highs second;
                    count_banner_lines(second, second_count);
                    static_cast<void>(second.passModelName("second"));
                    std::fprintf(stderr,
                                 "after the options %d, after the first call %d, after a second call %d, of a second "
                                 "solver %d\n",
                                 after_the_options, after_the_first_call, after_a_second_call, second_count);
                    std::exit(0);
                },
                ::testing::ExitedWithCode(0),
                "after the options 0, after the first call 1, after a second call 1, of a second solver 0");
        }

        // With `output_flag` off nothing is logged, to the callback either.
        TEST(HighsSolveBehaviourTest, WithOutputOffNoLineReachesTheCallback)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            int lines = 0;
            ASSERT_EQ(highs.setCallback(
                          [&lines](const int type, const std::string& /*message*/,
                                   const HighsCallbackOutput* /*output*/, HighsCallbackInput* /*input*/, void* /*data*/)
            {
                lines += type == kCallbackLogging ? 1 : 0;
            }),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.startCallback(kCallbackLogging), HighsStatus::kOk);

            ASSERT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);

            EXPECT_EQ(lines, 0);
        }

        // Setting a callback that is no function registers none: a type cannot then be started, and nothing is
        // called.
        TEST(HighsSolveBehaviourTest, SettingAnEmptyCallbackRegistersNone)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            int calls = 0;
            stop_at_first_call(highs, kCallbackSimplexInterrupt, calls);

            ASSERT_EQ(highs.setCallback(HighsCallbackFunctionType{}), HighsStatus::kOk);

            EXPECT_EQ(highs.startCallback(kCallbackSimplexInterrupt), HighsStatus::kError);
            EXPECT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);
            EXPECT_EQ(calls, 0);
        }

        // Setting a callback again stops every type started before.
        TEST(HighsSolveBehaviourTest, SettingACallbackAgainStopsEveryTypeStarted)
        {
            Highs highs;
            make_program(highs, ObjSense::kMinimize);
            int calls = 0;
            stop_at_first_call(highs, kCallbackSimplexInterrupt, calls);

            ASSERT_EQ(highs.setCallback(
                          [&calls](const int /*type*/, const std::string& /*message*/,
                                   const HighsCallbackOutput* /*output*/, HighsCallbackInput* /*input*/, void* /*data*/)
            {
                ++calls;
            }),
                      HighsStatus::kOk);

            EXPECT_EQ(run(highs).model_status, HighsModelStatus::kOptimal);
            EXPECT_EQ(calls, 0);
        }

    } // namespace
} // namespace hylix
