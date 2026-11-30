// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS that the warm starts of the library rest on, each fact pinned by a test that calls HiGHS
// itself: what a point handed to `setSolution` does for a continuous and for a mixed-integer model, when HiGHS
// completes it and when it drops it; and what `setBasis` takes, repairs and refuses.
//
// No test here uses the library. Each solve sets a time limit, and a tree search a node limit, far above what its
// model needs, so that a defect ends as a failed expectation. Every model is tiny, so that the search HiGHS runs to
// complete a start is too.

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsInfo.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {
        using ::testing::Each;
        using ::testing::ElementsAre;
        using ::testing::ElementsAreArray;

        // How far an answer of the solver may lie from the one worked by hand.
        constexpr double kTolerance = 1e-7;

        // The weights of the subset sum: the primes from 3 to 41, which sum to 236.
        constexpr std::array<double, 12> kWeights = {
            3.0, 5.0, 7.0, 11.0, 13.0, 17.0, 19.0, 23.0, 29.0, 31.0, 37.0, 41.0,
        };

        // A point of the subset sum that meets its equation: 11 + 29 + 37 + 41 = 118.
        constexpr std::array<double, 12> kFeasiblePoint = {
            0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 1.0, 1.0,
        };

        // Makes `highs` hold a subset sum of twelve binaries, presolve off: the weights `kWeights` must sum to
        // exactly 118, half their sum, and nothing is minimised. A tree search stopped before its root has looked
        // for a point has none.
        void make_subset_sum(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            std::array<HighsInt, 12> columns{};
            for (HighsInt item = 0; item < 12; ++item)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
                ASSERT_EQ(highs.changeColIntegrality(item, HighsVarType::kInteger), HighsStatus::kOk);
                columns.at(static_cast<std::size_t>(item)) = item;
            }
            ASSERT_EQ(highs.addRow(118.0, 118.0, 12, columns.data(), kWeights.data()), HighsStatus::kOk);
        }

        // Makes `highs` hold a small program, presolve off, unsolved: maximise 3x + 2y + 4z - w within
        // x + y + 2z <= 4, 2x + z <= 5, x + 3y <= 6, x + y + z <= 100, x, y, z, w >= 0. The first three rows binding
        // give x = 2.4, y = 1.2, z = 0.2, of the objective 10.4; w rests at 0; the fourth row is slack, at 3.8. The
        // optimal basis has x, y, z and the fourth row basic.
        void make_program(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            for (const double cost : {3.0, 2.0, 4.0, -1.0})
            {
                ASSERT_EQ(highs.addCol(cost, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            const std::array<HighsInt, 3> first_columns = {0, 1, 2};
            const std::array<double, 3> first_coefficients = {1.0, 1.0, 2.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 4.0, 3, first_columns.data(), first_coefficients.data()),
                      HighsStatus::kOk);
            const std::array<HighsInt, 2> second_columns = {0, 2};
            const std::array<double, 2> second_coefficients = {2.0, 1.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 5.0, 2, second_columns.data(), second_coefficients.data()),
                      HighsStatus::kOk);
            const std::array<HighsInt, 2> third_columns = {0, 1};
            const std::array<double, 2> third_coefficients = {1.0, 3.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 6.0, 2, third_columns.data(), third_coefficients.data()),
                      HighsStatus::kOk);
            const std::array<double, 3> fourth_coefficients = {1.0, 1.0, 1.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 100.0, 3, first_columns.data(), fourth_coefficients.data()),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);
        }

        // Makes `highs` hold the program of `make_program`, solved cold to its optimum.
        void make_solved_program(Highs& highs)
        {
            make_program(highs);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            ASSERT_NEAR(highs.getInfo().objective_function_value, 10.4, kTolerance);
            ASSERT_GT(highs.getInfo().simplex_iteration_count, 0);
        }

        // The optimum of the program of `make_program`, as a full point.
        HighsSolution program_optimum()
        {
            HighsSolution point;
            point.col_value = {2.4, 1.2, 0.2, 0.0};
            return point;
        }

        // A point of the subset sum as a full point of HiGHS.
        HighsSolution full_point(const std::array<double, 12>& values)
        {
            HighsSolution point;
            point.col_value.assign(values.begin(), values.end());
            return point;
        }

        // Runs a tree search of `highs` that stops before its root looks for a point, and gives the point it ends
        // with: the start it was handed, or none.
        struct SearchEnd
        {
            // The model status: `kSolutionLimit`, as the node limit ends the search.
            HighsModelStatus model_status;
            // Whether the run ends with a feasible point.
            bool has_point;
            // The values of the point, where it has one.
            std::vector<double> values;
        };

        SearchEnd run_without_nodes(Highs& highs)
        {
            EXPECT_EQ(highs.setOptionValue("mip_max_nodes", 0), HighsStatus::kOk);
            EXPECT_NE(highs.run(), HighsStatus::kError);
            const bool has_point = highs.getInfo().primal_solution_status == kSolutionStatusFeasible;
            return SearchEnd{
                .model_status = highs.getModelStatus(),
                .has_point = has_point,
                .values = has_point ? highs.getSolution().col_value : std::vector<double>{},
            };
        }

        // The statuses of HiGHS a basis is written with below.
        constexpr HighsBasisStatus kLower = HighsBasisStatus::kLower;
        constexpr HighsBasisStatus kBasic = HighsBasisStatus::kBasic;
        constexpr HighsBasisStatus kUpper = HighsBasisStatus::kUpper;

        // The number of statuses of `statuses` that are basic.
        std::size_t basic_count(const std::vector<HighsBasisStatus>& statuses)
        {
            // Exact: a count is not negative.
            return static_cast<std::size_t>(std::ranges::count(statuses, HighsBasisStatus::kBasic));
        }

        // An alien basis of the program of `make_program` of the statuses given.
        HighsBasis alien_basis(const std::array<HighsBasisStatus, 4>& columns,
                               const std::array<HighsBasisStatus, 4>& rows)
        {
            HighsBasis basis;
            basis.alien = true;
            basis.col_status.assign(columns.begin(), columns.end());
            basis.row_status.assign(rows.begin(), rows.end());
            return basis;
        }

        // A full point that meets every row is kept as it is, and a tree search has it as its incumbent
        // before it explores a node. Every point of the subset sum is of the objective 0, its bound, so the start
        // closes the gap and the search ends optimal at it.
        TEST(HighsStartBehaviourTest, AFeasibleFullStartIsTheIncumbentOfATreeSearchBeforeANode)
        {
            Highs highs;
            make_subset_sum(highs);
            ASSERT_EQ(highs.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);

            const SearchEnd end = run_without_nodes(highs);

            EXPECT_EQ(end.model_status, HighsModelStatus::kOptimal);
            EXPECT_EQ(highs.getInfo().mip_node_count, 0);
            EXPECT_TRUE(end.has_point);
            EXPECT_THAT(end.values, ElementsAreArray(kFeasiblePoint));
        }

        // The same search with no start ends with no point, so the point above is the start's.
        TEST(HighsStartBehaviourTest, WithoutAStartTheSameSearchEndsWithNoPoint)
        {
            Highs highs;
            make_subset_sum(highs);

            const SearchEnd end = run_without_nodes(highs);

            EXPECT_EQ(end.model_status, HighsModelStatus::kSolutionLimit);
            EXPECT_FALSE(end.has_point);
        }

        // A full point that breaks a row and gives every integer variable an integer within its bounds,
        // of a model with no continuous variable, cannot be completed, and HiGHS drops it before the run.
        TEST(HighsStartBehaviourTest, AFullStartThatBreaksARowAndFixesEveryVariableIsDropped)
        {
            Highs highs;
            make_subset_sum(highs);
            ASSERT_EQ(highs.setSolution(full_point({})), HighsStatus::kOk);

            const SearchEnd end = run_without_nodes(highs);

            EXPECT_FALSE(end.has_point);
        }

        // A partial point is completed before the run, by a search of the variables it does not give
        // with those it gives fixed, and the completed point is the incumbent.
        TEST(HighsStartBehaviourTest, APartialStartIsCompletedByASearchOfTheRest)
        {
            Highs highs;
            make_subset_sum(highs);
            const std::array<HighsInt, 4> given = {3, 8, 10, 11};
            const std::array<double, 4> values = {1.0, 1.0, 1.0, 1.0};
            ASSERT_EQ(highs.setSolution(4, given.data(), values.data()), HighsStatus::kOk);

            const SearchEnd end = run_without_nodes(highs);

            EXPECT_TRUE(end.has_point);
            EXPECT_THAT(end.values, ElementsAreArray(kFeasiblePoint));
        }

        // A partial point whose given values already pass the row cannot be completed, and HiGHS drops
        // it: 29 + 31 + 37 + 41 = 138.
        TEST(HighsStartBehaviourTest, APartialStartThatCannotBeCompletedIsDropped)
        {
            Highs highs;
            make_subset_sum(highs);
            const std::array<HighsInt, 4> given = {8, 9, 10, 11};
            const std::array<double, 4> values = {1.0, 1.0, 1.0, 1.0};
            ASSERT_EQ(highs.setSolution(4, given.data(), values.data()), HighsStatus::kOk);

            const SearchEnd end = run_without_nodes(highs);

            EXPECT_FALSE(end.has_point);
        }

        // What completing costs: the search that completes a partial point is a tree search of its own,
        // bounded by `mip_max_start_nodes` in place of `mip_max_nodes`. With that bound at 0 it stops before its root
        // looks for a point, and the start is dropped; under the default it completes the start.
        TEST(HighsStartBehaviourTest, TheSearchThatCompletesAStartIsBoundedByTheStartNodeLimit)
        {
            const std::array<HighsInt, 1> given = {11};
            const std::array<double, 1> values = {1.0};
            Highs bounded;
            make_subset_sum(bounded);
            ASSERT_EQ(bounded.setOptionValue("mip_max_start_nodes", 0), HighsStatus::kOk);
            ASSERT_EQ(bounded.setSolution(1, given.data(), values.data()), HighsStatus::kOk);
            Highs unbounded;
            make_subset_sum(unbounded);
            ASSERT_EQ(unbounded.setSolution(1, given.data(), values.data()), HighsStatus::kOk);

            const SearchEnd bounded_end = run_without_nodes(bounded);
            const SearchEnd unbounded_end = run_without_nodes(unbounded);

            EXPECT_FALSE(bounded_end.has_point);
            ASSERT_TRUE(unbounded_end.has_point);
            EXPECT_EQ(unbounded_end.values.at(11), 1.0);
        }

        // A sparse point marks every column it does not give undefined, as the infinity, and is a valid point.
        TEST(HighsStartBehaviourTest, APartialStartMarksEveryOtherColumnUndefined)
        {
            Highs highs;
            make_subset_sum(highs);
            const std::array<HighsInt, 2> given = {0, 5};
            const std::array<double, 2> values = {1.0, 0.0};

            ASSERT_EQ(highs.setSolution(2, given.data(), values.data()), HighsStatus::kOk);

            EXPECT_TRUE(highs.getSolution().value_valid);
            EXPECT_EQ(highs.getSolution().col_value.at(0), 1.0);
            EXPECT_EQ(highs.getSolution().col_value.at(5), 0.0);
            EXPECT_EQ(highs.getSolution().col_value.at(1), kHighsUndefined);
            EXPECT_EQ(kHighsUndefined, kHighsInf);
        }

        // A sparse point that gives a column twice is taken with a warning, the last value used: the library hands
        // each column once.
        TEST(HighsStartBehaviourTest, APartialStartThatGivesAColumnTwiceWarnsAndKeepsTheLastValue)
        {
            Highs highs;
            make_subset_sum(highs);
            const std::array<HighsInt, 2> given = {4, 4};
            const std::array<double, 2> values = {0.0, 1.0};

            EXPECT_EQ(highs.setSolution(2, given.data(), values.data()), HighsStatus::kWarning);

            EXPECT_EQ(highs.getSolution().col_value.at(4), 1.0);
        }

        // A sparse point of no value is no user error to HiGHS: it warns, and marks every column undefined. Without
        // an array of indices the same call is a full point of no value, and refused.
        TEST(HighsStartBehaviourTest, APartialStartOfNoValueWarnsAndMarksEveryColumnUndefined)
        {
            Highs highs;
            make_subset_sum(highs);
            const std::array<HighsInt, 1> no_index = {0};
            const std::array<double, 1> no_value = {0.0};

            EXPECT_EQ(highs.setSolution(0, nullptr, nullptr), HighsStatus::kError);
            EXPECT_EQ(highs.setSolution(0, no_index.data(), no_value.data()), HighsStatus::kWarning);

            EXPECT_TRUE(highs.getSolution().value_valid);
            EXPECT_THAT(highs.getSolution().col_value, Each(kHighsUndefined));
        }

        // A full point of a model with no column is refused: HiGHS defines a point only where it has a value per
        // column, or a dual per row, and no column is no value.
        TEST(HighsStartBehaviourTest, AFullStartOfAModelWithNoColumnIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.setSolution(HighsSolution{}), HighsStatus::kError);
        }

        // A point handed to a continuous model drops the basis HiGHS holds, and the next run forms a basis from the
        // point: at the optimum that is the optimal basis, and the run takes no iteration.
        TEST(HighsStartBehaviourTest, AStartOfAContinuousModelAtItsOptimumNeedsNoIteration)
        {
            Highs solved;
            make_solved_program(solved);
            ASSERT_TRUE(solved.getBasis().valid);
            Highs fresh;
            make_program(fresh);

            ASSERT_EQ(solved.setSolution(program_optimum()), HighsStatus::kOk);
            ASSERT_EQ(fresh.setSolution(program_optimum()), HighsStatus::kOk);

            EXPECT_FALSE(solved.getBasis().valid);
            ASSERT_EQ(fresh.run(), HighsStatus::kOk);
            EXPECT_EQ(fresh.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_NEAR(fresh.getInfo().objective_function_value, 10.4, kTolerance);
            EXPECT_EQ(fresh.getInfo().simplex_iteration_count, 0);
        }

        // A partial point of a continuous model is no harm: the columns it does not give are undefined, the basis
        // formed from it is repaired, and the run ends at the optimum.
        TEST(HighsStartBehaviourTest, APartialStartOfAContinuousModelLeavesTheRunOptimal)
        {
            Highs highs;
            make_program(highs);
            const std::array<HighsInt, 1> given = {0};
            const std::array<double, 1> values = {2.4};
            ASSERT_EQ(highs.setSolution(1, given.data(), values.data()), HighsStatus::kOk);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, 10.4, kTolerance);
        }

        // A start lasts until the model's data is edited: a row added, a bound or a cost changed drops it; a change
        // of a kind or a name keeps it.
        TEST(HighsStartBehaviourTest, AnEditOfTheModelsDataDropsTheStartAndAKindOrANameKeepsIt)
        {
            Highs added;
            make_subset_sum(added);
            ASSERT_EQ(added.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);
            Highs bounded;
            make_subset_sum(bounded);
            ASSERT_EQ(bounded.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);
            Highs costed;
            make_subset_sum(costed);
            ASSERT_EQ(costed.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);
            Highs kinded;
            make_subset_sum(kinded);
            ASSERT_EQ(kinded.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);

            ASSERT_EQ(added.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(bounded.changeColBounds(0, 0.0, 2.0), HighsStatus::kOk);
            ASSERT_EQ(costed.changeColCost(0, 1.0), HighsStatus::kOk);
            ASSERT_EQ(kinded.changeColIntegrality(0, HighsVarType::kContinuous), HighsStatus::kOk);
            ASSERT_EQ(kinded.passColName(0, "x"), HighsStatus::kOk);

            EXPECT_FALSE(added.getSolution().value_valid);
            EXPECT_FALSE(bounded.getSolution().value_valid);
            EXPECT_FALSE(costed.getSolution().value_valid);
            EXPECT_TRUE(kinded.getSolution().value_valid);
        }

        // A removal drops the start, as it drops every point HiGHS holds.
        TEST(HighsStartBehaviourTest, ARemovalDropsTheStart)
        {
            Highs highs;
            make_subset_sum(highs);
            ASSERT_EQ(highs.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);
            std::array<HighsInt, 12> mask{};
            mask.at(0) = 1;

            ASSERT_EQ(highs.deleteCols(mask.data()), HighsStatus::kOk);

            EXPECT_FALSE(highs.getSolution().value_valid);
        }

        // With `use_warm_start` off, a run clears the solver before it starts, and so drops the start it was handed.
        TEST(HighsStartBehaviourTest, WithWarmStartOffARunDropsTheStart)
        {
            Highs highs;
            make_subset_sum(highs);
            ASSERT_EQ(highs.setOptionValue("use_warm_start", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);

            const SearchEnd end = run_without_nodes(highs);

            EXPECT_FALSE(end.has_point);
        }

        // `clearSolver` drops the start and the basis: the next run is cold.
        TEST(HighsStartBehaviourTest, ClearingTheSolverDropsTheStartAndTheBasis)
        {
            Highs solved;
            make_solved_program(solved);
            Highs started;
            make_subset_sum(started);
            ASSERT_EQ(started.setSolution(full_point(kFeasiblePoint)), HighsStatus::kOk);

            ASSERT_EQ(solved.clearSolver(), HighsStatus::kOk);
            ASSERT_EQ(started.clearSolver(), HighsStatus::kOk);

            EXPECT_FALSE(solved.getBasis().valid);
            EXPECT_FALSE(started.getSolution().value_valid);
            ASSERT_EQ(solved.run(), HighsStatus::kOk);
            EXPECT_GT(solved.getInfo().simplex_iteration_count, 0);
        }

        // A run's end is the next run's start: a tree search run again starts from the point the last run left.
        TEST(HighsStartBehaviourTest, ATreeSearchRunAgainStartsFromThePointTheLastRunLeft)
        {
            Highs highs;
            make_subset_sum(highs);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            const std::vector<double> found = highs.getSolution().col_value;

            const SearchEnd end = run_without_nodes(highs);

            EXPECT_TRUE(end.has_point);
            EXPECT_EQ(end.values, found);
        }

        // A tree search leaves no valid basis.
        TEST(HighsStartBehaviourTest, ATreeSearchLeavesNoValidBasis)
        {
            Highs highs;
            make_subset_sum(highs);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_FALSE(highs.getBasis().valid);
        }

        // A solved program holds a valid basis that is no alien one, a status per column and per row.
        TEST(HighsStartBehaviourTest, ASolvedProgramHoldsAValidBasisOfAStatusPerColumnAndRow)
        {
            Highs highs;
            make_solved_program(highs);

            const HighsBasis& basis = highs.getBasis();

            EXPECT_TRUE(basis.valid);
            EXPECT_FALSE(basis.alien);
            EXPECT_THAT(basis.col_status,
                        ElementsAre(HighsBasisStatus::kBasic, HighsBasisStatus::kBasic, HighsBasisStatus::kBasic,
                                    HighsBasisStatus::kLower));
            EXPECT_THAT(basis.row_status,
                        ElementsAre(HighsBasisStatus::kUpper, HighsBasisStatus::kUpper, HighsBasisStatus::kUpper,
                                    HighsBasisStatus::kBasic));
        }

        // An alien basis whose sizes are not the model's is refused, and the basis HiGHS held is kept.
        TEST(HighsStartBehaviourTest, AnAlienBasisOfTheWrongSizeIsRefusedAndTheBasisKept)
        {
            Highs highs;
            make_solved_program(highs);
            HighsBasis basis = highs.getBasis();
            basis.alien = true;
            basis.col_status.pop_back();

            EXPECT_EQ(highs.setBasis(basis), HighsStatus::kError);

            EXPECT_TRUE(highs.getBasis().valid);
            EXPECT_EQ(highs.getBasis().col_status.size(), 4);
        }

        // An alien basis taken from a solve, set on a fresh copy of the model, is taken, and the run
        // from it takes no iteration.
        TEST(HighsStartBehaviourTest, AnAlienBasisFromASolveSetOnAFreshCopyNeedsNoIteration)
        {
            Highs solved;
            make_solved_program(solved);
            HighsBasis basis = solved.getBasis();
            basis.alien = true;
            Highs fresh;
            make_program(fresh);

            ASSERT_EQ(fresh.setBasis(basis), HighsStatus::kOk);

            EXPECT_TRUE(fresh.getBasis().valid);
            EXPECT_FALSE(fresh.getBasis().alien);
            ASSERT_EQ(fresh.run(), HighsStatus::kOk);
            EXPECT_EQ(fresh.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_EQ(fresh.getInfo().simplex_iteration_count, 0);
        }

        // An alien basis with too few basic variables is completed with the logicals of rows; one with
        // too many is cut to as many as there are rows; one that is singular has the dependent ones replaced. Each
        // is taken, as a valid basis of as many basic variables as rows, and none is refused.
        TEST(HighsStartBehaviourTest, AnAlienBasisIsRepairedToAsManyBasicVariablesAsRows)
        {
            // No basic variable; every one basic; and x, y, z with w, whose column is empty and so singular.
            const std::array<HighsBasis, 3> bases = {
                alien_basis({kLower, kLower, kLower, kLower}, {kLower, kLower, kLower, kLower}),
                alien_basis({kBasic, kBasic, kBasic, kBasic}, {kBasic, kBasic, kBasic, kBasic}),
                alien_basis({kBasic, kBasic, kBasic, kBasic}, {kLower, kLower, kLower, kLower}),
            };

            for (const HighsBasis& basis : bases)
            {
                Highs highs;
                make_program(highs);

                ASSERT_EQ(highs.setBasis(basis), HighsStatus::kOk);

                const HighsBasis& held = highs.getBasis();
                EXPECT_TRUE(held.valid);
                EXPECT_EQ(basic_count(held.col_status) + basic_count(held.row_status), 4);
                ASSERT_EQ(highs.run(), HighsStatus::kOk);
                EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            }
        }

        // The singular basis above has its empty column replaced: w is not basic once the basis is taken.
        TEST(HighsStartBehaviourTest, AnAlienBasisWithAnEmptyColumnBasicHasItReplaced)
        {
            Highs highs;
            make_program(highs);
            const HighsBasis basis = alien_basis({kBasic, kBasic, kBasic, kBasic}, {kLower, kLower, kLower, kLower});

            ASSERT_EQ(highs.setBasis(basis), HighsStatus::kOk);

            EXPECT_NE(highs.getBasis().col_status.at(3), kBasic);
        }

        // A basis that is no alien one is taken as it is where it is consistent, as many basic variables
        // as rows, and refused where it is not.
        TEST(HighsStartBehaviourTest, ABasisThatIsNoAlienOneIsRefusedWhereItsCountOfBasicVariablesIsWrong)
        {
            Highs highs;
            make_program(highs);
            HighsBasis basis = alien_basis({kBasic, kBasic, kBasic, kBasic}, {kLower, kLower, kLower, kBasic});
            basis.alien = false;

            EXPECT_EQ(highs.setBasis(basis), HighsStatus::kError);
        }

        // The nonbasic statuses of a basis set need not agree with the bounds: one that names a bound the variable
        // does not have, or that names none, `kNonbasic`, is settled by the run, which starts from the basis all the
        // same.
        TEST(HighsStartBehaviourTest, ANonbasicStatusThatNamesNoBoundOrTheWrongOneIsSettledByTheRun)
        {
            for (const HighsBasisStatus status : {kUpper, HighsBasisStatus::kNonbasic})
            {
                Highs highs;
                make_program(highs);
                const HighsBasis basis =
                    alien_basis({kBasic, kBasic, kBasic, status}, {kUpper, kUpper, kUpper, kBasic});

                ASSERT_EQ(highs.setBasis(basis), HighsStatus::kOk);

                ASSERT_EQ(highs.run(), HighsStatus::kOk);
                EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
                EXPECT_NEAR(highs.getInfo().objective_function_value, 10.4, kTolerance);
                EXPECT_EQ(highs.getInfo().simplex_iteration_count, 0);
            }
        }

        // Sets an alien basis on `highs`, a model of three columns and no row, and checks what HiGHS makes of it:
        // each basic status nonbasic, the others kept. HiGHS's path for an alien basis of a model with no row writes
        // these into its own basis without resizing it, so the size is asserted first, and nothing is written where
        // a later HiGHS left it short.
        void expect_alien_basis_of_no_row_taken(Highs& highs)
        {
            ASSERT_EQ(highs.getNumCol(), 3);
            ASSERT_EQ(highs.getNumRow(), 0);
            ASSERT_EQ(highs.getBasis().col_status.size(), 3);
            HighsBasis basis;
            basis.alien = true;
            basis.col_status = {kBasic, kUpper, kLower};

            ASSERT_EQ(highs.setBasis(basis), HighsStatus::kOk);

            EXPECT_TRUE(highs.getBasis().valid);
            EXPECT_THAT(highs.getBasis().col_status, ElementsAre(HighsBasisStatus::kNonbasic, kUpper, kLower));
        }

        // Every call that changes the count of columns ends in `returnFromHighs`, whose
        // `forceHighsSolutionBasisSize` sizes HiGHS's own basis to the columns: after `addCols`, after `deleteCols`
        // and after `passModel`, a model with no row holds a status per column, and takes an alien basis.
        TEST(HighsStartBehaviourTest, AModelWithNoRowHoldsAStatusPerColumnAfterAddsAndTakesAnAlienBasis)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int column = 0; column < 3; ++column)
            {
                ASSERT_EQ(highs.addCol(1.0, 0.0, 4.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }

            expect_alien_basis_of_no_row_taken(highs);
        }

        TEST(HighsStartBehaviourTest, AModelWithNoRowHoldsAStatusPerColumnAfterADeletionAndTakesAnAlienBasis)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int column = 0; column < 4; ++column)
            {
                ASSERT_EQ(highs.addCol(1.0, 0.0, 4.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            std::array<HighsInt, 4> mask = {0, 0, 1, 0};
            ASSERT_EQ(highs.deleteCols(mask.data()), HighsStatus::kOk);

            expect_alien_basis_of_no_row_taken(highs);
        }

        TEST(HighsStartBehaviourTest, AModelWithNoRowHoldsAStatusPerColumnAfterPassModelAndTakesAnAlienBasis)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            HighsLp lp;
            lp.num_col_ = 3;
            lp.col_cost_ = {1.0, -1.0, 0.0};
            lp.col_lower_ = {0.0, 0.0, 0.0};
            lp.col_upper_ = {4.0, 4.0, 4.0};
            lp.a_matrix_.start_ = {0, 0, 0, 0};
            ASSERT_EQ(highs.passModel(lp), HighsStatus::kOk);

            expect_alien_basis_of_no_row_taken(highs);
        }

        // A basis set after a start keeps the start: `setBasis` touches no point HiGHS holds, where `setSolution`
        // drops the basis.
        TEST(HighsStartBehaviourTest, ABasisSetAfterAStartKeepsTheStart)
        {
            Highs highs;
            make_program(highs);
            ASSERT_EQ(highs.setSolution(program_optimum()), HighsStatus::kOk);
            const HighsBasis basis = alien_basis({kBasic, kBasic, kBasic, kLower}, {kUpper, kUpper, kUpper, kBasic});

            ASSERT_EQ(highs.setBasis(basis), HighsStatus::kOk);

            EXPECT_TRUE(highs.getSolution().value_valid);
            EXPECT_TRUE(highs.getBasis().valid);
        }
    } // namespace
} // namespace hylix
