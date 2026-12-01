// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The incumbent handler: each better point a tree search finds, handed to the model's handler as a view of the point
// by id, with its objective and the progress of the search; on which thread; what a handler keeps and how it stops a
// run; that the point is of the model as given, presolve or the user scaling of a run notwithstanding; and what
// clearing the handlers leaves. Each test runs on a fresh model and on one that added and removed elements first
// (`testing::ModelHistory`), so that every translation between ids and positions is tested where they differ.
//
// Every model is a hand model on two threads, bounded by a time limit of ten seconds and ten thousand nodes. The
// binary's `main` runs each death test in a fresh process.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <stop_token>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/events.h"
#include "hylix/solve/incumbent.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/statistics.h"
#include "hylix/solve/stop_conditions.h"
#include "hylix/testing/certificate.h"
#include "hylix/testing/hand_models.h"
#include "hylix/testing/highs_model.h"
#include "hylix/testing/model_history.h"
#include "hylix/testing/threadsafe_death_tests.h"

namespace hylix
{
    namespace
    {
        using testing::BuiltModel;
        using ::testing::DoubleNear;
        using ::testing::IsEmpty;
        using ::testing::Not;

        // The tests of the incumbent handler, run once per history.
        using ModelIncumbentTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelIncumbentTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        // How far a value read back may lie from one the test computes.
        constexpr double kTolerance = 1e-6;

        // What a handler was told of one incumbent, kept past its call.
        struct Kept
        {
            // The value of each variable of the model, by place.
            std::vector<double> values;
            // The objective.
            double objective = 0.0;
            // The progress of the search.
            MipProgress progress;
            // The thread the handler was called on.
            std::thread::id thread;
        };

        // Makes `built` keep what its handler is told of each incumbent in `kept`.
        void keep_incumbents(BuiltModel& built, std::vector<Kept>& kept)
        {
            built.model.on_incumbent([&built, &kept](const Incumbent& incumbent)
            {
                Kept one{
                    .values = {},
                    .objective = incumbent.objective(),
                    .progress = incumbent.progress(),
                    .thread = std::this_thread::get_id(),
                };
                for (const double value : incumbent.values(built.variables))
                {
                    one.values.push_back(value);
                }
                kept.push_back(std::move(one));
            });
        }

        // The point `kept` as plain data of `model`, its activities summed from the model's own rows.
        testing::PlainPoint plain_point(const testing::PlainModel& model, const Kept& kept)
        {
            testing::PlainPoint point{
                .values = kept.values,
                .activities = {},
                .objective = kept.objective,
            };
            for (const testing::PlainRow& row : model.rows)
            {
                point.activities.push_back(testing::row_value(row, kept.values));
            }
            return point;
        }

        // The solution an outcome holds, which must be an optimum.
        Solution optimum_of(const std::expected<SolveResult, SolveError>& result)
        {
            EXPECT_TRUE(result.has_value());
            EXPECT_TRUE(result.has_value() && is_optimal(result->outcome));
            return std::get<Optimal>(result->outcome).solution;
        }

        // A model presolve reduces: maximise `x + 2y + 3z` within `x + y + z <= 4` and `y <= 1.5` as a row of one
        // variable, `x, y` integer in `[0, 3]` and `z` continuous fixed at 1. Its optimum is `x = 2, y = 1, z = 1`, of
        // the objective 7.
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

