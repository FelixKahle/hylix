// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Warm starts: a full or a partial point set as the start of the next solve, what HiGHS makes of it for a
// mixed-integer and a continuous model, and what ends it; the assessment of a point by the model's own tolerances,
// and its agreement with what a start makes of the point; the basis a solve leaves, taken, changed and set again; and
// what a model refuses or dies of. Each test runs on a fresh model and on one that added and removed elements first
// (`testing::ModelHistory`), so that every translation between ids and positions is tested where they differ.
//
// Every model is a hand model on two threads, bounded by a time limit of ten seconds and ten thousand nodes; a start
// handed to a mixed-integer one makes HiGHS search a model of twelve binaries to complete it.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <string>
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
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/point_assessment.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/mip.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/settings/tolerances.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/statistics.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/hand_models.h"
#include "hylix/testing/model_history.h"
#include "hylix/testing/threadsafe_death_tests.h"

namespace hylix
{
    namespace
    {
        using testing::BuiltModel;

        // The tests of warm starts, run once per history.
        using ModelStartTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelStartTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        // The items of the subset sum that meet its equation: 11 + 29 + 37 + 41 = 118.
        constexpr std::array<std::size_t, 4> kChosen = {3, 8, 10, 11};

        // What a solve ended on, which must not be refused.
        SolveResult result_of(Model& model)
        {
            std::expected<SolveResult, SolveError> result = model.solve();
            EXPECT_TRUE(result.has_value());
            return result.has_value() ? *std::move(result) : SolveResult{.outcome = Infeasible{}, .statistics = {}};
        }

        // The values of `variables` at `solution`.
        std::vector<double> values_at(const Solution& solution, const std::vector<Variable>& variables)
        {
            std::vector<double> values;
            for (const double value : solution.values(variables))
            {
                values.push_back(value);
            }
            return values;
        }

        // The point of the subset sum that takes the items of `kChosen`, by place.
        std::vector<double> chosen_point()
        {
            std::vector<double> point(12, 0.0);
            for (const std::size_t item : kChosen)
            {
                point.at(item) = 1.0;
            }
            return point;
        }

        // The subset sum, built on a model that lived through `history`, whose tree search stops before its root
        // looks for a point.
        BuiltModel subset_sum_without_nodes(const testing::ModelHistory history)
        {
            BuiltModel built = testing::build(testing::subset_sum().model, history);
            built.model.set(MipSettings::kNodeLimit, Limit<std::int32_t>::at(0));
            return built;
        }

        // The minimised program of the hand models, built on a model that lived through `history`.
        BuiltModel program(const testing::ModelHistory history)
        {
            return testing::build(testing::program(ObjectiveSense::kMinimize).model, history);
        }

        TEST_P(ModelStartTest, ASolutionKeptAsAnAssignmentHoldsTheValueOfEveryVariableById)
        {
            BuiltModel built = program(GetParam());
            const SolveResult result = result_of(built.model);
            const std::optional<Solution> solution = best_solution(result.outcome);
            if (!solution.has_value())
            {
                FAIL() << "`solution` should be present";
            }

            const Assignment kept = solution->to_assignment();

            EXPECT_EQ(kept.size(), variables_before() + 4);
            for (const Variable variable : built.variables)
            {
                EXPECT_EQ(kept[variable], (*solution)[variable]);
            }
            for (std::size_t removed = 0; removed < variables_before(); ++removed)
            {
                EXPECT_EQ(kept[Variable(VariableId{removed})], 0.0);
            }
            EXPECT_EQ(kept.value(2 * built.variables[0] + built.variables[1]), 7.0);
        }

        TEST_P(ModelStartTest, AModelMakesAnAssignmentOfEveryIdItGaveTheRemovedOnesAmongThem)
        {
            BuiltModel built = program(GetParam());

            const Assignment assignment = built.model.make_assignment(2.0);

            EXPECT_EQ(assignment.size(), variables_before() + 4);
            EXPECT_EQ(assignment[built.variables[3]], 2.0);
        }

        TEST_P(ModelStartTest, AFeasibleFullStartIsTheIncumbentOfATreeSearchBeforeANode)
        {
            BuiltModel built = subset_sum_without_nodes(GetParam());
            Assignment start = built.model.make_assignment(0.0);
            for (const std::size_t item : kChosen)
            {
                start[built.variables[item]] = 1.0;
            }

            built.model.set_start(start);
            const SolveResult result = result_of(built.model);

            const std::optional<Solution> found = best_solution(result.outcome);
            if (!found.has_value())
            {
                FAIL() << "`found` should be present";
            }
            EXPECT_EQ(values_at(*found, built.variables), chosen_point());
            const std::optional<MipStatistics> mip = result.statistics.mip;
            if (!mip.has_value())
            {
                FAIL() << "`mip` should be present";
            }
            EXPECT_EQ(mip->progress.nodes, 0);
        }

        TEST_P(ModelStartTest, WithoutAStartTheSameSearchEndsWithNoPoint)
        {
            BuiltModel built = subset_sum_without_nodes(GetParam());

            const SolveResult result = result_of(built.model);

            EXPECT_EQ(best_solution(result.outcome), std::nullopt);
        }

