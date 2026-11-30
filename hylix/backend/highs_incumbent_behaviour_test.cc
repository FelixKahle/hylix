// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's improving-solution callback that the incumbent handler rests on, each fact pinned by a test
// that calls HiGHS itself: on which thread the callback is called, what it is told and in which space, which
// solutions it is told, and what the user scaling of a run does to what it is told. No test here uses the library.
//
// Every solve sets a time limit of ten seconds and a node limit of ten thousand, far above what its model needs, and
// two threads, which every solver here solves on: the first makes the main thread's scheduler of two.

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsCallback.h"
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
        using ::testing::IsEmpty;
        using ::testing::SizeIs;

        // How far a told value may lie from one the test computes.
        constexpr double kTolerance = 1e-6;

        // What one call of the improving-solution callback was told.
        struct Told
        {
            // The point.
            std::vector<double> point;
            // The objective, its offset included.
            double objective = 0.0;
            // The nodes explored so far.
            std::int64_t nodes = 0;
            // The dual bound, in the objective's own sense.
            double dual_bound = 0.0;
            // The relative gap.
            double gap = 0.0;
            // The thread the callback was called on.
            std::thread::id thread;
            // Whether HiGHS handed the callback a place for its answer.
            bool has_input = false;
        };

        // Every call of the improving-solution callback of a run, in order.
        struct ToldSolutions
        {
            std::mutex mutex;
            std::vector<Told> calls;
        };

        // Makes `highs` record every improving solution it tells, and nothing else.
        void record_improving_solutions(Highs& highs, ToldSolutions& record)
        {
            ASSERT_EQ(highs.setCallback(
                          [&record](const int callback_type, const std::string& /*message*/,
                                    const HighsCallbackOutput* output, HighsCallbackInput* input, void* /*data*/)
            {
                ASSERT_EQ(callback_type, kCallbackMipImprovingSolution);
                ASSERT_NE(output, nullptr);
                const std::scoped_lock lock(record.mutex);
                record.calls.push_back(Told{
                    .point = output->mip_solution,
                    .objective = output->objective_function_value,
                    .nodes = output->mip_node_count,
                    .dual_bound = output->mip_dual_bound,
                    .gap = output->mip_gap,
                    .thread = std::this_thread::get_id(),
                    .has_input = input != nullptr,
                });
            }),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.startCallback(kCallbackMipImprovingSolution), HighsStatus::kOk);
        }

        // The point `told` as plain data of `model`, its activities summed from the model's own rows.
        testing::PlainPoint plain_point(const testing::PlainModel& model, const Told& told)
        {
            testing::PlainPoint point{
                .values = told.point,
                .activities = {},
                .objective = told.objective,
            };
            for (const testing::PlainRow& row : model.rows)
            {
                point.activities.push_back(testing::row_value(row, told.point));
            }
            return point;
        }

        // A model presolve reduces: maximise `x + 2y + 3z` within `x + y + z <= 4`, `y <= 1.5` as a row of one
        // variable, `z` fixed at 1, `x, y` integer in `[0, 3]` and `z` continuous. Presolve takes the singleton row
        // into the bound of `y`, removes the fixed `z`, and is left with fewer columns than the model has; the
        // optimum is `x = 2, y = 1, z = 1`, of the objective 7.
        testing::PlainModel reduced_by_presolve()
        {
            return testing::PlainModel{
                .maximise = true,
                .offset = 0.0,
                .columns =
                    {
                        {.cost = 1.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 2.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 3.0, .lower = 1.0, .upper = 1.0, .integer = false},
                    },
                .rows =
                    {
                        {
                            .entries =
                                {
                                    {.variable = 0, .coefficient = 1.0},
                                    {.variable = 1, .coefficient = 1.0},
                                    {.variable = 2, .coefficient = 1.0},
                                },
                            .lower = -testing::kNoBound,
                            .upper = 4.0,
                        },
                        {
                            .entries = {{.variable = 1, .coefficient = 1.0}},
                            .lower = -testing::kNoBound,
                            .upper = 1.5,
                        },
                    },
            };
        }

        // A model with a continuous variable that the user scaling of a run scales: maximise `x + 2y` within
        // `x + y <= 3.5`, `x` integer in `[0, 3]` and `y` continuous in `[0, 2]`. `y` takes its bound 2 and leaves
        // `x <= 1.5`, so the optimum is `x = 1, y = 2`, of the objective 5.
        testing::PlainModel mixed_pair()
        {
            return testing::PlainModel{
                .maximise = true,
                .offset = 0.0,
                .columns =
                    {
                        {.cost = 1.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 2.0, .lower = 0.0, .upper = 2.0, .integer = false},
                    },
                .rows =
                    {
                        {
                            .entries = {{.variable = 0, .coefficient = 1.0}, {.variable = 1, .coefficient = 1.0}},
                            .lower = -testing::kNoBound,
                            .upper = 3.5,
                        },
                    },
            };
        }

        // The improving-solution callback is called on the thread that called `run`, never on a worker of its
        // scheduler: HiGHS reports an improving solution from `HighsMipSolverData::addIncumbent`, which runs only
        // outside the tree search's parallel sections, where a worker keeps what it finds for the thread that called
        // `run` to add.
        TEST(HighsIncumbentBehaviourTest, AnImprovingSolutionIsToldOnTheThreadThatCalledRun)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::correlated_knapsack().model));
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            ASSERT_THAT(record.calls, ::testing::Not(IsEmpty()));
            std::set<std::thread::id> threads;
            for (const Told& told : record.calls)
            {
                threads.insert(told.thread);
            }
            EXPECT_EQ(threads, std::set<std::thread::id>{std::this_thread::get_id()});
        }

        // Each told objective is better than the one before it, in the objective's own sense, and the last told point
        // is the point the run ends at.
        TEST(HighsIncumbentBehaviourTest, EachToldSolutionImprovesOnTheLastAndTheLastIsTheRunsSolution)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::correlated_knapsack().model));
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);

            ASSERT_THAT(record.calls, ::testing::Not(IsEmpty()));
            for (std::size_t call = 1; call < record.calls.size(); ++call)
            {
                EXPECT_GT(record.calls[call].objective, record.calls[call - 1].objective);
            }
            EXPECT_EQ(record.calls.back().point, highs.getSolution().col_value);
            EXPECT_EQ(record.calls.back().objective, highs.getInfo().objective_function_value);
        }

        // With presolve on, as by default, a told point is a point of the model as it was given: a value for each of
        // its columns, feasible for its own rows and bounds, and its objective the objective there. HiGHS postsolves
        // each solution of its reduced model before it tells it.
        TEST(HighsIncumbentBehaviourTest, AToldPointIsOfTheModelAsGivenWithPresolveOn)
        {
            const testing::PlainModel model = reduced_by_presolve();
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, model));
            ASSERT_EQ(highs.getOptions().presolve, kHighsChooseString);
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_LT(highs.getPresolvedLp().num_col_, 3);

            ASSERT_THAT(record.calls, ::testing::Not(IsEmpty()));
            for (const Told& told : record.calls)
            {
                ASSERT_THAT(told.point, SizeIs(3));
                EXPECT_TRUE(testing::check_feasible(model, plain_point(model, told), kTolerance));
            }
            EXPECT_THAT(record.calls.back().objective, DoubleNear(7.0, kTolerance));
        }

        // A told solution carries the progress of the tree search then: a count of nodes that does not fall, a dual
        // bound of a maximised model at or above the told objective, and a gap that is not negative.
        TEST(HighsIncumbentBehaviourTest, AToldSolutionCarriesTheProgressOfTheSearch)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::correlated_knapsack().model));
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            ASSERT_THAT(record.calls, ::testing::Not(IsEmpty()));
            std::int64_t nodes = 0;
            for (const Told& told : record.calls)
            {
                EXPECT_GE(told.nodes, nodes);
                nodes = told.nodes;
                EXPECT_GE(told.dual_bound, told.objective - kTolerance);
                EXPECT_GE(told.gap, 0.0);
            }
        }

        // HiGHS hands the improving-solution callback the place of its answer, the same `HighsCallbackInput` an
        // interrupt callback answers through; it asserts that nothing asks to stop there.
        TEST(HighsIncumbentBehaviourTest, TheCallbackIsHandedThePlaceOfAnAnswer)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::knapsack().model));
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            ASSERT_THAT(record.calls, ::testing::Not(IsEmpty()));
            for (const Told& told : record.calls)
            {
                EXPECT_TRUE(told.has_input);
            }
        }

        // A model that presolve solves whole is told its one solution, of the model as given.
        TEST(HighsIncumbentBehaviourTest, AModelPresolveSolvesWholeIsToldItsSolution)
        {
            const testing::PlainModel model{
                .maximise = true,
                .offset = 0.0,
                .columns = {{.cost = 1.0, .lower = 0.0, .upper = 3.5, .integer = true}},
                .rows = {},
            };
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, model));
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);

            ASSERT_THAT(record.calls, SizeIs(1));
            EXPECT_THAT(record.calls.front().point, ::testing::ElementsAre(3.0));
            EXPECT_EQ(record.calls.front().objective, 3.0);
        }

        // A continuous model's run tells no improving solution.
        TEST(HighsIncumbentBehaviourTest, AContinuousRunTellsNoImprovingSolution)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, testing::program(ObjectiveSense::kMinimize).model));
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);

            EXPECT_THAT(record.calls, IsEmpty());
        }

        // Under the user scaling of a run, the callback is told the point and the objective of the scaled model, which
        // `run` scales before the tree search and unscales after it: each continuous value times `2^b` for the bound
        // scale `b`, an integer value as it is, and the objective times `2^(b + c)` for the objective scale `c`
        // (`userScaleLp`, `userScaleSolution`). The run's own solution is unscaled.
        TEST(HighsIncumbentBehaviourTest, UnderUserScalingThePointAndObjectiveToldAreTheScaledModels)
        {
            Highs highs;
            ASSERT_TRUE(testing::pass_plain(highs, mixed_pair()));
            ASSERT_EQ(highs.setOptionValue("user_bound_scale", HighsInt{1}), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("user_objective_scale", HighsInt{2}), HighsStatus::kOk);
            ToldSolutions record;
            record_improving_solutions(highs, record);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);

            const std::vector<double>& solved = highs.getSolution().col_value;
            ASSERT_THAT(solved, SizeIs(2));
            EXPECT_THAT(solved[0], DoubleNear(1.0, kTolerance));
            EXPECT_THAT(solved[1], DoubleNear(2.0, kTolerance));
            EXPECT_THAT(highs.getInfo().objective_function_value, DoubleNear(5.0, kTolerance));
            ASSERT_THAT(record.calls, ::testing::Not(IsEmpty()));
            const Told& last = record.calls.back();
            ASSERT_THAT(last.point, SizeIs(2));
            EXPECT_THAT(last.point[0], DoubleNear(1.0, kTolerance));
            EXPECT_THAT(last.point[1], DoubleNear(4.0, kTolerance));
            EXPECT_THAT(last.objective, DoubleNear(5.0 * 8.0, kTolerance));
        }

    } // namespace
} // namespace hylix
