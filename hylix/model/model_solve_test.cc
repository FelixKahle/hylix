// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Solving: each hand model built through the library, solved, read back and held to its certificate and to its
// answer worked by hand; each way a run ends mapped to its outcome; each condition that stops a run; and the log.
//
// Each test runs on a fresh model and on one that added and removed elements first, where ids and positions differ
// (`testing::ModelHistory`).
//
// Every model of these tests runs on two threads and is bounded by a time limit of ten seconds and, for a tree
// search, ten thousand nodes, far above what any needs.

#include <array>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <limits>
#include <optional>
#include <sstream>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/events.h"
#include "hylix/solve/incumbent.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/method.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/settings/barrier.h"
#include "hylix/solve/settings/first_order.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/mip.h"
#include "hylix/solve/settings/model_limits.h"
#include "hylix/solve/settings/presolve.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/settings/simplex.h"
#include "hylix/solve/settings/tolerances.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/statistics.h"
#include "hylix/solve/stop_conditions.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/bounded_wait.h"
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
        using ::testing::ElementsAre;
        using testing::HandModel;
        using testing::ModelHistory;
        using testing::PlainDuals;
        using testing::PlainPoint;

        // How far an answer read back may lie from the one worked by hand, and a certificate from holding.
        constexpr double kTolerance = 1e-7;

        // The outcome of solving `model`, which must not be refused.
        Outcome outcome_of(Model& model)
        {
            std::expected<SolveResult, SolveError> result = model.solve();
            EXPECT_TRUE(result.has_value());
            return result.has_value() ? result->outcome : Outcome(Infeasible{});
        }

        // The optimum of `outcome`; absent where it is none.
        std::optional<Optimal> optimum_of(const Outcome& outcome)
        {
            const Optimal* const optimal = std::get_if<Optimal>(&outcome);
            if (optimal == nullptr)
            {
                return std::nullopt;
            }
            return *optimal;
        }

        // The stop of `outcome`, which must be one.
        Stopped stop_of(const Outcome& outcome)
        {
            const Stopped* const stopped = std::get_if<Stopped>(&outcome);
            EXPECT_NE(stopped, nullptr) << "the outcome should be a stop";
            return stopped == nullptr ? Stopped{.reason = StopReason::kUnknown, .incumbent = std::nullopt} : *stopped;
        }

        // The answer of a hand model built on a model that lived through `history`, solved: optimal, of its worked
        // point, objective and duals, and optimal by certificate.
        void expect_worked_optimum(const HandModel& hand, const ModelHistory history)
        {
            BuiltModel built = testing::build(hand.model, history);

            const Outcome outcome = outcome_of(built.model);

            const std::optional<Optimal> optimal = optimum_of(outcome);
            if (!optimal.has_value())
            {
                FAIL() << "`optimal` should be present";
            }
            const PlainPoint point = testing::read_point(optimal->solution, built);
            EXPECT_NEAR(point.objective, hand.objective.value_or(0.0), kTolerance);
            for (std::size_t place = 0; place < hand.values.size(); ++place)
            {
                EXPECT_NEAR(point.values.at(place), hand.values[place], kTolerance) << "variable " << place;
            }
            if (!hand.duals.has_value())
            {
                EXPECT_TRUE(testing::check_feasible(hand.model, point, kTolerance));
                return;
            }
            if (!optimal->duals.has_value())
            {
                FAIL() << "`optimal->duals` should be present";
            }
            const PlainDuals duals = testing::read_duals(*optimal->duals, built);
            EXPECT_TRUE(testing::check_optimal(hand.model, point, duals, kTolerance));
            for (std::size_t place = 0; place < duals.row_duals.size(); ++place)
            {
                EXPECT_NEAR(duals.row_duals[place], hand.duals->row_duals.at(place), kTolerance) << "row " << place;
            }
            for (std::size_t place = 0; place < duals.reduced_costs.size(); ++place)
            {
                EXPECT_NEAR(duals.reduced_costs[place], hand.duals->reduced_costs.at(place), kTolerance)
                    << "variable " << place;
            }
        }

        // The suites of solving, run once per history.
        using ModelSolveTest = testing::HistoryTest;
        using ModelSettingsSolveTest = testing::HistoryTest;
        using ModelStopTest = testing::HistoryTest;
        using ModelLogTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelSolveTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);
        INSTANTIATE_TEST_SUITE_P(Histories, ModelSettingsSolveTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);
        INSTANTIATE_TEST_SUITE_P(Histories, ModelStopTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);
        INSTANTIATE_TEST_SUITE_P(Histories, ModelLogTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelSolveTest, AMinimisedProgramIsOptimalAtItsWorkedPointWithItsWorkedDuals)
        {
            expect_worked_optimum(testing::program(ObjectiveSense::kMinimize), GetParam());
        }

        TEST_P(ModelSolveTest, AMaximisedProgramIsOptimalAtItsWorkedPointWithItsWorkedDuals)
        {
            expect_worked_optimum(testing::program(ObjectiveSense::kMaximize), GetParam());
        }

        TEST_P(ModelSolveTest, AKnapsackIsOptimalAtItsWorkedPointWhichEnumerationConfirms)
        {
            const HandModel hand = testing::knapsack();

            expect_worked_optimum(hand, GetParam());
            EXPECT_EQ(testing::best_by_enumeration(hand.model, kTolerance), hand.objective);
        }

        TEST_P(ModelSolveTest, AMixedIntegerOptimumHasNoDuals)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());

            const Outcome outcome = outcome_of(built.model);

            const std::optional<Optimal> optimal = optimum_of(outcome);
            if (!optimal.has_value())
            {
                FAIL() << "`optimal` should be present";
            }
            EXPECT_FALSE(optimal->duals.has_value());
        }

        TEST_P(ModelSolveTest, AnOptimalOutcomeHandsItsOptimumAndItsDuals)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());

            const Outcome outcome = outcome_of(built.model);

            const std::optional<Optimal> optimal = optimal_of(outcome);
            const std::optional<Solution> best = best_solution(outcome);
            if (!optimal.has_value() || !best.has_value())
            {
                FAIL() << "`optimal` and `best` should be present";
            }
            EXPECT_TRUE(optimal->duals.has_value());
            EXPECT_EQ(optimal->solution.objective(), best->objective());
        }

        // Maximise `b - c` over two binaries: at `b = 1`, `c = 0`. Each is read as a truth, negated or not, from the
        // solution and from each incumbent the handler is told.
        TEST_P(ModelSolveTest, ABinaryIsReadAsATruth)
        {
            Model model = new_model();
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, std::chrono::seconds{10});
            model.set(MipSettings::kNodeLimit, 10000);
            const BinaryVariable b = model.add_binary();
            const BinaryVariable c = model.add_binary();
            model.set_objective(ObjectiveSense::kMaximize, b - c);
            std::vector<std::array<bool, 4>> told;
            model.on_incumbent([&told, b, c](const Incumbent& incumbent)
            {
                told.push_back(
                    {incumbent.is_true(b), incumbent.is_true(c), incumbent.is_true(!b), incumbent.is_true(!c)});
            });

            const Outcome outcome = outcome_of(model);

            const std::optional<Optimal> optimal = optimal_of(outcome);
            if (!optimal.has_value())
            {
                FAIL() << "`optimal` should be present";
            }
            EXPECT_TRUE(optimal->solution.is_true(b));
            EXPECT_FALSE(optimal->solution.is_true(c));
            EXPECT_FALSE(optimal->solution.is_true(!b));
            EXPECT_TRUE(optimal->solution.is_true(!c));
            EXPECT_EQ(optimal->solution[b], 1.0);
            ASSERT_FALSE(told.empty());
            EXPECT_EQ(told.back(), (std::array<bool, 4>{true, false, false, true}));
        }

        TEST_P(ModelSolveTest, AnOptimalOutcomePrintsAsOptimalThroughEachWay)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());

            const Outcome outcome = outcome_of(built.model);
            std::ostringstream stream;
            stream << outcome;

            EXPECT_EQ(absl::StrCat(outcome), "optimal");
            EXPECT_EQ(std::format("{}", outcome), "optimal");
            EXPECT_EQ(stream.str(), "optimal");
            const std::optional<Optimal> optimal = optimum_of(outcome);
            if (!optimal.has_value())
            {
                FAIL() << "`optimal` should be present";
            }
            EXPECT_EQ(absl::StrCat(*optimal), "optimal");
        }

        TEST_P(ModelSolveTest, AnInfeasibleProgramIsInfeasible)
        {
            BuiltModel built = testing::build(testing::infeasible_program().model, GetParam());

            EXPECT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));
        }

        TEST_P(ModelSolveTest, AnUnboundedProgramIsUnbounded)
        {
            BuiltModel built = testing::build(testing::unbounded_program().model, GetParam());

            EXPECT_TRUE(std::holds_alternative<Unbounded>(outcome_of(built.model)));
        }

        // A model with no variable is answered by the library: optimal, at the objective's constant, where every row
        // admits 0.
        TEST_P(ModelSolveTest, AModelWithNoVariableWhoseRowsAdmitZeroIsOptimalAtItsConstant)
        {
            const HandModel hand = testing::empty_feasible();
            BuiltModel built = testing::build(hand.model, GetParam());

            const Outcome outcome = outcome_of(built.model);

            const std::optional<Optimal> optimal = optimum_of(outcome);
            if (!optimal.has_value())
            {
                FAIL() << "`optimal` should be present";
            }
            EXPECT_EQ(optimal->solution.objective(), 4.0);
            EXPECT_EQ(optimal->solution.activity(built.constraints[0]), 0.0);
            EXPECT_EQ(optimal->solution.activity(built.constraints[1]), 0.0);
            EXPECT_EQ(optimal->solution.slack(built.constraints[0]), 1.0);
            EXPECT_EQ(optimal->solution.slack(built.constraints[1]), 0.0);
            EXPECT_FALSE(optimal->duals.has_value());
            EXPECT_TRUE(testing::check_feasible(hand.model, testing::read_point(optimal->solution, built), kTolerance));
        }

        TEST_P(ModelSolveTest, AModelWithNoVariableWithARowThatDoesNotAdmitZeroIsInfeasible)
        {
            BuiltModel built = testing::build(testing::empty_infeasible().model, GetParam());

            EXPECT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));
        }

        // Whether a model of no variable and the one row `lower <= 0 <= upper`, built on a model that lived through
        // `history`, is answered optimal, with the model's primal feasibility tolerance at `tolerance`.
        bool admits_zero(const double lower, const double upper, const double tolerance, const ModelHistory history)
        {
            Model model = testing::model_after(history);
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            model.set(ToleranceSettings::kPrimalFeasibility, tolerance);
            model.add_constraint(between(lower, LinExpr(), upper));
            const std::expected<SolveResult, SolveError> result = model.solve();
            EXPECT_TRUE(result.has_value());
            return result.has_value() && is_optimal(result->outcome);
        }

        // A row of no variable admits 0 where 0 lies within its bounds widened by the primal feasibility tolerance,
        // 1e-7 unless changed, strictly, as HiGHS judges bounds that cross by less than it.
        TEST_P(ModelSolveTest, ARowOfNoVariableAdmitsZeroWithinTheFeasibilityTolerance)
        {
            EXPECT_TRUE(admits_zero(1e-8, 1.0, 1e-7, GetParam()));
            EXPECT_FALSE(admits_zero(1e-7, 1.0, 1e-7, GetParam()));
            EXPECT_FALSE(admits_zero(2e-7, 1.0, 1e-7, GetParam()));
            EXPECT_TRUE(admits_zero(-1.0, -1e-8, 1e-7, GetParam()));
            EXPECT_FALSE(admits_zero(-1.0, -1e-7, 1e-7, GetParam()));
            EXPECT_FALSE(admits_zero(-1.0, -2e-7, 1e-7, GetParam()));
        }

        TEST_P(ModelSolveTest, ARowOfNoVariableIsJudgedByTheToleranceTheModelHolds)
        {
            EXPECT_FALSE(admits_zero(5e-7, 1.0, 1e-7, GetParam()));
            EXPECT_TRUE(admits_zero(5e-7, 1.0, 1e-6, GetParam()));
            EXPECT_TRUE(admits_zero(-1.0, -5e-7, 1e-6, GetParam()));
        }

        TEST_P(ModelSolveTest, AnEmptyModelIsOptimalAtZero)
        {
            Model model = new_model();
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));

            const Outcome outcome = outcome_of(model);

            const std::optional<Optimal> optimal = optimum_of(outcome);
            if (!optimal.has_value())
            {
                FAIL() << "`optimal` should be present";
            }
            EXPECT_EQ(optimal->solution.objective(), 0.0);
        }

        // The reads of a solution: a variable, an expression with its constant, a range, an activity and a slack.
        TEST_P(ModelSolveTest, ASolutionReadsValuesExpressionsActivitiesAndSlacks)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            const Variable x = built.variables[0];
            const Variable y = built.variables[1];
            const ConstraintId loose = built.model.add_constraint(x + y <= 100);
            const ConstraintId switched_off = built.model.add_constraint(x - 3 * y <= 7);
            built.model.set_bounds(switched_off, Bounds::free());

            const Outcome outcome = outcome_of(built.model);

            const std::optional<Optimal> optimal = optimum_of(outcome);
            if (!optimal.has_value())
            {
                FAIL() << "`optimal` should be present";
            }
            const Solution& solution = optimal->solution;
            EXPECT_NEAR(solution[x], 3.0, kTolerance);
            EXPECT_NEAR(solution.value(2 * x + y + 0.5), 7.5, kTolerance);
            EXPECT_THAT(solution.values(built.variables),
                        ElementsAre(DoubleNear(3.0, kTolerance), DoubleNear(1.0, kTolerance),
                                    DoubleNear(0.0, kTolerance), DoubleNear(2.0, kTolerance)));
            EXPECT_NEAR(solution.activity(built.constraints[0]), 4.0, kTolerance);
            EXPECT_NEAR(solution.slack(built.constraints[0]), 0.0, kTolerance);
            EXPECT_NEAR(solution.slack(loose), 96.0, kTolerance);
            EXPECT_EQ(solution.slack(switched_off), std::numeric_limits<double>::infinity());
            EXPECT_NEAR(solution.objective(), 17.0, kTolerance);
        }

        TEST_P(ModelSolveTest, AnOutcomeWithAPointHasItAsItsBestSolution)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());

            const Outcome outcome = outcome_of(built.model);

            EXPECT_TRUE(is_optimal(outcome));
            const std::optional<Solution> best = best_solution(outcome);
            if (!best.has_value())
            {
                FAIL() << "`best` should be present";
            }
            EXPECT_NEAR(best->objective(), 17.0, kTolerance);
        }

        TEST_P(ModelSolveTest, TheStatisticsOfAProgramCountItsSimplexIterations)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);

            const std::expected<SolveResult, SolveError> result = built.model.solve();

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            EXPECT_GT(result->statistics.simplex_iterations, 0);
            EXPECT_EQ(result->statistics.barrier_iterations, 0);
            EXPECT_EQ(result->statistics.first_order_iterations, 0);
            EXPECT_GE(result->statistics.run_time, Seconds{0.0});
            // A margin of seconds for a run of microseconds.
            EXPECT_LT(result->statistics.run_time, Seconds{10.0});
            EXPECT_EQ(result->statistics.mip, std::nullopt);
        }

        TEST_P(ModelSolveTest, TheStatisticsOfATreeSearchReportItsNodesBoundAndGap)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());

            const std::expected<SolveResult, SolveError> result = built.model.solve();

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            if (!result->statistics.mip.has_value())
            {
                FAIL() << "`result->statistics.mip` should be present";
            }
            EXPECT_GE(result->statistics.mip->progress.nodes, 1);
            EXPECT_NEAR(result->statistics.mip->progress.dual_bound, 27.0, kTolerance);
            EXPECT_EQ(result->statistics.mip->progress.gap, 0.0);
        }

        // The run time and the time limit are of each run: the second of two runs of one model is held to its own
        // time, not to the sum of both.
        // The time limit is of each run: a first run whose polled function sleeps longer than the second run's limit
        // leaves HiGHS's own clock past that limit, and the second run, its clock zeroed, has its whole second. The
        // second second is a margin: the model solves in microseconds.
        TEST_P(ModelSolveTest, TheTimeLimitIsOfEachRun)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kUseWarmStart, false);
            int calls = 0;
            auto sleep_once = [&calls](const Progress& /*progress*/)
            {
                if (calls++ == 0)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
                }
                return Poll::kContinue;
            };
            const std::expected<SolveResult, SolveError> first = built.model.solve(sleep_once);
            if (!first.has_value())
            {
                FAIL() << "`first` should be present";
            }
            ASSERT_TRUE(is_optimal(first->outcome));
            EXPECT_GE(first->statistics.run_time, Seconds{1.1});
            built.model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{1.0}));

            const std::expected<SolveResult, SolveError> second = built.model.solve();

            if (!second.has_value())
            {
                FAIL() << "`second` should be present";
            }
            EXPECT_TRUE(is_optimal(second->outcome));
            EXPECT_GT(second->statistics.simplex_iterations, 0);
        }

        TEST_P(ModelSolveTest, ATimeLimitOfZeroStopsARunWithNoIncumbent)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{0.0}));

            const Stopped stopped = stop_of(outcome_of(built.model));

            EXPECT_EQ(stopped.reason, StopReason::kTimeLimit);
            EXPECT_FALSE(stopped.incumbent.has_value());
        }

        TEST_P(ModelSolveTest, ANodeLimitOfZeroStopsATreeSearchWithNoIncumbent)
        {
            BuiltModel built = testing::build(testing::subset_sum().model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(MipSettings::kNodeLimit, Limit<std::int32_t>::at(0));

            const Stopped stopped = stop_of(outcome_of(built.model));

            EXPECT_EQ(stopped.reason, StopReason::kSearchLimit);
            EXPECT_FALSE(stopped.incumbent.has_value());
        }

        TEST_P(ModelSettingsSolveTest, AnIterationLimitOfZeroStopsTheSimplexMethod)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(SimplexSettings::kIterationLimit, Limit<std::int32_t>::at(0));

            const Stopped stopped = stop_of(outcome_of(built.model));

            EXPECT_EQ(stopped.reason, StopReason::kIterationLimit);
        }

        TEST_P(ModelSettingsSolveTest, AnIterationLimitOfZeroStopsTheBarrierMethod)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kMethod, Method::kBarrier);
            built.model.set(BarrierSettings::kIterationLimit, Limit<std::int32_t>::at(0));

            const Stopped stopped = stop_of(outcome_of(built.model));

            EXPECT_EQ(stopped.reason, StopReason::kIterationLimit);
        }

        TEST_P(ModelSettingsSolveTest, AnIterationLimitOfZeroStopsTheFirstOrderMethod)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kMethod, Method::kFirstOrder);
            built.model.set(FirstOrderSettings::kIterationLimit, Limit<std::int32_t>::at(0));

            const Stopped stopped = stop_of(outcome_of(built.model));

            EXPECT_EQ(stopped.reason, StopReason::kIterationLimit);
        }

        TEST_P(ModelSettingsSolveTest, ALeafLimitOfZeroStopsATreeSearch)
        {
            BuiltModel built = testing::build(testing::subset_sum().model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(MipSettings::kLeafLimit, Limit<std::int32_t>::at(0));

            const Stopped stopped = stop_of(outcome_of(built.model));

            EXPECT_EQ(stopped.reason, StopReason::kSearchLimit);
        }

        // Any packing of the knapsack but the empty one is worth more than 1, and the search does not close its gap
        // at the root.
        TEST_P(ModelSettingsSolveTest, AnObjectiveTargetReachedStopsATreeSearchWithItsIncumbent)
        {
            BuiltModel built = testing::build(testing::correlated_knapsack().model, GetParam());
            built.model.set(RunSettings::kObjectiveTarget, Limit<double>::at(1.0));

            const Stopped stopped = stop_of(outcome_of(built.model));

            EXPECT_EQ(stopped.reason, StopReason::kObjectiveTarget);
            if (!stopped.incumbent.has_value())
            {
                FAIL() << "`stopped.incumbent` should be present";
            }
            EXPECT_GT(stopped.incumbent->objective(), 1.0);
        }

        // Minimise x + 2y within x + y = 3 and 0 <= x, y <= 10: presolve substitutes the equation of two variables
        // and solves the model whole, so the simplex method makes no iteration. Its initial sweep, which runs
        // whatever the limit, does nothing to the model, and with no reduction allowed presolve stops after it and
        // the simplex method makes some.
        TEST_P(ModelSettingsSolveTest, AReductionLimitOfZeroLeavesTheModelToTheSimplexMethod)
        {
            for (const Limit<std::int32_t> limit : {Limit<std::int32_t>::none(), Limit<std::int32_t>::at(0)})
            {
                Model model = new_model();
                model.set(LogSettings::kOutput, false);
                model.set(RunSettings::kThreads, ThreadCount::of(2));
                model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
                model.set(PresolveSettings::kReductionLimit, limit);
                const Variable x = model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 10.0)});
                const Variable y = model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 10.0)});
                model.add_constraint(x + y == 3);
                model.minimize(x + 2 * y);

                const std::expected<SolveResult, SolveError> result = model.solve();

                if (!result.has_value())
                {
                    FAIL() << "`result` should be present";
                }
                EXPECT_TRUE(is_optimal(result->outcome)) << limit;
                EXPECT_EQ(result->statistics.simplex_iterations > 0, !limit.is_none()) << limit;
            }
        }

        // Maximise x within x <= 2e15: an upper bound HiGHS takes as one under its default infinite bound, 1e20, and
        // as none under an infinite bound of 1e15.
        TEST_P(ModelSettingsSolveTest, ABoundAtTheInfiniteBoundIsNoBound)
        {
            for (const double infinite_bound : {1e20, 1e15})
            {
                Model model = new_model();
                model.set(LogSettings::kOutput, false);
                model.set(RunSettings::kThreads, ThreadCount::of(2));
                model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
                model.set(ModelLimitSettings::kInfiniteBound, infinite_bound);
                const Variable x = model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 2e15)});
                model.maximize(x);

                const Outcome outcome = outcome_of(model);

                EXPECT_EQ(is_optimal(outcome), infinite_bound == 1e20) << infinite_bound;
                EXPECT_EQ(std::holds_alternative<Unbounded>(outcome), infinite_bound == 1e15) << infinite_bound;
            }
        }

        TEST_P(ModelSolveTest, AResolveAfterAddingARowStartsFromTheBasisTheRunLeft)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            const std::expected<SolveResult, SolveError> cold = built.model.solve();
            if (!cold.has_value())
            {
                FAIL() << "`cold` should be present";
            }
            built.model.add_constraint(built.variables[0] + built.variables[2] <= 50);

            const std::expected<SolveResult, SolveError> warm = built.model.solve();

            if (!warm.has_value())
            {
                FAIL() << "`warm` should be present";
            }
            EXPECT_TRUE(is_optimal(warm->outcome));
            EXPECT_LT(warm->statistics.simplex_iterations, cold->statistics.simplex_iterations);
        }

        // A polled function that counts its calls and answers as told.
        struct CountingPoll
        {
            Poll answer = Poll::kContinue;
            int calls = 0;
            std::vector<Progress> seen;

            Poll operator()(const Progress& progress)
            {
                ++calls;
                seen.push_back(progress);
                return answer;
            }
        };

        // HiGHS holds no callback of the model before a solve with no condition and no log handler, and none after
        // it. Inside such a run no code of the test runs, as nothing is registered that could run it, so a callback
        // registered and removed within the run is out of the test's sight; the backend registers one only where a
        // condition can hold, which `ACallbackIsRegisteredForTheRunAloneWhereAConditionIsGiven` sees from inside.
        TEST_P(ModelStopTest, SolveRegistersNoCallback)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            EXPECT_FALSE(testing::has_highs_callback(built.model));

            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_FALSE(testing::has_highs_callback(built.model));
        }

        // The callback a condition needs is registered for the run, as the polled function sees from inside it, and
        // removed after it. The test library reads HiGHS's callback past the model's members, which a handler may not
        // call.
        TEST_P(ModelStopTest, ACallbackIsRegisteredForTheRunAloneWhereAConditionIsGiven)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            bool seen_inside = false;
            auto look_inside = [&seen_inside, &built](const Progress& /*progress*/)
            {
                seen_inside = testing::has_highs_callback(built.model);
                return Poll::kContinue;
            };

            ASSERT_TRUE(built.model.solve(look_inside).has_value());

            EXPECT_TRUE(seen_inside);
            EXPECT_FALSE(testing::has_highs_callback(built.model));
        }

        TEST_P(ModelStopTest, ATokenAlreadyStoppedEndsTheSolveBeforeARunAndCallsNoFunction)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            std::stop_source source;
            source.request_stop();
            CountingPoll poll;

            const std::expected<SolveResult, SolveError> result = built.model.solve(StopConditions{
                .token = source.get_token(),
                .deadline = std::nullopt,
                .poll = std::ref(poll),
            });

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            const Stopped stopped = stop_of(result->outcome);
            EXPECT_EQ(stopped.reason, StopReason::kStopToken);
            EXPECT_FALSE(stopped.incumbent.has_value());
            EXPECT_EQ(result->statistics, SolveStatistics{});
            EXPECT_EQ(poll.calls, 0);
        }

        TEST_P(ModelStopTest, ATokenAloneAlreadyStoppedEndsTheSolve)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            std::stop_source source;
            source.request_stop();

            const Stopped stopped = stop_of(built.model.solve(source.get_token())->outcome);

            EXPECT_EQ(stopped.reason, StopReason::kStopToken);
        }

        TEST_P(ModelStopTest, ADeadlineAlreadyPassedEndsTheSolveBeforeTheFunctionIsCalled)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            CountingPoll poll;

            const std::expected<SolveResult, SolveError> result = built.model.solve(StopConditions{
                .token = {},
                .deadline = Deadline::at(std::chrono::steady_clock::now()),
                .poll = std::ref(poll),
            });

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            EXPECT_EQ(stop_of(result->outcome).reason, StopReason::kDeadline);
            EXPECT_EQ(poll.calls, 0);
        }

        TEST_P(ModelStopTest, AStopTokenIsCheckedBeforeADeadline)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            std::stop_source source;
            source.request_stop();

            const std::expected<SolveResult, SolveError> result = built.model.solve(StopConditions{
                .token = source.get_token(),
                .deadline = Deadline::at(std::chrono::steady_clock::now()),
            });

            EXPECT_EQ(stop_of(result->outcome).reason, StopReason::kStopToken);
        }

        TEST_P(ModelStopTest, AFunctionThatAnswersStopEndsTheRunAtItsFirstCall)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            CountingPoll poll{
                .answer = Poll::kStop,
                .calls = 0,
                .seen = {},
            };

            const Stopped stopped = stop_of(built.model.solve(poll)->outcome);

            EXPECT_EQ(stopped.reason, StopReason::kPollFunction);
            EXPECT_EQ(poll.calls, 1);
        }

        TEST_P(ModelStopTest, AFunctionThatAnswersContinueLetsTheRunEndAndSeesTheSimplexMethod)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            CountingPoll poll;

            const std::expected<SolveResult, SolveError> result = built.model.solve(poll);

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            EXPECT_TRUE(is_optimal(result->outcome));
            ASSERT_GT(poll.calls, 0);
            for (const Progress& progress : poll.seen)
            {
                EXPECT_EQ(progress.phase, Phase::kSimplex);
                EXPECT_TRUE(progress.simplex_iterations.has_value());
                EXPECT_EQ(progress.barrier_iterations, std::nullopt);
                EXPECT_EQ(progress.quadratic_iterations, std::nullopt);
                EXPECT_EQ(progress.objective, std::nullopt);
                EXPECT_EQ(progress.lp_iterations, std::nullopt);
                EXPECT_FALSE(progress.mip.has_value());
                EXPECT_GE(progress.elapsed, Seconds{0.0});
            }
        }

        TEST_P(ModelStopTest, TheBarrierMethodIsSeenWithItsIterationsWhereItKnowsThem)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kMethod, Method::kBarrier);
            CountingPoll poll;

            ASSERT_TRUE(built.model.solve(poll).has_value());

            int barrier_calls = 0;
            int counted_calls = 0;
            for (const Progress& progress : poll.seen)
            {
                if (progress.phase != Phase::kBarrier)
                {
                    continue;
                }
                ++barrier_calls;
                counted_calls += progress.barrier_iterations.has_value() ? 1 : 0;
                EXPECT_EQ(progress.simplex_iterations, std::nullopt);
                EXPECT_FALSE(progress.mip.has_value());
            }
            EXPECT_GT(barrier_calls, 0);
            EXPECT_GT(counted_calls, 0);
        }

        // Whether every objective and dual bound the tree search told `poll` lies on its side of `optimum`, the
        // optimum of a maximised model: an incumbent at or below it, a dual bound at or above it.
        ::testing::AssertionResult told_around(const CountingPoll& poll, const double optimum)
        {
            int told = 0;
            for (const Progress& progress : poll.seen)
            {
                if (progress.objective.has_value() && *progress.objective > optimum + kTolerance)
                {
                    return ::testing::AssertionFailure()
                        << "an incumbent of " << *progress.objective << " was told, above the optimum " << optimum;
                }
                if (progress.mip.has_value() && progress.mip->dual_bound < optimum - kTolerance)
                {
                    return ::testing::AssertionFailure()
                        << "a dual bound of " << progress.mip->dual_bound << " was told, below the optimum " << optimum;
                }
                told += progress.objective.has_value() ? 1 : 0;
            }
            if (told == 0)
            {
                return ::testing::AssertionFailure() << "no objective was told";
            }
            return ::testing::AssertionSuccess();
        }

        TEST_P(ModelStopTest, UnderTheUserScalingOfARunTheTreeSearchIsToldOfTheModelAsGiven)
        {
            BuiltModel plain = testing::build(testing::correlated_knapsack().model, GetParam());
            BuiltModel scaled = testing::build(testing::correlated_knapsack().model, GetParam());
            scaled.model.set(RunSettings::kBoundScaleExponent, 1);
            scaled.model.set(RunSettings::kObjectiveScaleExponent, 2);
            CountingPoll plain_poll;
            CountingPoll scaled_poll;

            const std::expected<SolveResult, SolveError> plain_result = plain.model.solve(plain_poll);
            const std::expected<SolveResult, SolveError> scaled_result = scaled.model.solve(scaled_poll);

            ASSERT_TRUE(plain_result.has_value() && scaled_result.has_value());
            const std::optional<Solution> plain_solution = best_solution(plain_result->outcome);
            const std::optional<Solution> scaled_solution = best_solution(scaled_result->outcome);
            if (!plain_solution.has_value() || !scaled_solution.has_value())
            {
                FAIL() << "both solves should find the optimum";
            }
            EXPECT_EQ(scaled_solution->objective(), plain_solution->objective());
            EXPECT_TRUE(told_around(plain_poll, plain_solution->objective()));
            EXPECT_TRUE(told_around(scaled_poll, plain_solution->objective()));
        }

        TEST_P(ModelStopTest, TheTreeSearchIsSeenWithItsProgress)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            CountingPoll poll;

            ASSERT_TRUE(built.model.solve(poll).has_value());

            int tree_calls = 0;
            for (const Progress& progress : poll.seen)
            {
                if (progress.phase != Phase::kTreeSearch)
                {
                    continue;
                }
                ++tree_calls;
                if (!progress.mip.has_value())
                {
                    FAIL() << "`progress.mip` should be present";
                }
                EXPECT_GE(progress.mip->nodes, 0);
                EXPECT_TRUE(progress.lp_iterations.has_value());
                EXPECT_EQ(progress.simplex_iterations, std::nullopt);
                if (progress.objective.has_value())
                {
                    EXPECT_LE(*progress.objective, 27.0 + kTolerance);
                }
            }
            EXPECT_GT(tree_calls, 0);
        }

        // The first-order method never asks whether to go on: a function given to its solve is never called.
        TEST_P(ModelStopTest, TheFirstOrderMethodNeverAsks)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kMethod, Method::kFirstOrder);
            CountingPoll poll{
                .answer = Poll::kStop,
                .calls = 0,
                .seen = {},
            };

            const std::expected<SolveResult, SolveError> result = built.model.solve(poll);

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            EXPECT_TRUE(is_optimal(result->outcome));
            EXPECT_EQ(poll.calls, 0);
        }

        // A tree search stopped by a function once it holds a feasible point ends with that point as its incumbent.
        TEST_P(ModelStopTest, ATreeSearchStoppedWithAFeasiblePointHasItAsItsIncumbent)
        {
            const HandModel hand = testing::correlated_knapsack();
            BuiltModel built = testing::build(hand.model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            int calls = 0;
            auto stop_at_a_point = [&calls](const Progress& progress)
            {
                ++calls;
                return progress.objective.has_value() ? Poll::kStop : Poll::kContinue;
            };

            const Stopped stopped = stop_of(built.model.solve(stop_at_a_point)->outcome);

            EXPECT_EQ(stopped.reason, StopReason::kPollFunction);
            if (!stopped.incumbent.has_value())
            {
                FAIL() << "`stopped.incumbent` should be present";
            }
            EXPECT_TRUE(
                testing::check_feasible(hand.model, testing::read_point(*stopped.incumbent, built), kTolerance));
            EXPECT_GT(calls, 0);
        }

        // All three conditions together, none holding until the function's own rule: the function is the reason.
        TEST_P(ModelStopTest, TheFunctionIsTheReasonWhereTheTokenAndTheDeadlineDoNotHold)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            const std::stop_source source;
            CountingPoll poll{
                .answer = Poll::kStop,
                .calls = 0,
                .seen = {},
            };

            const std::expected<SolveResult, SolveError> result = built.model.solve(StopConditions{
                .token = source.get_token(),
                .deadline = Deadline::in(Seconds{60.0}),
                .poll = std::ref(poll),
            });

            EXPECT_EQ(stop_of(result->outcome).reason, StopReason::kPollFunction);
            EXPECT_EQ(poll.calls, 1);
        }

        // The conditions own their polled function: conditions made in one statement, with a function made in it that
        // holds data of its own, are used in the next, and the function they call is alive (AddressSanitizer reads
        // every call of a build with assertions).
        TEST_P(ModelStopTest, ConditionsMadeInOneStatementAndUsedInTheNextCallALiveFunction)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kUseWarmStart, false);
            const StopConditions conditions{
                .poll =
                    [answers = std::vector<Poll>{Poll::kStop}](const Progress& /*progress*/)
            {
                return answers.front();
            },
            };

            const std::expected<SolveResult, SolveError> result = built.model.solve(conditions);

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            EXPECT_EQ(stop_of(result->outcome).reason, StopReason::kPollFunction);
        }

        // A run is stopped from a second thread: the function holds the run at its first call until the other
        // thread has asked the token to stop, and the run ends at the next question. Every wait is bounded: the
        // other thread waits at most two seconds to be asked and is released once the solve returns, whatever it
        // returned; the function waits at most two seconds for the stop.
        TEST_P(ModelStopTest, ARunIsStoppedFromASecondThread)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kUseWarmStart, false);
            std::stop_source source;
            std::atomic<bool> asked = false;
            std::atomic<bool> solved = false;
            std::atomic<bool> stop_asked = false;
            std::jthread stopper([&source, &asked, &solved, &stop_asked]
            {
                const bool was_asked = testing::wait_until([&asked, &solved]
                {
                    return asked.load() || solved.load();
                }, std::chrono::milliseconds(2000));
                if (was_asked && asked.load())
                {
                    source.request_stop();
                    stop_asked = true;
                }
            });
            int calls = 0;
            const auto hold_once = [&](const Progress& /*progress*/)
            {
                if (calls++ == 0)
                {
                    asked = true;
                    static_cast<void>(testing::wait_until([&stop_asked]
                    {
                        return stop_asked.load();
                    }, std::chrono::milliseconds(2000)));
                }
                return Poll::kContinue;
            };

            const std::expected<SolveResult, SolveError> result = built.model.solve(StopConditions{
                .token = source.get_token(),
                .deadline = std::nullopt,
                .poll = hold_once,
            });
            solved = true;
            stopper.join();

            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            EXPECT_EQ(stop_of(result->outcome).reason, StopReason::kStopToken);
            EXPECT_EQ(calls, 1);
            // A margin of seconds for a run of microseconds and a wait of at most two seconds.
            EXPECT_LT(result->statistics.run_time, Seconds{5.0});
        }

        // The lines HiGHS logs while its log is on, as a handler receives them.
        struct LogRecord
        {
            std::vector<std::string> lines;
            std::vector<LogLevel> levels;
        };

        // Makes `model` log to `record` alone.
        void log_into(Model& model, LogRecord& record)
        {
            model.set(LogSettings::kOutput, true);
            model.set(LogSettings::kToConsole, false);
            model.on_log([&record](const LogLine& line)
            {
                record.lines.emplace_back(line.text);
                record.levels.push_back(line.level);
            });
        }

        TEST_P(ModelLogTest, TheLogHandlerSeesTheLinesOfARun)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            LogRecord record;
            log_into(built.model, record);

            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_FALSE(record.lines.empty());
            EXPECT_THAT(record.levels, ::testing::Contains(LogLevel::kInfo));
            EXPECT_TRUE(testing::has_highs_callback(built.model));
        }

        TEST_P(ModelLogTest, TheLogHandlerSeesNothingWhereTheLogIsOff)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            LogRecord record;
            log_into(built.model, record);
            built.model.set(LogSettings::kOutput, false);

            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_TRUE(record.lines.empty());
        }

        TEST_P(ModelLogTest, AClearedHandlerSeesNothingAndLeavesNoCallback)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            LogRecord record;
            log_into(built.model, record);

            built.model.clear_handlers();
            ASSERT_TRUE(built.model.solve().has_value());

            EXPECT_TRUE(record.lines.empty());
            EXPECT_FALSE(testing::has_highs_callback(built.model));
        }

        TEST_P(ModelLogTest, TheLogHandlerAndAPolledFunctionServeOneRunTogether)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            LogRecord record;
            log_into(built.model, record);
            CountingPoll poll;

            ASSERT_TRUE(built.model.solve(poll).has_value());

            EXPECT_FALSE(record.lines.empty());
            EXPECT_GT(poll.calls, 0);
            EXPECT_TRUE(testing::has_highs_callback(built.model));
        }

        // The size of the file at `path`, 0 where there is none.
        std::uintmax_t size_of(const std::filesystem::path& path)
        {
            std::error_code error;
            const std::uintmax_t size = std::filesystem::file_size(path, error);
            return error ? 0 : size;
        }

        // The log file through the library: a model with a log file, solved as a program and as a tree search, and
        // ended, under AddressSanitizer: the file is written and closed, and nothing is freed twice.
        TEST_P(ModelLogTest, ALogFileIsWrittenThroughSolvesAndClosedWithTheModel)
        {
            const std::filesystem::path path =
                std::filesystem::path(::testing::TempDir()) / file_name("hylix_model_log");
            std::filesystem::remove(path);
            {
                BuiltModel program = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
                program.model.set(LogSettings::kOutput, true);
                program.model.set(LogSettings::kToConsole, false);
                program.model.set(LogSettings::kFile, path);
                ASSERT_TRUE(program.model.solve().has_value());
                BuiltModel knapsack = testing::build(testing::knapsack().model, GetParam());
                knapsack.model.set(LogSettings::kOutput, true);
                knapsack.model.set(LogSettings::kToConsole, false);
                knapsack.model.set(LogSettings::kFile, path);
                ASSERT_TRUE(knapsack.model.solve().has_value());
            }

            EXPECT_GT(size_of(path), 0);
            std::filesystem::remove(path);
        }

        // After `reset_settings` the log file a model had is closed: nothing more reaches it.
        TEST_P(ModelLogTest, AResetClosesTheLogFile)
        {
            const std::filesystem::path path =
                std::filesystem::path(::testing::TempDir()) / file_name("hylix_model_reset");
            std::filesystem::remove(path);
            {
                BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
                built.model.set(LogSettings::kOutput, true);
                built.model.set(LogSettings::kToConsole, false);
                built.model.set(LogSettings::kFile, path);
                ASSERT_TRUE(built.model.solve().has_value());
                const std::uintmax_t before = size_of(path);

                built.model.reset_settings();
                built.model.set(LogSettings::kToConsole, false);
                built.model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
                ASSERT_TRUE(built.model.solve().has_value());

                EXPECT_GT(before, 0);
                EXPECT_EQ(size_of(path), before);
            }
            std::filesystem::remove(path);
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of solving, run once per history.
        using ModelSolveDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelSolveDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);
        TEST_P(ModelSolveDeathTest, ASolveOfAModelMovedFromEndsTheProgram)
        {
            Model model = new_model();
            const Model taken = std::move(model);

            // NOLINTNEXTLINE(bugprone-use-after-move): solving a moved-from model is what is tested.
            EXPECT_DEATH({ [[maybe_unused]] const auto result = model.solve(); },
                         "called a member of a `Model` that was moved from");
        }

        // Every read of a solution that takes an id checks it first, in its own name.
        TEST_P(ModelSolveDeathTest, AReadOfASolutionNamesItselfWhereAnIdIsNotTheModels)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            const Outcome outcome = outcome_of(built.model);
            const std::optional<Optimal> optimal = optimum_of(outcome);
            if (!optimal.has_value() || !optimal->duals.has_value())
            {
                FAIL() << "the program should be optimal, with duals";
            }
            const Solution solution = optimal->solution;
            const DualSolution duals = *optimal->duals;
            const Variable foreign(variable_id(7));
            const ConstraintId alien = constraint_id(2);

            EXPECT_DEATH(static_cast<void>(solution[foreign]),
                         absl::StrCat("called `Solution::operator\\[\\]` with ", variable_id(7),
                                      ", which was never given; ", variables_before() + 4, " have been"));
            EXPECT_DEATH(static_cast<void>(solution.is_true(BinaryVariable(variable_id(7)))),
                         absl::StrCat("called `Solution::is_true` with ", variable_id(7), ", which was never given"));
            EXPECT_DEATH(static_cast<void>(solution.activity(alien)),
                         absl::StrCat("called `Solution::activity` with ", constraint_id(2),
                                      ", which was never given; ", constraints_before() + 2, " have been"));
            EXPECT_DEATH(static_cast<void>(solution.slack(alien)),
                         absl::StrCat("called `Solution::slack` with ", constraint_id(2), ", which was never given"));
            EXPECT_DEATH(static_cast<void>(duals[alien]),
                         absl::StrCat("called `DualSolution::operator\\[\\]` with ", constraint_id(2),
                                      ", which was never given"));
            EXPECT_DEATH(
                static_cast<void>(duals.reduced_cost(foreign)),
                absl::StrCat("called `DualSolution::reduced_cost` with ", variable_id(7), ", which was never given"));
            EXPECT_DEATH(static_cast<void>(solution.value(2 * foreign + 1)),
                         absl::StrCat("called `Solution::value` with an expression of ", variable_id(7),
                                      ", which was never given"));
        }

        TEST_P(ModelSolveDeathTest, ASolveInsideAHandlerEndsTheProgram)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            Model other = new_model();
            other.set(RunSettings::kThreads, ThreadCount::of(2));
            other.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            auto solve_inside = [&other](const Progress& /*progress*/)
            {
                [[maybe_unused]] const auto result = other.solve();
                return Poll::kContinue;
            };

            EXPECT_DEATH({ [[maybe_unused]] const auto result = built.model.solve(solve_inside); },
                         "called `Model::solve` on a thread running a handler of a solve");
        }

        // The message a member of a model called from one of its handlers ends the program with.
        constexpr const char* kFromAHandler = "called a member of a `Model` from one of its handlers";

        // A polled function that captures the model it polls a run of and calls `call` on it.
        template<typename Call>
            requires(std::invocable<Call&, Model&>)
        void call_from_the_polled_function(Call call, const ModelHistory history)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, history);
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            auto inside = [&built, &call](const Progress& /*progress*/)
            {
                call(built.model);
                return Poll::kContinue;
            };
            [[maybe_unused]] const auto result = built.model.solve(inside);
        }

        // A log handler that captures the model it logs a run of and calls `call` on it.
        template<typename Call>
            requires(std::invocable<Call&, Model&>)
        void call_from_the_log_handler(Call call, const ModelHistory history)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, history);
            built.model.set(LogSettings::kOutput, true);
            built.model.set(LogSettings::kToConsole, false);
            built.model.on_log([&built, &call](const LogLine& /*line*/)
            {
                call(built.model);
            });
            [[maybe_unused]] const auto result = built.model.solve();
        }

        void add_a_variable(Model& model)
        {
            model.add_variable();
        }

        void read_the_count(const Model& model)
        {
            static_cast<void>(model.variable_count());
        }

        void set_the_seed(Model& model)
        {
            model.set(RunSettings::kRandomSeed, 7);
        }

        void solve_again(Model& model)
        {
            [[maybe_unused]] const auto result = model.solve();
        }

        void replace_the_handler(Model& model)
        {
            model.on_log(LogHandler{});
        }

        void clear_the_handlers(Model& model)
        {
            model.clear_handlers();
        }

        TEST_P(ModelSolveDeathTest, AnEditFromAPolledFunctionOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_polled_function(add_a_variable, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, AReadFromAPolledFunctionOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_polled_function(read_the_count, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, ASettingFromAPolledFunctionOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_polled_function(set_the_seed, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, ASolveFromAPolledFunctionOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_polled_function(solve_again, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, AnEditFromALogHandlerOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_log_handler(add_a_variable, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, AReadFromALogHandlerOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_log_handler(read_the_count, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, ASettingFromALogHandlerOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_log_handler(set_the_seed, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, ASolveFromALogHandlerOfTheModelEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_log_handler(solve_again, GetParam()), kFromAHandler);
        }

        TEST_P(ModelSolveDeathTest, ReplacingOrClearingTheHandlersFromAHandlerEndsTheProgram)
        {
            EXPECT_DEATH(call_from_the_log_handler(replace_the_handler, GetParam()), kFromAHandler);
            EXPECT_DEATH(call_from_the_polled_function(clear_the_handlers, GetParam()), kFromAHandler);
        }
#endif

    } // namespace
} // namespace hylix

int main(int argc, char** argv)
{
    return hylix::testing::run_with_threadsafe_death_tests(argc, argv);
}