        TEST_P(ModelStartTest, APartialStartIsCompletedBeforeTheSearch)
        {
            BuiltModel built = subset_sum_without_nodes(GetParam());
            PartialAssignment start;
            for (const std::size_t item : kChosen)
            {
                start.set(built.variables[item], 1.0);
            }

            built.model.set_start(start);
            const SolveResult result = result_of(built.model);

            const std::optional<Solution> found = best_solution(result.outcome);
            if (!found.has_value())
            {
                FAIL() << "`found` should be present";
            }
            EXPECT_EQ(values_at(*found, built.variables), chosen_point());
        }

        TEST_P(ModelStartTest, AStartThatIsNotFeasibleAndCannotBeCompletedIsNotTaken)
        {
            BuiltModel full = subset_sum_without_nodes(GetParam());
            BuiltModel partial = subset_sum_without_nodes(GetParam());
            PartialAssignment too_heavy;
            const std::array<std::size_t, 4> heaviest = {8, 9, 10, 11};
            for (const std::size_t item : heaviest)
            {
                too_heavy.set(partial.variables.at(item), 1.0);
            }

            full.model.set_start(full.model.make_assignment(0.0));
            partial.model.set_start(too_heavy);

            EXPECT_EQ(best_solution(result_of(full.model).outcome), std::nullopt);
            EXPECT_EQ(best_solution(result_of(partial.model).outcome), std::nullopt);
        }

        // `MipSettings::kStartNodeLimit` bounds the search that completes a start: at 0 it stops before its root
        // looks for a point, and the start is not taken; under its default the start is completed.
        TEST_P(ModelStartTest, TheStartNodeLimitBoundsTheSearchThatCompletesAStart)
        {
            BuiltModel bounded = subset_sum_without_nodes(GetParam());
            bounded.model.set(MipSettings::kStartNodeLimit, Limit<std::int32_t>::at(0));
            BuiltModel unbounded = subset_sum_without_nodes(GetParam());
            PartialAssignment bounded_start;
            bounded_start.set(bounded.variables[11], 1.0);
            PartialAssignment unbounded_start;
            unbounded_start.set(unbounded.variables[11], 1.0);

            bounded.model.set_start(bounded_start);
            unbounded.model.set_start(unbounded_start);

            EXPECT_EQ(best_solution(result_of(bounded.model).outcome), std::nullopt);
            const std::optional<Solution> completed = best_solution(result_of(unbounded.model).outcome);
            if (!completed.has_value())
            {
                FAIL() << "`completed` should be present";
            }
            EXPECT_EQ((*completed)[unbounded.variables[11]], 1.0);
        }

        // The point of the subset sum that takes the items of `kChosen`, as an assignment of `built`.
        Assignment chosen_assignment(const BuiltModel& built)
        {
            Assignment point = built.model.make_assignment(0.0);
            for (const std::size_t item : kChosen)
            {
                point[built.variables[item]] = 1.0;
            }
            return point;
        }

        // The worked optimum of the program, x = 3, y = 1, z = 0, w = 2, as an assignment of `built`, its removed
        // variables at 50, which no assessment reads.
        Assignment program_optimum(const BuiltModel& built)
        {
            Assignment point = built.model.make_assignment(50.0);
            const std::array<double, 4> values = {3.0, 1.0, 0.0, 2.0};
            point.set(built.variables, values);
            return point;
        }

        TEST_P(ModelStartTest, AnAssessmentFindsAPointWithinTheBoundsAndRowsFeasible)
        {
            BuiltModel built = program(GetParam());

            EXPECT_EQ(built.model.assess(program_optimum(built)), PointAssessment::kFeasible);
        }

        TEST_P(ModelStartTest, AnAssessmentFindsAPointOutsideARowOrABoundInfeasible)
        {
            BuiltModel built = program(GetParam());
            Assignment outside_row = program_optimum(built);
            outside_row[built.variables[1]] = 0.5;
            Assignment outside_bound = program_optimum(built);
            outside_bound[built.variables[3]] = 3.0;

            EXPECT_EQ(built.model.assess(outside_row), PointAssessment::kInfeasible);
            EXPECT_EQ(built.model.assess(outside_bound), PointAssessment::kInfeasible);
        }

        // A continuous model is judged by its primal feasibility tolerance, 1e-7 unless changed.
        TEST_P(ModelStartTest, AnAssessmentOfAContinuousModelIsByItsPrimalFeasibilityTolerance)
        {
            BuiltModel built = program(GetParam());
            Assignment within = program_optimum(built);
            within[built.variables[2]] = -5e-8;
            Assignment beyond = program_optimum(built);
            beyond[built.variables[2]] = -2e-7;

            EXPECT_EQ(built.model.assess(within), PointAssessment::kFeasible);
            EXPECT_EQ(built.model.assess(beyond), PointAssessment::kInfeasible);
            built.model.set(ToleranceSettings::kPrimalFeasibility, 1e-6);
            EXPECT_EQ(built.model.assess(beyond), PointAssessment::kFeasible);
        }