        // Maximise `x + 2y + 3` within `x + y <= 3.5`, `x` integer in `[0, 3]` and `y` continuous in `[0, 2]`: its
        // optimum is `x = 1, y = 2`, of the objective 8.
        testing::PlainModel mixed_pair()
        {
            return testing::PlainModel{
                .maximise = true,
                .offset = 3.0,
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

        TEST_P(ModelIncumbentTest, TheHandlerSeesObjectivesThatOnlyImproveAndTheLastIsTheOptimum)
        {
            const testing::PlainModel plain = testing::correlated_knapsack().model;
            BuiltModel built = testing::build(plain, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            const std::expected<SolveResult, SolveError> result = built.model.solve();
            const Solution solution = optimum_of(result);

            ASSERT_THAT(kept, Not(IsEmpty()));
            for (std::size_t call = 1; call < kept.size(); ++call)
            {
                EXPECT_GT(kept[call].objective, kept[call - 1].objective);
            }
            for (const Kept& one : kept)
            {
                EXPECT_TRUE(testing::check_feasible(plain, plain_point(plain, one), kTolerance));
            }
            EXPECT_EQ(kept.back().values, testing::read_point(solution, built).values);
            EXPECT_EQ(kept.back().objective, solution.objective());
        }

        TEST_P(ModelIncumbentTest, TheHandlerRunsOnTheThreadThatCalledSolve)
        {
            BuiltModel built = testing::build(testing::correlated_knapsack().model, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            ASSERT_TRUE(built.model.solve().has_value());

            ASSERT_THAT(kept, Not(IsEmpty()));
            for (const Kept& one : kept)
            {
                EXPECT_EQ(one.thread, std::this_thread::get_id());
            }
        }

        TEST_P(ModelIncumbentTest, AnIncumbentIsAPointOfTheModelAsGivenWithPresolveOn)
        {
            const testing::PlainModel plain = reduced_by_presolve();
            BuiltModel built = testing::build(plain, GetParam());
            ASSERT_EQ(built.model.get(RunSettings::kPresolve), OnOffChoose::kChoose);
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            const Solution solution = optimum_of(built.model.solve());

            ASSERT_THAT(kept, Not(IsEmpty()));
            for (const Kept& one : kept)
            {
                EXPECT_TRUE(testing::check_feasible(plain, plain_point(plain, one), kTolerance));
            }
            EXPECT_THAT(kept.back().values,
                        ::testing::ElementsAre(DoubleNear(2.0, kTolerance), DoubleNear(1.0, kTolerance),
                                               DoubleNear(1.0, kTolerance)));
            EXPECT_THAT(solution.objective(), DoubleNear(7.0, kTolerance));
        }

        // A model presolve solves whole: maximise `x + 2y` with `x, y` integer in `[0, 3]` and no row, at `x = y = 3`.
        // The search explores no node, and reports so; the incumbent handler is still told the point.
        TEST_P(ModelIncumbentTest, AModelPresolveSolvesWholeReportsNoNodeAndTellsItsPoint)
        {
            const testing::PlainModel plain{
                .maximise = true,
                .offset = 0.0,
                .columns =
                    {
                        {.cost = 1.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 2.0, .lower = 0.0, .upper = 3.0, .integer = true},
                    },
                .rows = {},
            };
            BuiltModel built = testing::build(plain, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            const std::expected<SolveResult, SolveError> result = built.model.solve();

            ASSERT_TRUE(result.has_value());
            EXPECT_THAT(optimum_of(result).objective(), DoubleNear(9.0, kTolerance));
            const std::optional<MipStatistics> mip = result->statistics.mip;
            if (!mip.has_value())
            {
                FAIL() << "`mip` should be present";
            }
            EXPECT_EQ(mip->progress.nodes, 0);
            ASSERT_THAT(kept, Not(IsEmpty()));
            EXPECT_THAT(kept.back().values,
                        ::testing::ElementsAre(DoubleNear(3.0, kTolerance), DoubleNear(3.0, kTolerance)));
            EXPECT_EQ(kept.back().progress.nodes, 0);
        }

        TEST_P(ModelIncumbentTest, TheProgressOfTheSearchIsToldWithEachIncumbent)
        {
            BuiltModel built = testing::build(testing::correlated_knapsack().model, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            ASSERT_TRUE(built.model.solve().has_value());

            ASSERT_THAT(kept, Not(IsEmpty()));
            std::int64_t nodes = 0;
            for (const Kept& one : kept)
            {
                EXPECT_GE(one.progress.nodes, nodes);
                nodes = one.progress.nodes;
                EXPECT_GE(one.progress.dual_bound, one.objective - kTolerance);
                EXPECT_GE(one.progress.gap, 0.0);
            }
        }

        TEST_P(ModelIncumbentTest, AnIncumbentEvaluatesAnExpressionAndIsKeptAsAnAssignment)
        {
            BuiltModel built = testing::build(mixed_pair(), GetParam());
            const Variable x = built.variables[0];
            const Variable y = built.variables[1];
            std::optional<Assignment> last;
            std::vector<double> sums;
            built.model.on_incumbent([&](const Incumbent& incumbent)
            {
                sums.push_back(incumbent.value(x + 2 * y + 3));
                EXPECT_EQ(incumbent.value(x + 2 * y + 3), incumbent.objective());
                last = incumbent.to_assignment();
                EXPECT_EQ((*last)[x], incumbent[x]);
                EXPECT_EQ((*last)[y], incumbent[y]);
            });

            const Solution solution = optimum_of(built.model.solve());

            if (!last.has_value())
            {
                FAIL() << "`last` should be present";
            }
            EXPECT_EQ(last->size(), variables_before() + 2);
            EXPECT_EQ((*last)[x], solution[x]);
            EXPECT_EQ((*last)[y], solution[y]);
            for (std::size_t removed = 0; removed < variables_before(); ++removed)
            {
                EXPECT_EQ((*last)[Variable(VariableId{removed})], 0.0);
            }
            ASSERT_THAT(sums, Not(IsEmpty()));
            EXPECT_THAT(sums.back(), DoubleNear(8.0, kTolerance));
        }

        TEST_P(ModelIncumbentTest, UnderTheUserScalingOfARunTheIncumbentIsOfTheModelAsGiven)
        {
            BuiltModel built = testing::build(mixed_pair(), GetParam());
            built.model.set(RunSettings::kBoundScaleExponent, 1);
            built.model.set(RunSettings::kObjectiveScaleExponent, 2);
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            const Solution solution = optimum_of(built.model.solve());

            ASSERT_THAT(kept, Not(IsEmpty()));
            EXPECT_THAT(kept.back().values,
                        ::testing::ElementsAre(DoubleNear(1.0, kTolerance), DoubleNear(2.0, kTolerance)));
            EXPECT_THAT(kept.back().objective, DoubleNear(8.0, kTolerance));
            EXPECT_THAT(kept.back().progress.dual_bound, ::testing::Ge(8.0 - kTolerance));
            EXPECT_THAT(kept.back().progress.dual_bound, ::testing::Le(8.0 + 4.0));
            EXPECT_THAT(solution.objective(), DoubleNear(8.0, kTolerance));
        }

        // Maximise `x0 + 10 x1 + 3 x2 + 10 x3 + 2 x4` within `x0 + x1 + x2 + x3 + x4 <= 3.5`, the first four
        // integer in `[0, 3]` and `x4` continuous in `[0, 2]`. Once `x1` and `x3` are removed, its optimum is
        // `x0 = 0, x2 = 3, x4 = 0.5`, of the objective 10.
        testing::PlainModel five_with_two_to_remove()
        {
            testing::PlainModel model{
                .maximise = true,
                .offset = 0.0,
                .columns =
                    {
                        {.cost = 1.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 10.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 3.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 10.0, .lower = 0.0, .upper = 3.0, .integer = true},
                        {.cost = 2.0, .lower = 0.0, .upper = 2.0, .integer = false},
                    },
                .rows = {},
            };
            testing::PlainRow row{
                .entries = {},
                .lower = -testing::kNoBound,
                .upper = 3.5,
            };
            for (std::size_t column = 0; column < model.columns.size(); ++column)
            {
                row.entries.push_back({.variable = column, .coefficient = 1.0});
            }
            model.rows.push_back(std::move(row));
            return model;
        }

        TEST_P(ModelIncumbentTest, AnIncumbentOfAModelWithUnevenGapsIsReadById)
        {
            BuiltModel built = testing::build(five_with_two_to_remove(), GetParam());
            const Variable first = built.variables[0];
            const Variable middle = built.variables[2];
            const Variable last = built.variables[4];
            built.model.remove({built.variables[1], built.variables[3]});
            std::vector<std::vector<double>> kept;
            std::optional<Assignment> assignment;
            built.model.on_incumbent([&](const Incumbent& incumbent)
            {
                kept.push_back({incumbent[first], incumbent[middle], incumbent[last]});
                assignment = incumbent.to_assignment();
            });

            const Solution solution = optimum_of(built.model.solve());

            ASSERT_THAT(kept, Not(IsEmpty()));
            EXPECT_THAT(kept.back(),
                        ::testing::ElementsAre(DoubleNear(0.0, kTolerance), DoubleNear(3.0, kTolerance),
                                               DoubleNear(0.5, kTolerance)));
            EXPECT_EQ(kept.back(), (std::vector<double>{solution[first], solution[middle], solution[last]}));
            if (!assignment.has_value())
            {
                FAIL() << "`assignment` should be present";
            }
            EXPECT_EQ((*assignment)[built.variables[1]], 0.0);
            EXPECT_EQ((*assignment)[built.variables[3]], 0.0);
            EXPECT_EQ((*assignment)[middle], solution[middle]);
            EXPECT_EQ((*assignment)[last], solution[last]);
        }

        TEST_P(ModelIncumbentTest, AModelMovedAfterItsHandlerWasSetTellsItsIncumbents)
        {
            const testing::PlainModel plain = testing::correlated_knapsack().model;
            BuiltModel built = testing::build(plain, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            Model moved = std::move(built.model);
            const Solution solution = optimum_of(moved.solve());

            ASSERT_THAT(kept, Not(IsEmpty()));
            for (const Kept& one : kept)
            {
                EXPECT_TRUE(testing::check_feasible(plain, plain_point(plain, one), kTolerance));
            }
            EXPECT_EQ(kept.back().values, testing::read_point(solution, built).values);
        }

        TEST_P(ModelIncumbentTest, ADeadlineAndAPolledFunctionServeOneRunWithTheHandler)
        {
            const testing::PlainModel plain = testing::correlated_knapsack().model;
            BuiltModel built = testing::build(plain, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);
            int polls = 0;
            const auto poll = [&polls](const Progress& /*progress*/)
            {
                ++polls;
                return Poll::kContinue;
            };

            const Solution solution = optimum_of(built.model.solve(StopConditions{
                .token = {},
                .deadline = Deadline::in(Seconds{60.0}),
                .poll = poll,
            }));

            EXPECT_GT(polls, 0);
            ASSERT_THAT(kept, Not(IsEmpty()));
            EXPECT_EQ(kept.back().values, testing::read_point(solution, built).values);
            EXPECT_EQ(kept.back().objective, solution.objective());
        }

        TEST_P(ModelIncumbentTest, AHandlerStopsTheRunThroughAStopSource)
        {
            BuiltModel built = testing::build(testing::correlated_knapsack().model, GetParam());
            std::stop_source stop;
            int calls = 0;
            built.model.on_incumbent([&stop, &calls](const Incumbent& /*incumbent*/)
            {
                ++calls;
                stop.request_stop();
            });

            const std::expected<SolveResult, SolveError> result = built.model.solve(stop.get_token());

            ASSERT_TRUE(result.has_value());
            EXPECT_GE(calls, 1);
            const Stopped* const stopped = std::get_if<Stopped>(&result->outcome);
            ASSERT_NE(stopped, nullptr);
            EXPECT_EQ(stopped->reason, StopReason::kStopToken);
            EXPECT_TRUE(stopped->incumbent.has_value());
        }

        TEST_P(ModelIncumbentTest, AContinuousModelTellsNoIncumbent)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_THAT(kept, IsEmpty());
        }

        TEST_P(ModelIncumbentTest, TheIncumbentAndTheLogHandlersServeOneRunTogether)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            built.model.set(LogSettings::kOutput, true);
            built.model.set(LogSettings::kToConsole, false);
            int lines = 0;
            built.model.on_log([&lines](const LogLine& /*line*/)
            {
                ++lines;
            });
            std::vector<Kept> kept;
            keep_incumbents(built, kept);

            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_GT(lines, 0);
            EXPECT_THAT(kept, Not(IsEmpty()));
        }

        TEST_P(ModelIncumbentTest, AClearedOrEmptyHandlerSeesNothingAndLeavesNoCallback)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            std::vector<Kept> kept;
            keep_incumbents(built, kept);
            EXPECT_TRUE(testing::has_highs_callback(built.model));

            built.model.clear_handlers();
            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_THAT(kept, IsEmpty());
            EXPECT_FALSE(testing::has_highs_callback(built.model));

            keep_incumbents(built, kept);
            built.model.on_incumbent(IncumbentHandler{});
            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_THAT(kept, IsEmpty());
            EXPECT_FALSE(testing::has_highs_callback(built.model));
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of the incumbent handler, run once per history.
        using ModelIncumbentDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelIncumbentDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelIncumbentDeathTest, AMemberCalledFromTheHandlerEndsTheProgram)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            built.model.on_incumbent([&built](const Incumbent& /*incumbent*/)
            {
                static_cast<void>(built.model.variable_count());
            });

            EXPECT_DEATH({ [[maybe_unused]] const auto result = built.model.solve(); },
                         "called a member of a `Model` from one of its handlers");
        }

        TEST_P(ModelIncumbentDeathTest, ReplacingTheHandlerFromAHandlerEndsTheProgram)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            built.model.on_incumbent([&built](const Incumbent& /*incumbent*/)
            {
                built.model.on_incumbent(IncumbentHandler{});
            });

            EXPECT_DEATH({ [[maybe_unused]] const auto result = built.model.solve(); },
                         "called a member of a `Model` from one of its handlers");
        }

        TEST_P(ModelIncumbentDeathTest, AReadOfARemovedVariableEndsTheProgram)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            const Variable removed = built.model.add_binary();
            built.model.remove(removed);
            built.model.on_incumbent([removed](const Incumbent& incumbent)
            {
                static_cast<void>(incumbent[removed]);
            });

            EXPECT_DEATH({ [[maybe_unused]] const auto result = built.model.solve(); },
                         absl::StrCat("called `Incumbent::operator\\[\\]` with ", removed, ", which was removed"));
        }

        TEST_P(ModelIncumbentDeathTest, ATruthOfARemovedBinaryEndsTheProgram)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            const BinaryVariable removed = built.model.add_binary();
            built.model.remove(removed);
            built.model.on_incumbent([removed](const Incumbent& incumbent)
            {
                static_cast<void>(incumbent.is_true(!removed));
            });

            EXPECT_DEATH({ [[maybe_unused]] const auto result = built.model.solve(); },
                         absl::StrCat("called `Incumbent::is_true` with ", removed.id(), ", which was removed"));
        }

        TEST_P(ModelIncumbentDeathTest, AnExpressionOfARemovedVariableEndsTheProgram)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            const Variable removed = built.model.add_binary();
            built.model.remove(removed);
            const Variable kept = built.variables[0];
            built.model.on_incumbent([removed, kept](const Incumbent& incumbent)
            {
                static_cast<void>(incumbent.value(kept + removed));
            });

            EXPECT_DEATH(
                { [[maybe_unused]] const auto result = built.model.solve(); },
                absl::StrCat("called `Incumbent::value` with an expression of ", removed.id(), ", which was removed"));
        }

        TEST_P(ModelIncumbentDeathTest, SettingAHandlerOnAModelMovedFromDies)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            const Model taken = std::move(built.model);

            // NOLINTNEXTLINE(bugprone-use-after-move): a model moved from is what is tested.
            EXPECT_DEATH(built.model.on_incumbent(IncumbentHandler{}),
                         "called a member of a `Model` that was moved from");
        }

#endif

    } // namespace
} // namespace hylix

int main(int argc, char** argv)
{
    return hylix::testing::run_with_threadsafe_death_tests(argc, argv);
}
