// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's search for an irreducible infeasible subsystem that `Model::compute_iis` rests on, each
// fact pinned by a test that calls HiGHS itself: what the light test finds alone; what each strategy adds; how HiGHS
// marks the bounds of a member and the status of its answer; when it finds a model feasible and when it finds
// nothing; what its time limit does; what it makes of a mixed-integer model; and what it leaves in the solver.
//
// The models are the hand models of the test library, handed to HiGHS through its own calls; nothing of the library's
// wrapper is used. Every search sets its own time limit, `iis_time_limit`, and every solve a time limit and a node
// limit, far above what its model needs. No strategy here is one HiGHS's own code stops at an assertion on: every
// strategy past the light test holds `kIisStrategyFromLp` or `kIisStrategyIrreducible`, and no mixed-integer model is
// reduced.

#include <string>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsIis.h"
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
        using ::testing::ElementsAre;
        using ::testing::IsEmpty;
        using testing::PlainModel;

        // A solver that holds `plain`, quiet and bounded, whose search for a subsystem follows `strategy` and stops
        // after ten seconds.
        void make(Highs& highs, const PlainModel& plain, const HighsInt strategy)
        {
            ASSERT_TRUE(testing::pass_plain(highs, plain));
            ASSERT_EQ(highs.setOptionValue("iis_strategy", strategy), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("iis_time_limit", 10.0), HighsStatus::kOk);
        }

        // What a search answered: HiGHS's status of the call and its record.
        struct Search
        {
            HighsStatus status;
            HighsIis iis;
        };

        // The search of `highs`, its matrix turned column-wise first. HiGHS forms the subsystem it found as a model of
        // column starts whatever the orientation of the model's matrix (`HighsIis::setLp`), and then checks it in that
        // orientation (`HighsIis::lpDataOk`): for a row-wise matrix it reads those starts as row starts, past their
        // end where the subsystem has more rows than columns. The library turns the matrix first, as here.
        Search search(Highs& highs)
        {
            EXPECT_EQ(highs.ensureColwise(), HighsStatus::kOk);
            Search found{
                .status = HighsStatus::kError,
                .iis = HighsIis(),
            };
            found.status = highs.getIis(found.iis);
            return found;
        }

        // A model of the hand models with a variable whose bounds cross and a row whose bounds cross besides:
        // `3 <= x <= 1`, `5 <= x + y <= 4`.
        PlainModel crossing_column_and_row()
        {
            PlainModel plain = testing::crossing_bounds().model;
            plain.rows[0].lower = 5.0;
            plain.rows[0].upper = 4.0;
            return plain;
        }

        // 2x = 1 with x an integer in [0, 1]: infeasible by its integrality alone, as x = 0.5 meets the relaxation.
        PlainModel integrality_infeasible()
        {
            return PlainModel{
                .maximise = false,
                .offset = 0.0,
                .columns = {{.cost = 1.0, .lower = 0.0, .upper = 1.0, .integer = true}},
                .rows = {{.entries = {{.variable = 0, .coefficient = 2.0}}, .lower = 1.0, .upper = 1.0}},
            };
        }

        TEST(HighsIisBehaviourTest, TheLightTestFindsAVariableWhoseBoundsCrossAndMarksTheModelInfeasible)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::crossing_bounds().model, kIisStrategyLight));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_TRUE(found.iis.valid_);
            EXPECT_EQ(found.iis.status_, kIisModelStatusIrreducible);
            EXPECT_THAT(found.iis.col_index_, ElementsAre(0));
            EXPECT_THAT(found.iis.col_bound_, ElementsAre(kIisBoundStatusBoxed));
            EXPECT_THAT(found.iis.row_index_, IsEmpty());
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
        }

        // A row whose greatest value within the variables' bounds lies below its lower bound: x <= 1 against x >= 2.
        TEST(HighsIisBehaviourTest, TheLightTestFindsARowItsVariablesBoundsCannotMeet)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::infeasible_program().model, kIisStrategyLight));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_EQ(found.iis.status_, kIisModelStatusIrreducible);
            EXPECT_THAT(found.iis.row_index_, ElementsAre(0));
            EXPECT_THAT(found.iis.row_bound_, ElementsAre(kIisBoundStatusLower));
            EXPECT_THAT(found.iis.col_index_, ElementsAre(0));
            EXPECT_THAT(found.iis.col_bound_, ElementsAre(kIisBoundStatusUpper));
            EXPECT_THAT(found.iis.col_status_, ElementsAre(kIisStatusInConflict));
        }

        TEST(HighsIisBehaviourTest, TheLightTestAloneFindsNothingInTwoRowsThatExcludeEachOther)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::conflicting_rows().model, kIisStrategyLight));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_TRUE(found.iis.valid_);
            EXPECT_EQ(found.iis.status_, kIisModelStatusUnknown);
            EXPECT_THAT(found.iis.col_index_, IsEmpty());
            EXPECT_THAT(found.iis.row_index_, IsEmpty());
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kNotset);
        }

        // From the elastic form HiGHS finds the rows and names every variable of them, each with the bounds it has,
        // as members that may be in conflict: a subsystem, not reduced.
        TEST(HighsIisBehaviourTest, TheElasticFormFindsTheRowsOfASubsystemItDoesNotReduce)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::conflicting_rows().model, kIisStrategyFromLp));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_EQ(found.iis.status_, kIisModelStatusReducible);
            EXPECT_THAT(found.iis.row_index_, ElementsAre(0, 1));
            EXPECT_THAT(found.iis.row_bound_, ElementsAre(kIisBoundStatusLower, kIisBoundStatusUpper));
            EXPECT_THAT(found.iis.col_index_, ElementsAre(0, 1));
            EXPECT_THAT(found.iis.col_bound_, ElementsAre(kIisBoundStatusLower, kIisBoundStatusLower));
            EXPECT_THAT(found.iis.row_status_, ElementsAre(kIisStatusMaybeInConflict, kIisStatusMaybeInConflict));
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
        }

        // Reduced, the bounds of x and y are not needed: each stays a member with neither bound, which HiGHS calls
        // free, beside the lower bound of r0 and the upper bound of r1.
        TEST(HighsIisBehaviourTest, TheReductionKeepsAVariableOfTheRowsWithNeitherBound)
        {
            const PlainModel plain = testing::conflicting_rows().model;
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, plain, kIisStrategyFromLp + kIisStrategyIrreducible));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_EQ(found.iis.status_, kIisModelStatusIrreducible);
            EXPECT_THAT(found.iis.row_index_, ElementsAre(0, 1));
            EXPECT_THAT(found.iis.row_bound_, ElementsAre(kIisBoundStatusLower, kIisBoundStatusUpper));
            EXPECT_THAT(found.iis.col_index_, ElementsAre(0, 1));
            EXPECT_THAT(found.iis.col_bound_, ElementsAre(kIisBoundStatusFree, kIisBoundStatusFree));
            EXPECT_THAT(found.iis.row_status_, ElementsAre(kIisStatusInConflict, kIisStatusInConflict));
            EXPECT_TRUE(testing::check_irreducible_infeasible(
                plain, {{.place = 0, .lower = true, .upper = false}, {.place = 1, .lower = false, .upper = true}}, {},
                {1.0, -1.0}, {{0.0, 0.0}, {4.0, 0.0}}, 1e-9));
        }

        TEST(HighsIisBehaviourTest, TheReductionAloneStartsFromEveryRow)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::conflicting_rows().model, kIisStrategyIrreducible));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_EQ(found.iis.status_, kIisModelStatusIrreducible);
            EXPECT_THAT(found.iis.row_index_, ElementsAre(0, 1));
        }

        TEST(HighsIisBehaviourTest, ColumnPriorityLooksAtTheVariablesFirst)
        {
            Highs rows_first;
            ASSERT_NO_FATAL_FAILURE(make(rows_first, crossing_column_and_row(), kIisStrategyLight));
            Highs columns_first;
            ASSERT_NO_FATAL_FAILURE(
                make(columns_first, crossing_column_and_row(), kIisStrategyFromLp + kIisStrategyColPriority));

            const Search by_rows = search(rows_first);
            const Search by_columns = search(columns_first);

            EXPECT_THAT(by_rows.iis.row_index_, ElementsAre(0));
            EXPECT_THAT(by_rows.iis.row_bound_, ElementsAre(kIisBoundStatusBoxed));
            EXPECT_THAT(by_rows.iis.col_index_, IsEmpty());
            EXPECT_THAT(by_columns.iis.col_index_, ElementsAre(0));
            EXPECT_THAT(by_columns.iis.row_index_, IsEmpty());
        }

        TEST(HighsIisBehaviourTest, AModelKnownOptimalIsFoundFeasibleWithNothingRun)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::program(ObjectiveSense::kMinimize).model, kIisStrategyLight));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            const HighsInt iterations = highs.getInfo().simplex_iteration_count;

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_TRUE(found.iis.valid_);
            EXPECT_EQ(found.iis.status_, kIisModelStatusFeasible);
            EXPECT_THAT(found.iis.col_index_, IsEmpty());
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_EQ(highs.getInfo().simplex_iteration_count, iterations);
            EXPECT_TRUE(highs.getBasis().valid);
        }

        // Past the light test, a model whose status says nothing is solved first: one found optimal is feasible;
        // under the light test alone the same model is found to have nothing.
        TEST(HighsIisBehaviourTest, AModelNotSolvedIsSolvedPastTheLightTestAndFoundFeasible)
        {
            Highs elastic;
            ASSERT_NO_FATAL_FAILURE(
                make(elastic, testing::program(ObjectiveSense::kMinimize).model, kIisStrategyFromLp));
            Highs light;
            ASSERT_NO_FATAL_FAILURE(make(light, testing::program(ObjectiveSense::kMinimize).model, kIisStrategyLight));

            const Search past_light = search(elastic);
            const Search by_light = search(light);

            EXPECT_EQ(past_light.status, HighsStatus::kOk);
            EXPECT_EQ(past_light.iis.status_, kIisModelStatusFeasible);
            EXPECT_EQ(elastic.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_EQ(by_light.status, HighsStatus::kOk);
            EXPECT_EQ(by_light.iis.status_, kIisModelStatusUnknown);
        }

        // The search sets the run's time limit to its own and solves first; at 0 that solve stops at once, and the
        // search answers an error. The settings are its own again after.
        TEST(HighsIisBehaviourTest, ASearchThatRunsOutOfItsTimeAnswersAnErrorWithItsStatus)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::conflicting_rows().model, kIisStrategyFromLp));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("iis_time_limit", 0.0), HighsStatus::kOk);

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kError);
            EXPECT_FALSE(found.iis.valid_);
            EXPECT_EQ(found.iis.status_, kIisModelStatusTimeLimit);
            double time_limit = 0.0;
            ASSERT_EQ(highs.getOptionValue("time_limit", time_limit), HighsStatus::kOk);
            EXPECT_EQ(time_limit, 10.0);
        }

        // The elastic form is solved by adding columns to the model and removing them after; the costs, the bounds
        // and the counts are the model's again, but the basis is dropped, and the point HiGHS holds is the elastic
        // form's.
        TEST(HighsIisBehaviourTest, TheElasticFormLeavesTheModelAsItWasButDropsTheBasis)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, testing::conflicting_rows().model, kIisStrategyFromLp));
            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            search(highs);

            EXPECT_EQ(highs.getNumCol(), 2);
            EXPECT_EQ(highs.getNumRow(), 2);
            EXPECT_THAT(highs.getLp().col_cost_, ElementsAre(1.0, 1.0));
            EXPECT_THAT(highs.getLp().col_lower_, ElementsAre(0.0, 0.0));
            EXPECT_THAT(highs.getLp().row_lower_, ElementsAre(4.0, -kHighsInf));
            EXPECT_FALSE(highs.getBasis().valid);
            EXPECT_TRUE(highs.getSolution().value_valid);
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
        }

        // HiGHS judges the elastic form of a mixed-integer model as its relaxation where asked: a model infeasible
        // by its integrality alone then has a feasible elastic form, and HiGHS answers feasible, though the model's
        // status stays infeasible.
        TEST(HighsIisBehaviourTest, TheRelaxationOfAModelInfeasibleByItsIntegralityIsFoundFeasible)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, integrality_infeasible(), kIisStrategyFromLp + kIisStrategyRelaxation));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_EQ(found.iis.status_, kIisModelStatusFeasible);
            EXPECT_THAT(found.iis.row_index_, IsEmpty());
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
        }

        // Without the relaxation the elastic form of a mixed-integer model is solved as one, and finds the row; but
        // HiGHS proves the subsystem it found on its continuous form, which is feasible, and drops it.
        TEST(HighsIisBehaviourTest, ASubsystemOfAMixedIntegerModelIsProvedOnItsRelaxationAndDropped)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, integrality_infeasible(), kIisStrategyFromLp));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kWarning);
            EXPECT_FALSE(found.iis.valid_);
            EXPECT_EQ(found.iis.status_, kIisModelStatusUnknown);
        }

        TEST(HighsIisBehaviourTest, TheLightTestOfAMixedIntegerModelReadsItsBoundsAlone)
        {
            Highs highs;
            ASSERT_NO_FATAL_FAILURE(make(highs, integrality_infeasible(), kIisStrategyLight));

            const Search found = search(highs);

            EXPECT_EQ(found.status, HighsStatus::kOk);
            EXPECT_EQ(found.iis.status_, kIisModelStatusUnknown);
            EXPECT_THAT(found.iis.row_index_, IsEmpty());
        }
    } // namespace
} // namespace hylix