        // A mixed-integer model is judged by the tolerance of the tree search, 1e-6 unless changed, for its bounds,
        // rows and integrality alike.
        TEST_P(ModelStartTest, AnAssessmentOfAMixedIntegerModelIsByItsMipFeasibilityTolerance)
        {
            BuiltModel built = subset_sum_without_nodes(GetParam());
            // 1e-7 of an item of weight 3 breaks the equation by 3e-7, within the tolerance of the tree search and
            // beyond the primal one.
            Assignment within = chosen_assignment(built);
            within[built.variables[0]] = 1e-7;
            Assignment fractional = chosen_assignment(built);
            fractional[built.variables[0]] = 2e-6;
            Assignment heavy = chosen_assignment(built);
            heavy[built.variables[0]] = 1.0;

            EXPECT_EQ(built.model.assess(within), PointAssessment::kFeasible);
            EXPECT_EQ(built.model.assess(fractional), PointAssessment::kFractional);
            EXPECT_EQ(built.model.assess(heavy), PointAssessment::kInfeasible);
        }

        // Under `RunSettings::kSolveRelaxation` a mixed-integer model is judged as a run with that setting solves it,
        // as continuous: its kinds are not asked, and the primal tolerance is used, 1e-7 against the 1e-6 of the tree
        // search.
        TEST_P(ModelStartTest, AnAssessmentUnderTheRelaxationAsksNoKindAndTakesThePrimalTolerance)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            Assignment half = built.model.make_assignment(0.0);
            const std::array<double, 6> half_values = {1.0, 1.0, 0.5, 0.0, 0.0, 0.0};
            half.set(built.variables, half_values);
            Assignment beyond_primal = built.model.make_assignment(0.0);
            const std::array<double, 6> beyond_values = {1.0, 0.0, 0.0, 0.0, 0.0, 1.0 + 5e-7};
            beyond_primal.set(built.variables, beyond_values);
            ASSERT_EQ(built.model.assess(half), PointAssessment::kFractional);
            ASSERT_EQ(built.model.assess(beyond_primal), PointAssessment::kFeasible);

            built.model.set(RunSettings::kSolveRelaxation, true);

            EXPECT_EQ(built.model.assess(half), PointAssessment::kFeasible);
            EXPECT_EQ(built.model.assess(beyond_primal), PointAssessment::kInfeasible);
        }

        // HiGHS judges a full start of a mixed-integer model by the same assessment: a point found feasible is the
        // incumbent before a node; an integral point found infeasible, which completing cannot mend, is not taken.
        TEST_P(ModelStartTest, AnAssessmentAgreesWithWhatAStartMakesOfThePoint)
        {
            BuiltModel taken = subset_sum_without_nodes(GetParam());
            const Assignment feasible = chosen_assignment(taken);
            BuiltModel dropped = subset_sum_without_nodes(GetParam());
            Assignment infeasible = chosen_assignment(dropped);
            infeasible[dropped.variables[0]] = 1.0;

            EXPECT_EQ(taken.model.assess(feasible), PointAssessment::kFeasible);
            EXPECT_EQ(dropped.model.assess(infeasible), PointAssessment::kInfeasible);
            taken.model.set_start(feasible);
            dropped.model.set_start(infeasible);
            EXPECT_TRUE(best_solution(result_of(taken.model).outcome).has_value());
            EXPECT_FALSE(best_solution(result_of(dropped.model).outcome).has_value());
        }

        // An assessment is HiGHS's free function over a point the library makes: the start HiGHS holds is kept.
        TEST_P(ModelStartTest, AnAssessmentChangesNoStart)
        {
            BuiltModel built = subset_sum_without_nodes(GetParam());
            built.model.set_start(chosen_assignment(built));

            EXPECT_EQ(built.model.assess(built.model.make_assignment(0.0)), PointAssessment::kInfeasible);

            const std::optional<Solution> found = best_solution(result_of(built.model).outcome);
            if (!found.has_value())
            {
                FAIL() << "`found` should be present";
            }
            EXPECT_EQ(values_at(*found, built.variables), chosen_point());
        }

        TEST_P(ModelStartTest, AnAssessmentOfAModelWithNoVariableReadsItsRows)
        {
            BuiltModel feasible = testing::build(testing::empty_feasible().model, GetParam());
            BuiltModel infeasible = testing::build(testing::empty_infeasible().model, GetParam());

            EXPECT_EQ(feasible.model.assess(feasible.model.make_assignment(0.0)), PointAssessment::kFeasible);
            EXPECT_EQ(infeasible.model.assess(infeasible.model.make_assignment(0.0)), PointAssessment::kInfeasible);
        }

        // `RunSettings::kUseWarmStart` off makes each run start cold: a start set is not taken.
        TEST_P(ModelStartTest, WithWarmStartOffAStartIsNotTaken)
        {
            BuiltModel built = subset_sum_without_nodes(GetParam());
            built.model.set(RunSettings::kUseWarmStart, false);
            Assignment start = built.model.make_assignment(0.0);
            for (const std::size_t item : kChosen)
            {
                start[built.variables[item]] = 1.0;
            }

            built.model.set_start(start);

            EXPECT_EQ(best_solution(result_of(built.model).outcome), std::nullopt);
        }

        TEST_P(ModelStartTest, AStartOfAContinuousModelAtItsOptimumNeedsNoIteration)
        {
            BuiltModel built = program(GetParam());
            Assignment start = built.model.make_assignment(0.0);
            start.set(built.variables, std::vector<double>{3.0, 1.0, 0.0, 2.0});

            built.model.set_start(start);
            const SolveResult result = result_of(built.model);

            ASSERT_TRUE(is_optimal(result.outcome));
            EXPECT_EQ(std::get<Optimal>(result.outcome).solution.objective(), 17.0);
            EXPECT_EQ(result.statistics.simplex_iterations, 0);
        }

        TEST_P(ModelStartTest, AStartDropsTheBasisAndAnEmptyPartialStartChangesNothing)
        {
            BuiltModel started = program(GetParam());
            BuiltModel untouched = program(GetParam());
            result_of(started.model);
            result_of(untouched.model);

            started.model.set_start(started.model.make_assignment(0.0));
            untouched.model.set_start(PartialAssignment{});

            EXPECT_FALSE(started.model.current_basis().has_value());
            EXPECT_TRUE(untouched.model.current_basis().has_value());
        }

        TEST_P(ModelStartTest, DiscardingTheStartMakesTheNextSolveCold)
        {
            BuiltModel built = program(GetParam());
            const std::int64_t cold = result_of(built.model).statistics.simplex_iterations;
            ASSERT_GT(cold, 0);
            EXPECT_EQ(result_of(built.model).statistics.simplex_iterations, 0);

            built.model.discard_start();

            EXPECT_FALSE(built.model.current_basis().has_value());
            EXPECT_EQ(result_of(built.model).statistics.simplex_iterations, cold);
        }

        TEST_P(ModelStartTest, AFreshModelHoldsNoBasisAndASolvedProgramItsOptimalOne)
        {
            BuiltModel built = program(GetParam());
            EXPECT_FALSE(built.model.current_basis().has_value());
            result_of(built.model);

            const std::optional<Basis> basis = built.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }

            EXPECT_EQ((*basis)[built.variables[0]], BasisStatus::kBasic);
            EXPECT_EQ((*basis)[built.variables[1]], BasisStatus::kBasic);
            EXPECT_EQ((*basis)[built.variables[2]], BasisStatus::kAtLower);
            EXPECT_EQ((*basis)[built.variables[3]], BasisStatus::kAtUpper);
            EXPECT_EQ((*basis)[built.constraints[0]], BasisStatus::kAtLower);
            EXPECT_EQ((*basis)[built.constraints[1]], BasisStatus::kAtUpper);
            EXPECT_EQ(basis->variables().size(), 4);
            EXPECT_EQ(basis->variables()[3].handle.id(), built.variables[3].id());
            EXPECT_EQ(basis->constraints()[1].handle, built.constraints[1]);
            EXPECT_FALSE(basis->has_status(Variable(VariableId{variables_before() + 4})));
            EXPECT_EQ(basis->has_status(Variable(VariableId{0})), variables_before() == 0);
        }

        TEST_P(ModelStartTest, ATreeSearchLeavesNoBasis)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());

            ASSERT_TRUE(is_optimal(result_of(built.model).outcome));

            EXPECT_FALSE(built.model.current_basis().has_value());
        }

        TEST_P(ModelStartTest, ABasisFromASolveSetOnACopyOfTheModelNeedsNoIteration)
        {
            BuiltModel solved = program(GetParam());
            result_of(solved.model);
            BuiltModel copy = program(GetParam());
            const std::optional<Basis> basis = solved.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }

            const std::expected<void, BasisBreach> set = copy.model.set_basis(*basis);

            EXPECT_TRUE(set.has_value());
            const SolveResult result = result_of(copy.model);
            ASSERT_TRUE(is_optimal(result.outcome));
            EXPECT_EQ(std::get<Optimal>(result.outcome).solution.objective(), 17.0);
            EXPECT_EQ(result.statistics.simplex_iterations, 0);
        }

        TEST_P(ModelStartTest, ABasisOfAnyStatusesIsRepairedAndTaken)
        {
            BuiltModel solved = program(GetParam());
            result_of(solved.model);
            std::optional<Basis> basis = solved.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }
            for (const Variable variable : solved.variables)
            {
                basis->set(variable, BasisStatus::kBasic);
            }
            for (const ConstraintId constraint : solved.constraints)
            {
                basis->set(constraint, BasisStatus::kNonbasic);
            }
            BuiltModel copy = program(GetParam());

            ASSERT_TRUE(copy.model.set_basis(*basis).has_value());

            const std::optional<Basis> held = copy.model.current_basis();
            if (!held.has_value())
            {
                FAIL() << "`held` should be present";
            }
            std::size_t basic = 0;
            for (const BasisEntry<Variable> entry : held->variables())
            {
                basic += entry.status == BasisStatus::kBasic ? 1 : 0;
            }
            for (const BasisEntry<ConstraintId> entry : held->constraints())
            {
                basic += entry.status == BasisStatus::kBasic ? 1 : 0;
            }
            EXPECT_EQ(basic, 2);
            const SolveResult result = result_of(copy.model);
            ASSERT_TRUE(is_optimal(result.outcome));
            EXPECT_EQ(std::get<Optimal>(result.outcome).solution.objective(), 17.0);
        }

        TEST_P(ModelStartTest, ABasisTakenBeforeAVariableWasAddedOrAConstraintRemovedIsRefused)
        {
            BuiltModel added = program(GetParam());
            result_of(added.model);
            const std::optional<Basis> before_add = added.model.current_basis();
            if (!before_add.has_value())
            {
                FAIL() << "`before_add` should be present";
            }
            const Variable later = added.model.add_variable();
            BuiltModel removed = program(GetParam());
            result_of(removed.model);
            const std::optional<Basis> before_removal = removed.model.current_basis();
            if (!before_removal.has_value())
            {
                FAIL() << "`before_removal` should be present";
            }
            removed.model.remove(removed.constraints[0]);

            const std::expected<void, BasisBreach> too_few = added.model.set_basis(*before_add);
            const std::expected<void, BasisBreach> too_many = removed.model.set_basis(*before_removal);

            ASSERT_FALSE(too_few.has_value());
            EXPECT_EQ(too_few.error().part, BasisPart::kVariables);
            EXPECT_EQ(too_few.error().text,
                      absl::StrCat("the basis holds 4 variables, where the model holds 5: ", later, " has no status"));
            ASSERT_FALSE(too_many.has_value());
            EXPECT_EQ(too_many.error().part, BasisPart::kConstraints);
            EXPECT_EQ(too_many.error().text,
                      absl::StrCat("the basis holds 2 constraints, where the model holds 1: ", removed.constraints[0],
                                   " is not the model's"));
        }

        TEST_P(ModelStartTest, ABasisOfAsManyVariablesButNotTheSameOnesIsRefused)
        {
            BuiltModel built = program(GetParam());
            result_of(built.model);
            const std::optional<Basis> basis = built.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }
            built.model.remove(built.variables[3]);
            built.model.add_variable();

            const std::expected<void, BasisBreach> refused = built.model.set_basis(*basis);

            ASSERT_FALSE(refused.has_value());
            EXPECT_EQ(refused.error().part, BasisPart::kVariables);
            EXPECT_EQ(refused.error().text,
                      absl::StrCat("the basis holds 4 variables, as the model does, but not the "
                                   "same ones: ",
                                   built.variables[3], " is not the model's"));
        }

        TEST(ModelStartOtherModelTest, ABasisOfAnotherModelIsRefused)
        {
            BuiltModel fresh = program(testing::ModelHistory::kFresh);
            result_of(fresh.model);
            const std::optional<Basis> basis = fresh.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }
            BuiltModel other = program(testing::ModelHistory::kAfterRemovals);

            const std::expected<void, BasisBreach> refused = other.model.set_basis(*basis);

            ASSERT_FALSE(refused.has_value());
            EXPECT_EQ(refused.error().part, BasisPart::kVariables);
            EXPECT_EQ(refused.error().text,
                      "the basis holds 4 variables, as the model does, but not the same ones: variable 0 is not the "
                      "model's");
        }

        TEST_P(ModelStartTest, RemovingABasicVariableDropsTheBasisAndANonbasicOneKeepsIt)
        {
            BuiltModel nonbasic = program(GetParam());
            result_of(nonbasic.model);
            BuiltModel basic = program(GetParam());
            result_of(basic.model);

            nonbasic.model.remove(nonbasic.variables[2]);
            basic.model.remove(basic.variables[0]);

            const std::optional<Basis> kept = nonbasic.model.current_basis();
            if (!kept.has_value())
            {
                FAIL() << "`kept` should be present";
            }
            EXPECT_EQ(kept->variables().size(), 3);
            EXPECT_FALSE(kept->has_status(nonbasic.variables[2]));
            EXPECT_EQ((*kept)[nonbasic.variables[3]], BasisStatus::kAtUpper);
            EXPECT_FALSE(basic.model.current_basis().has_value());
            EXPECT_EQ(result_of(nonbasic.model).statistics.simplex_iterations, 0);
        }

        TEST_P(ModelStartTest, RemovingATightConstraintDropsTheBasis)
        {
            BuiltModel built = program(GetParam());
            result_of(built.model);

            built.model.remove(built.constraints[1]);

            EXPECT_FALSE(built.model.current_basis().has_value());
        }

        TEST_P(ModelStartTest, ARemovalDropsTheStart)
        {
            BuiltModel built = subset_sum_without_nodes(GetParam());
            Assignment start = built.model.make_assignment(0.0);
            for (const std::size_t item : kChosen)
            {
                start[built.variables[item]] = 1.0;
            }
            built.model.set_start(start);

            built.model.remove(built.variables[0]);

            EXPECT_EQ(best_solution(result_of(built.model).outcome), std::nullopt);
        }

        // `RunSettings::kUseWarmStart` off makes each run start cold: a basis set is not used.
        TEST_P(ModelStartTest, WithWarmStartOffABasisSetIsNotUsed)
        {
            BuiltModel solved = program(GetParam());
            result_of(solved.model);
            BuiltModel copy = program(GetParam());
            copy.model.set(RunSettings::kUseWarmStart, false);
            const std::optional<Basis> basis = solved.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }

            ASSERT_TRUE(copy.model.set_basis(*basis).has_value());

            EXPECT_GT(result_of(copy.model).statistics.simplex_iterations, 0);
        }

        TEST_P(ModelStartTest, AModelOfVariablesAndNoConstraintTakesABasisBack)
        {
            Model model = new_model();
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            const Variable x = model.add_variable({.bounds = Bounds::between(0.0, 4.0), .objective = 1.0});
            const Variable y = model.add_variable({.bounds = Bounds::between(0.0, 4.0), .objective = -1.0});
            result_of(model);
            std::optional<Basis> basis = model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }
            basis->set(x, BasisStatus::kBasic);
            basis->set(y, BasisStatus::kNonbasic);

            ASSERT_TRUE(model.set_basis(*basis).has_value());

            const SolveResult result = result_of(model);
            ASSERT_TRUE(is_optimal(result.outcome));
            EXPECT_EQ(std::get<Optimal>(result.outcome).solution.objective(), -4.0);
        }

        // A start of a continuous model with no constraint reaches HiGHS's path for an alien basis of a model with no
        // row: the run forms a basis from the point and sets it.
        TEST_P(ModelStartTest, AModelOfVariablesAndNoConstraintTakesAStartOfEitherForm)
        {
            Model full = new_model();
            Model partial = new_model();
            for (Model* const model : {&full, &partial})
            {
                model->set(LogSettings::kOutput, false);
                model->set(RunSettings::kThreads, ThreadCount::of(2));
                model->set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            }
            const Variable x = full.add_variable({.bounds = Bounds::between(0.0, 4.0), .objective = 1.0});
            const Variable y = full.add_variable({.bounds = Bounds::between(0.0, 4.0), .objective = -1.0});
            partial.add_variable({.bounds = Bounds::between(0.0, 4.0), .objective = 1.0});
            const Variable w = partial.add_variable({.bounds = Bounds::between(0.0, 4.0), .objective = -1.0});
            Assignment point = full.make_assignment(0.0);
            point[x] = 0.0;
            point[y] = 4.0;
            PartialAssignment some;
            some.set(w, 4.0);

            full.set_start(point);
            partial.set_start(some);

            for (Model* const model : {&full, &partial})
            {
                const SolveResult result = result_of(*model);
                ASSERT_TRUE(is_optimal(result.outcome));
                EXPECT_EQ(std::get<Optimal>(result.outcome).solution.objective(), -4.0);
            }
        }

        TEST_P(ModelStartTest, AStartOfAModelWithNoVariableChangesNothing)
        {
            Model model = new_model();
            model.set(LogSettings::kOutput, false);
            model.add_constraint(LinExpr() <= 1.0);

            model.set_start(model.make_assignment(0.0));

            const std::expected<SolveResult, SolveError> result = model.solve();
            if (!result.has_value())
            {
                FAIL() << "`result` should be present";
            }
            EXPECT_TRUE(is_optimal(result->outcome));
        }

        // How far a value read back may lie from the one worked by hand.
        constexpr double kTolerance = 1e-9;

        // A program whose removed elements lie between the live ones, so that no constant offset explains where an
        // element stands. Variables added: x (id 0), a gone one (1), y (2), a gone one (3), z (4); constraints: floor
        // (0), a gone one (1), cap (2). Once the gone ones are removed, x, y and z stand at columns 0, 1 and 2, floor
        // and cap at rows 0 and 1:
        //
        //     minimise 2x + 3y + z
        //     floor: x + y >= 4
        //     cap:   x - y <= 2
        //     0 <= x <= 5, y >= 0, z >= 0
        //
        // Worked by hand: floor and cap tight give x = 3, y = 1; z rests at 0; the objective is 9. x and y are basic,
        // so 2 = d0 + d1 and 3 = d0 - d1: the duals are 2.5 and -0.5, and the reduced cost of z is its cost, 1.
        struct UnevenProgram
        {
            Model model;
            Variable x;
            Variable y;
            Variable z;
            std::array<Variable, 2> gone;
            ConstraintId floor;
            ConstraintId cap;
        };

        UnevenProgram uneven_program()
        {
            Model model;
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            const Variable x = model.add_variable({.bounds = Bounds::between(0.0, 5.0), .objective = 2.0}, "x");
            const Variable first_gone = model.add_variable({.objective = 7.0}, "gone");
            const Variable y = model.add_variable({.objective = 3.0}, "y");
            const Variable second_gone = model.add_variable({.type = VariableType::kInteger});
            const Variable z = model.add_variable({.objective = 1.0}, "z");
            const ConstraintId floor = model.add_constraint(x + y + first_gone >= 4, "floor");
            const ConstraintId gone_row = model.add_constraint(second_gone + x <= 7, "gone");
            const ConstraintId cap = model.add_constraint(x - y + 5 * second_gone <= 2, "cap");
            model.remove(gone_row);
            model.remove(std::array<Variable, 2>{first_gone, second_gone});
            return UnevenProgram{
                .model = std::move(model),
                .x = x,
                .y = y,
                .z = z,
                .gone = {first_gone, second_gone},
                .floor = floor,
                .cap = cap,
            };
        }

        TEST(ModelStartUnevenTest, ASolutionAndItsDualsAreReadByIdWhereTheGapsAreUneven)
        {
            UnevenProgram program = uneven_program();

            const SolveResult result = result_of(program.model);

            const Optimal* const optimal = std::get_if<Optimal>(&result.outcome);
            ASSERT_NE(optimal, nullptr);
            const Solution& solution = optimal->solution;
            EXPECT_NEAR(solution[program.x], 3.0, kTolerance);
            EXPECT_NEAR(solution[program.y], 1.0, kTolerance);
            EXPECT_NEAR(solution[program.z], 0.0, kTolerance);
            EXPECT_NEAR(solution.value(2 * program.x + 3 * program.y + program.z), 9.0, kTolerance);
            EXPECT_NEAR(solution.objective(), 9.0, kTolerance);
            EXPECT_NEAR(solution.activity(program.floor), 4.0, kTolerance);
            EXPECT_NEAR(solution.activity(program.cap), 2.0, kTolerance);
            EXPECT_NEAR(solution.slack(program.cap), 0.0, kTolerance);
            const std::optional<DualSolution> duals = optimal->duals;
            if (!duals.has_value())
            {
                FAIL() << "`duals` should be present";
            }
            EXPECT_NEAR((*duals)[program.floor], 2.5, kTolerance);
            EXPECT_NEAR((*duals)[program.cap], -0.5, kTolerance);
            EXPECT_NEAR(duals->reduced_cost(program.x), 0.0, kTolerance);
            EXPECT_NEAR(duals->reduced_cost(program.z), 1.0, kTolerance);
        }

        TEST(ModelStartUnevenTest, ASolutionKeptAsAnAssignmentHoldsEachValueAtItsIdWhereTheGapsAreUneven)
        {
            UnevenProgram program = uneven_program();
            const SolveResult result = result_of(program.model);
            const std::optional<Solution> solution = best_solution(result.outcome);
            if (!solution.has_value())
            {
                FAIL() << "`solution` should be present";
            }

            const Assignment kept = solution->to_assignment();

            ASSERT_EQ(kept.size(), 5);
            EXPECT_NEAR(kept[Variable(VariableId{0})], 3.0, kTolerance);
            EXPECT_EQ(kept[Variable(VariableId{1})], 0.0);
            EXPECT_NEAR(kept[Variable(VariableId{2})], 1.0, kTolerance);
            EXPECT_EQ(kept[Variable(VariableId{3})], 0.0);
            EXPECT_NEAR(kept[Variable(VariableId{4})], 0.0, kTolerance);
        }

        TEST(ModelStartUnevenTest, TheBasisIsReadByIdAndSetBackWhereTheGapsAreUneven)
        {
            UnevenProgram solved = uneven_program();
            result_of(solved.model);
            const std::optional<Basis> basis = solved.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }

            EXPECT_EQ((*basis)[solved.x], BasisStatus::kBasic);
            EXPECT_EQ((*basis)[solved.y], BasisStatus::kBasic);
            EXPECT_EQ((*basis)[solved.z], BasisStatus::kAtLower);
            EXPECT_EQ((*basis)[solved.floor], BasisStatus::kAtLower);
            EXPECT_EQ((*basis)[solved.cap], BasisStatus::kAtUpper);
            EXPECT_FALSE(basis->has_status(solved.gone[0]));
            EXPECT_FALSE(basis->has_status(ConstraintId{1}));
            std::vector<VariableId> variables;
            for (const BasisEntry<Variable> entry : basis->variables())
            {
                variables.push_back(entry.handle.id());
            }
            EXPECT_EQ(variables, (std::vector<VariableId>{VariableId{0}, VariableId{2}, VariableId{4}}));
            std::vector<ConstraintId> constraints;
            for (const BasisEntry<ConstraintId> entry : basis->constraints())
            {
                constraints.push_back(entry.handle);
            }
            EXPECT_EQ(constraints, (std::vector<ConstraintId>{ConstraintId{0}, ConstraintId{2}}));

            UnevenProgram copy = uneven_program();
            ASSERT_TRUE(copy.model.set_basis(*basis).has_value());
            const SolveResult result = result_of(copy.model);
            ASSERT_TRUE(is_optimal(result.outcome));
            EXPECT_NEAR(std::get<Optimal>(result.outcome).solution.objective(), 9.0, kTolerance);
            EXPECT_EQ(result.statistics.simplex_iterations, 0);
        }

        TEST(ModelStartUnevenTest, AStartOfEitherFormReachesItsColumnsWhereTheGapsAreUneven)
        {
            UnevenProgram full = uneven_program();
            Assignment point = full.model.make_assignment(0.0);
            point[full.x] = 3.0;
            point[full.y] = 1.0;
            point[full.gone[0]] = 50.0;
            UnevenProgram partial = uneven_program();
            PartialAssignment some;
            some.set(partial.z, 0.0);
            some.set(partial.y, 1.0);
            some.set(partial.x, 3.0);

            full.model.set_start(point);
            partial.model.set_start(some);

            for (Model* const model : {&full.model, &partial.model})
            {
                const SolveResult result = result_of(*model);
                ASSERT_TRUE(is_optimal(result.outcome));
                EXPECT_NEAR(std::get<Optimal>(result.outcome).solution.objective(), 9.0, kTolerance);
                EXPECT_EQ(result.statistics.simplex_iterations, 0);
            }
        }

        TEST(ModelStartUnevenTest, AnAssessmentReadsEachVariableAtItsColumnWhereTheGapsAreUneven)
        {
            UnevenProgram uneven = uneven_program();
            // x = 0, y = 5 meets floor and cap; x = 5, y = 0 breaks cap. A value read at the id of a column, or by an
            // offset, would read y's at z's column or a gone one's at y's, and -50 is within no bound.
            Assignment point = uneven.model.make_assignment(0.0);
            point[uneven.y] = 5.0;
            point[uneven.gone[0]] = -50.0;
            point[uneven.gone[1]] = 0.5;
            Assignment swapped = point;
            swapped[uneven.x] = 5.0;
            swapped[uneven.y] = 0.0;

            EXPECT_EQ(uneven.model.assess(point), PointAssessment::kFeasible);
            EXPECT_EQ(uneven.model.assess(swapped), PointAssessment::kInfeasible);
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of warm starts, run once per history.
        using ModelStartDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelStartDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelStartDeathTest, AnAssignmentWithNoValueForALiveVariableDies)
        {
            BuiltModel built = program(GetParam());
            const Assignment shorter = built.model.make_assignment(0.0);
            const Variable later = built.model.add_variable();

            EXPECT_DEATH(built.model.set_start(shorter),
                         absl::StrCat("called `Model::set_start` with an assignment of ", variables_before() + 4,
                                      " variables, which holds no value for ", later));
        }

        TEST_P(ModelStartDeathTest, AStartWithAValueThatIsNotFiniteDies)
        {
            BuiltModel built = program(GetParam());
            Assignment full = built.model.make_assignment(0.0);
            full[built.variables[2]] = std::numeric_limits<double>::infinity();
            PartialAssignment partial;
            partial.set(built.variables[1], -std::numeric_limits<double>::infinity());

            EXPECT_DEATH(built.model.set_start(full),
                         absl::StrCat("called `Model::set_start` with the value inf for ", built.variables[2]));
            EXPECT_DEATH(built.model.set_start(partial),
                         absl::StrCat("called `Model::set_start` with the value -inf "
                                      "for ",
                                      built.variables[1]));
        }

        TEST_P(ModelStartDeathTest, APartialStartOfAVariableThatIsNotTheModelsDies)
        {
            BuiltModel built = program(GetParam());
            PartialAssignment start;
            start.set(built.variables[0], 1.0);
            start.set(built.variables[1], 1.0);
            built.model.remove(built.variables[1]);
            PartialAssignment foreign;
            foreign.set(Variable(VariableId{variables_before() + 9}), 1.0);

            EXPECT_DEATH(built.model.set_start(start),
                         absl::StrCat("called `Model::set_start` with ", built.variables[1], ", which was removed"));
            EXPECT_DEATH(built.model.set_start(foreign),
                         absl::StrCat("called `Model::set_start` with ", Variable(VariableId{variables_before() + 9}),
                                      ", which was never given"));
        }

        TEST_P(ModelStartDeathTest, AReadOrAWriteOfABasisOfAnElementItHoldsNoStatusForDies)
        {
            BuiltModel built = program(GetParam());
            result_of(built.model);
            std::optional<Basis> basis = built.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }
            const Variable later = built.model.add_variable();
            const ConstraintId alien = constraint_id(5);

            EXPECT_DEATH(
                static_cast<void>((*basis)[later]),
                absl::StrCat("called `Basis::operator\\[\\]` with ", later, ", which the basis holds no status for"));
            EXPECT_DEATH(
                static_cast<void>((*basis)[alien]),
                absl::StrCat("called `Basis::operator\\[\\]` with ", alien, ", which the basis holds no status for"));
            EXPECT_DEATH(basis->set(later, BasisStatus::kBasic),
                         absl::StrCat("called `Basis::set` with ", later, ", which the basis holds no status for"));
            EXPECT_DEATH(basis->set(built.constraints[0], static_cast<BasisStatus>(7)),
                         absl::StrCat("called `Basis::set` with the status 7 for ", built.constraints[0],
                                      ", which is no enumerator"));
        }

        TEST_P(ModelStartDeathTest, AnAssessmentOfAPointWithNoValueOrNoFiniteValueForALiveVariableDies)
        {
            BuiltModel built = program(GetParam());
            const Assignment shorter = built.model.make_assignment(0.0);
            const Variable later = built.model.add_variable();
            Assignment infinite = built.model.make_assignment(0.0);
            infinite[built.variables[2]] = std::numeric_limits<double>::infinity();

            EXPECT_DEATH(static_cast<void>(built.model.assess(shorter)),
                         absl::StrCat("called `Model::assess` with an assignment of ", variables_before() + 4,
                                      " variables, which holds no value for ", later));
            EXPECT_DEATH(static_cast<void>(built.model.assess(infinite)),
                         absl::StrCat("called `Model::assess` with the value inf for ", built.variables[2]));
        }

        TEST_P(ModelStartDeathTest, AStartOrABasisOfAModelMovedFromDies)
        {
            BuiltModel built = program(GetParam());
            const Model taken = std::move(built.model);

            // NOLINTBEGIN(bugprone-use-after-move): a model moved from is what is tested.
            EXPECT_DEATH(built.model.discard_start(), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(built.model.current_basis()),
                         "called a member of a `Model` that was moved from");
            EXPECT_DEATH(built.model.set_start(PartialAssignment{}),
                         "called a member of a `Model` that was moved from");
            // NOLINTEND(bugprone-use-after-move)
        }

#endif

    } // namespace
} // namespace hylix

int main(int argc, char** argv)
{
    return hylix::testing::run_with_threadsafe_death_tests(argc, argv);
}
