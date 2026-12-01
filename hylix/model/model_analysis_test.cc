// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What a run leaves besides its point: the rays of a model with no optimum, each held to its certificate from the
// model's data alone; the ranging of an optimal basis, worked by hand; and the irreducible infeasible subsystem of an
// infeasible model, held to a certificate of infeasibility and irreducibility, under each strategy, with its time
// limit, for a feasible model and a mixed-integer one; and what each call ends. Each test runs on a fresh model and on
// one that added and removed elements first (`testing::ModelHistory`), and each translation from HiGHS's positions to
// ids is tested besides on a model whose removed elements lie between the live ones, with ids written by hand.
//
// Every model is a hand model on two threads, bounded by a time limit of ten seconds and ten thousand nodes; every
// search for a subsystem by its own time limit of ten seconds.

#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/handle.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/element_handle.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/method.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"
#include "hylix/solve/settings/iis.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/stop_conditions.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/certificate.h"
#include "hylix/testing/hand_models.h"
#include "hylix/testing/model_history.h"
#include "hylix/testing/threadsafe_death_tests.h"

namespace hylix
{
    namespace
    {
        using testing::BuiltModel;
        using testing::PlainMember;
        using testing::PlainModel;

        // The tests of what a run leaves, run once per history.
        using ModelAnalysisTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelAnalysisTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        // How far a value read back may lie from the one worked by hand, and the tolerance of a certificate.
        constexpr double kTolerance = 1e-7;

        // The outcome of a solve of `model`, which must not be refused.
        Outcome outcome_of(Model& model)
        {
            std::expected<SolveResult, SolveError> result = model.solve();
            EXPECT_TRUE(result.has_value());
            return result.has_value() ? result->outcome : Outcome(Infeasible{});
        }

        // The value of each element of `handles` in `ray`, in their order.
        template<typename H>
            requires(ElementHandle<H>)
        std::vector<double> values_of(const Ray<H>& ray, const std::vector<H>& handles)
        {
            std::vector<double> values;
            values.reserve(handles.size());
            for (const H handle : handles)
            {
                values.push_back(ray[handle]);
            }
            return values;
        }

        // `plain` built on a model that lived through `history`, quiet and bounded, its search for a subsystem bounded
        // by ten seconds and following `strategy`.
        BuiltModel built_for_iis(const PlainModel& plain, const testing::ModelHistory history,
                                 const Flags<IisStrategy> strategy)
        {
            BuiltModel built = testing::build(plain, history);
            built.model.set(IisSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            built.model.set(IisSettings::kStrategy, strategy);
            return built;
        }

        // The subsystem `iis` of `built` as the members of a plain model, by the places of `built`.
        struct PlainSubsystem
        {
            std::vector<PlainMember> rows;
            std::vector<PlainMember> columns;
        };

        // The member at `place` of a plain model, keeping the bounds `bound` names.
        PlainMember member_at(const std::size_t place, const IisBound bound)
        {
            return PlainMember{
                .place = place,
                .lower = bound == IisBound::kLower || bound == IisBound::kBoth,
                .upper = bound == IisBound::kUpper || bound == IisBound::kBoth,
            };
        }

        // The place of the element of the id `id` among `handles`, which must hold it.
        template<typename H>
            requires(ElementHandle<H>)
        std::size_t place_of(const std::vector<H>& handles, const IdOf<H> id)
        {
            for (std::size_t place = 0; place < handles.size(); ++place)
            {
                if (id_of(handles[place]) == id)
                {
                    return place;
                }
            }
            ADD_FAILURE() << "the subsystem names " << id << ", which is none of the model's";
            return handles.size();
        }

        PlainSubsystem plain_subsystem(const Iis& iis, const BuiltModel& built)
        {
            PlainSubsystem subsystem;
            for (const IisMember<ConstraintId>& member : iis.constraints())
            {
                subsystem.rows.push_back(member_at(place_of(built.constraints, member.handle), member.bound));
            }
            for (const IisMember<Variable>& member : iis.variables())
            {
                subsystem.columns.push_back(member_at(place_of(built.variables, member.handle.id()), member.bound));
            }
            return subsystem;
        }

        // The subsystem a search of `model` found, which must be one.
        std::optional<Iis> subsystem_of(Model& model)
        {
            std::expected<std::optional<Iis>, IisError> found = model.compute_iis();
            if (!found.has_value())
            {
                ADD_FAILURE() << "the search was refused: " << found.error();
                return std::nullopt;
            }
            if (!found->has_value())
            {
                ADD_FAILURE() << "the search found the model feasible";
                return std::nullopt;
            }
            return *std::move(found);
        }

        // The refusal of a search of `model`; absent where it answered.
        std::optional<IisError> refusal_of(Model& model)
        {
            const std::expected<std::optional<Iis>, IisError> found = model.compute_iis();
            if (found.has_value())
            {
                return std::nullopt;
            }
            return found.error();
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

        // `plain` built on a model that lived through `history`, quiet and bounded, solved without presolve by the
        // simplex method, which is how a run leaves a ray.
        BuiltModel built_for_rays(const PlainModel& plain, const testing::ModelHistory history)
        {
            BuiltModel built = testing::build(plain, history);
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(RunSettings::kMethod, Method::kSimplex);
            return built;
        }

        // x within [0, 1] and a constraint with no term that excludes 0: infeasible, and solved without the simplex
        // method, as HiGHS solves a model whose matrix holds no entry directly.
        PlainModel termless_row()
        {
            return PlainModel{
                .maximise = false,
                .offset = 0.0,
                .columns = {{.cost = 1.0, .lower = 0.0, .upper = 1.0, .integer = false}},
                .rows = {{.entries = {}, .lower = 2.0, .upper = testing::kNoBound}},
            };
        }

        TEST_P(ModelAnalysisTest, ADualRayLeftByASolveWithoutPresolveProvesTheModelInfeasible)
        {
            const PlainModel plain = testing::conflicting_rows().model;
            BuiltModel built = built_for_rays(plain, GetParam());
            ASSERT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));

            const std::optional<DualRay> ray = built.model.dual_ray();

            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            const std::vector<double> values = values_of(*ray, built.constraints);
            EXPECT_TRUE(testing::check_dual_ray(plain, values, kTolerance));
            EXPECT_NEAR(values[0], 1.0, kTolerance);
            EXPECT_NEAR(values[1], -1.0, kTolerance);
        }

        // The signs are those of a minimised model's duals whatever the sense: 1 on the lower bound of r0 and -1 on the
        // upper bound of r1, worked by hand as for the minimised model.
        TEST_P(ModelAnalysisTest, TheSignsOfADualRayOfAMaximisedModelAreThoseOfAMinimisedOne)
        {
            PlainModel plain = testing::conflicting_rows().model;
            plain.maximise = true;
            BuiltModel built = built_for_rays(plain, GetParam());
            ASSERT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));

            const std::optional<DualRay> ray = built.model.dual_ray();

            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            EXPECT_NEAR((*ray)[built.constraints[0]], 1.0, kTolerance);
            EXPECT_NEAR((*ray)[built.constraints[1]], -1.0, kTolerance);
        }

        TEST_P(ModelAnalysisTest, APrimalRayLeftByASolveWithoutPresolveImprovesTheObjectiveWithoutEnd)
        {
            const PlainModel plain = testing::unbounded_program().model;
            BuiltModel built = built_for_rays(plain, GetParam());
            ASSERT_TRUE(std::holds_alternative<Unbounded>(outcome_of(built.model)));

            const std::optional<PrimalRay> ray = built.model.primal_ray();

            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            EXPECT_TRUE(testing::check_primal_ray(plain, values_of(*ray, built.variables), kTolerance));
            EXPECT_NEAR((*ray)[built.variables[0]], 1.0, kTolerance);
            EXPECT_NEAR((*ray)[built.variables[1]], 1.0, kTolerance);
        }

        TEST_P(ModelAnalysisTest, ARayHoldsTheLiveElementsAloneInTheOrderOfTheirIds)
        {
            BuiltModel built = built_for_rays(testing::conflicting_rows().model, GetParam());
            outcome_of(built.model);

            const std::optional<DualRay> ray = built.model.dual_ray();

            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            EXPECT_EQ(ray->size(), 2U);
            std::vector<ConstraintId> walked;
            for (const RayEntry<ConstraintId> entry : ray->entries())
            {
                walked.push_back(entry.handle);
            }
            EXPECT_EQ(walked, (std::vector<ConstraintId>{constraint_id(0), constraint_id(1)}));
            EXPECT_EQ((*ray->entries().begin()).value, (*ray)[constraint_id(0)]);
            if (constraints_before() > 0)
            {
                EXPECT_FALSE(ray->has_value(ConstraintId{0}));
            }
        }

        // A ray is the caller's own: a constraint added after it has no value in it, one removed after keeps its
        // value, and a solve after it leaves its values.
        TEST_P(ModelAnalysisTest, ARayIsOwnedAndCoversTheModelAsItStoodWhenMade)
        {
            BuiltModel built = built_for_rays(testing::conflicting_rows().model, GetParam());
            outcome_of(built.model);
            const std::optional<DualRay> ray = built.model.dual_ray();
            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            const double first = (*ray)[built.constraints[0]];

            const ConstraintId later = built.model.add_constraint(built.variables[0] <= 1);
            built.model.remove(built.constraints[1]);
            outcome_of(built.model);

            EXPECT_FALSE(ray->has_value(later));
            EXPECT_TRUE(ray->has_value(built.constraints[1]));
            EXPECT_EQ((*ray)[built.constraints[0]], first);
        }

        // Presolve finds the model infeasible before the simplex method runs, so no ray is recorded; asking solves
        // nothing and changes nothing of the model or its settings, and asking again gives the same.
        TEST_P(ModelAnalysisTest, NoRayIsLeftWherePresolveFoundTheModelInfeasibleAndAskingChangesNothing)
        {
            BuiltModel built = testing::build(testing::infeasible_program().model, GetParam());
            ASSERT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));
            const bool had_basis = built.model.current_basis().has_value();

            EXPECT_FALSE(built.model.dual_ray().has_value());
            EXPECT_FALSE(built.model.primal_ray().has_value());

            EXPECT_FALSE(built.model.dual_ray().has_value());
            EXPECT_EQ(built.model.get(RunSettings::kPresolve), OnOffChoose::kChoose);
            EXPECT_EQ(built.model.objective_coefficient(built.variables[0]), 1.0);
            EXPECT_EQ(built.model.bounds(built.variables[0]), Bounds::between(0.0, 1.0));
            EXPECT_EQ(built.model.current_basis().has_value(), had_basis);
            EXPECT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));
        }

        // A run leaves the solution of an optimal solve as it was: asking for a ray reads only a record.
        TEST_P(ModelAnalysisTest, AnOptimalModelHasNoRayAndKeepsItsSolution)
        {
            BuiltModel built = built_for_rays(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            const Outcome outcome = outcome_of(built.model);
            const Optimal* const optimal = std::get_if<Optimal>(&outcome);
            ASSERT_NE(optimal, nullptr);

            EXPECT_FALSE(built.model.dual_ray().has_value());
            EXPECT_FALSE(built.model.primal_ray().has_value());

            EXPECT_NEAR(optimal->solution[built.variables[0]], 3.0, kTolerance);
            EXPECT_NEAR(optimal->solution.objective(), 17.0, kTolerance);
        }

        TEST_P(ModelAnalysisTest, NoRayIsLeftBeforeASolve)
        {
            BuiltModel built = built_for_rays(testing::conflicting_rows().model, GetParam());

            EXPECT_FALSE(built.model.dual_ray().has_value());
            EXPECT_FALSE(built.model.primal_ray().has_value());
        }

        // An edit drops the ray HiGHS recorded; a solve after it records one again.
        TEST_P(ModelAnalysisTest, AnEditDropsTheRayAndASolveLeavesOneAgain)
        {
            BuiltModel built = built_for_rays(testing::conflicting_rows().model, GetParam());
            ASSERT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));
            ASSERT_TRUE(built.model.dual_ray().has_value());

            built.model.set_bounds(built.variables[0], Bounds::between(0.0, 9.0));

            EXPECT_FALSE(built.model.dual_ray().has_value());
            ASSERT_TRUE(std::holds_alternative<Infeasible>(outcome_of(built.model)));
            EXPECT_TRUE(built.model.dual_ray().has_value());
        }

        TEST_P(ModelAnalysisTest, AnInfeasibleModelHasNoPrimalRayAndAnUnboundedOneNoDualRay)
        {
            BuiltModel infeasible = built_for_rays(testing::conflicting_rows().model, GetParam());
            outcome_of(infeasible.model);
            BuiltModel unbounded = built_for_rays(testing::unbounded_program().model, GetParam());
            outcome_of(unbounded.model);

            EXPECT_FALSE(infeasible.model.primal_ray().has_value());
            EXPECT_FALSE(unbounded.model.dual_ray().has_value());
        }

        // Each of these is infeasible or unbounded without a run of the simplex method, which alone leaves a ray: a
        // pair of bounds that crosses, a constraint with no term, a model with no constraint, a model with no
        // variable. Asked with an array, HiGHS would solve each and assert that a factor followed.
        TEST_P(ModelAnalysisTest, AModelTheSimplexMethodDoesNotSolveHasNoRay)
        {
            PlainModel no_row = testing::unbounded_program().model;
            no_row.rows.clear();
            std::vector<BuiltModel> models;
            models.push_back(built_for_rays(testing::crossing_bounds().model, GetParam()));
            models.push_back(built_for_rays(termless_row(), GetParam()));
            models.push_back(built_for_rays(no_row, GetParam()));
            models.push_back(built_for_rays(testing::empty_infeasible().model, GetParam()));

            for (BuiltModel& built : models)
            {
                ASSERT_FALSE(is_optimal(outcome_of(built.model)));

                EXPECT_FALSE(built.model.dual_ray().has_value());
                EXPECT_FALSE(built.model.primal_ray().has_value());
            }
        }

        // A tree search keeps its relaxations to itself; a run of the relaxation alone leaves the ray of the
        // relaxation.
        TEST_P(ModelAnalysisTest, AMixedIntegerModelLeavesARayOnlyWhereItsRelaxationIsSolved)
        {
            PlainModel relaxation_infeasible = testing::conflicting_rows().model;
            relaxation_infeasible.columns[0].integer = true;
            BuiltModel searched = built_for_rays(relaxation_infeasible, GetParam());
            outcome_of(searched.model);
            BuiltModel relaxed = built_for_rays(relaxation_infeasible, GetParam());
            relaxed.model.set(RunSettings::kSolveRelaxation, true);
            ASSERT_TRUE(std::holds_alternative<Infeasible>(outcome_of(relaxed.model)));

            const std::optional<DualRay> ray = relaxed.model.dual_ray();

            EXPECT_FALSE(searched.model.dual_ray().has_value());
            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            EXPECT_TRUE(
                testing::check_dual_ray(relaxation_infeasible, values_of(*ray, relaxed.constraints), kTolerance));
        }

        // The program of the hand models, minimised, with the objective's constant 10: x = 3, y = 1, z = 0, w = 2 at
        // 17. The ends are those `highs_ranging_behaviour_test.cc` works by hand, each objective 10 higher.
        TEST_P(ModelAnalysisTest, TheRangingOfAnOptimalBasisHoldsEachEndWorkedByHand)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            ASSERT_TRUE(is_optimal(outcome_of(built.model)));
            const Variable x = built.variables[0];
            const Variable y = built.variables[1];
            const Variable z = built.variables[2];
            const Variable w = built.variables[3];
            const ConstraintId r0 = built.constraints[0];
            const ConstraintId r1 = built.constraints[1];

            const std::optional<Ranging> ranging = built.model.ranging();

            if (!ranging.has_value())
            {
                FAIL() << "`ranging` should be present";
            }
            const std::optional<RangingEnd> x_up = (*ranging)[x].cost.up;
            if (!x_up.has_value())
            {
                FAIL() << "`x_up` should be present";
            }
            EXPECT_NEAR(x_up->value, 3.0, kTolerance);
            EXPECT_NEAR(x_up->objective, 20.0, kTolerance);
            EXPECT_EQ(x_up->entering, std::optional<BasisElement>(r1));
            EXPECT_EQ(x_up->leaving, std::optional<BasisElement>(x.id()));
            const std::optional<RangingEnd> x_down = (*ranging)[x].cost.down;
            if (!x_down.has_value())
            {
                FAIL() << "`x_down` should be present";
            }
            EXPECT_NEAR(x_down->value, -3.0, kTolerance);
            EXPECT_EQ(x_down->entering, std::optional<BasisElement>(r0));
            EXPECT_FALSE((*ranging)[y].cost.up.has_value());
            const std::optional<RangingEnd> y_down = (*ranging)[y].cost.down;
            if (!y_down.has_value())
            {
                FAIL() << "`y_down` should be present";
            }
            EXPECT_NEAR(y_down->objective, 16.0, kTolerance);
            const std::optional<RangingEnd> z_down = (*ranging)[z].cost.down;
            if (!z_down.has_value())
            {
                FAIL() << "`z_down` should be present";
            }
            EXPECT_NEAR(z_down->value, 0.0, kTolerance);
            EXPECT_EQ(z_down->entering, std::optional<BasisElement>(z.id()));
            EXPECT_FALSE(z_down->leaving.has_value());
            EXPECT_FALSE((*ranging)[z].cost.up.has_value());
            EXPECT_FALSE((*ranging)[w].cost.down.has_value());
            const std::optional<RangingEnd> w_down = (*ranging)[w].bound.down;
            if (!w_down.has_value())
            {
                FAIL() << "`w_down` should be present";
            }
            EXPECT_NEAR(w_down->value, 0.0, kTolerance);
            EXPECT_NEAR(w_down->objective, 19.0, kTolerance);
            EXPECT_EQ(w_down->entering, std::optional<BasisElement>(w.id()));
            EXPECT_EQ(w_down->leaving, std::optional<BasisElement>(w.id()));
            const std::optional<RangingEnd> r1_up = (*ranging)[r1].bound.up;
            if (!r1_up.has_value())
            {
                FAIL() << "`r1_up` should be present";
            }
            EXPECT_NEAR(r1_up->value, 4.0, kTolerance);
            EXPECT_NEAR(r1_up->objective, 16.0, kTolerance);
            EXPECT_EQ(r1_up->leaving, std::optional<BasisElement>(y.id()));
            const std::optional<RangingEnd> r0_up = (*ranging)[r0].bound.up;
            if (!r0_up.has_value())
            {
                FAIL() << "`r0_up` should be present";
            }
            EXPECT_NEAR(r0_up->value, 8.0, kTolerance);
            EXPECT_NEAR(r0_up->objective, 27.0, kTolerance);
            EXPECT_EQ(r0_up->leaving, std::optional<BasisElement>(x.id()));
        }

        TEST_P(ModelAnalysisTest, TheRangingWalksTheLiveElementsInTheOrderTheyStood)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            ASSERT_TRUE(is_optimal(outcome_of(built.model)));

            const std::optional<Ranging> ranging = built.model.ranging();

            if (!ranging.has_value())
            {
                FAIL() << "`ranging` should be present";
            }
            std::vector<VariableId> variables;
            for (const RangingEntry<Variable> entry : ranging->variables())
            {
                variables.push_back(entry.handle.id());
            }
            EXPECT_EQ(variables,
                      (std::vector<VariableId>{variable_id(0), variable_id(1), variable_id(2), variable_id(3)}));
            ASSERT_EQ(ranging->constraints().size(), 2U);
            EXPECT_EQ(ranging->constraints()[1].handle, constraint_id(1));
            EXPECT_FALSE(ranging->has_ranging(Variable(VariableId{variables_before() + 7})));
            if (variables_before() > 0)
            {
                EXPECT_FALSE(ranging->has_ranging(Variable(VariableId{0})));
            }
        }

        TEST_P(ModelAnalysisTest, ThereIsNoRangingBeforeASolveOrAfterAnEdit)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());

            EXPECT_FALSE(built.model.ranging().has_value());
            ASSERT_TRUE(is_optimal(outcome_of(built.model)));
            built.model.set_bounds(built.variables[2], Bounds::between(0.0, 4.0));
            EXPECT_FALSE(built.model.ranging().has_value());
        }

        // A basis set after an optimal solve keeps HiGHS's optimal status but drops the invert the ranging reads.
        TEST_P(ModelAnalysisTest, ThereIsNoRangingAfterABasisIsSet)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            ASSERT_TRUE(is_optimal(outcome_of(built.model)));
            const std::optional<Basis> basis = built.model.current_basis();
            if (!basis.has_value())
            {
                FAIL() << "`basis` should be present";
            }

            ASSERT_TRUE(built.model.set_basis(*basis).has_value());

            EXPECT_FALSE(built.model.ranging().has_value());
        }

        // Without presolve the barrier method leaves HiGHS the simplex method's factor and values of an earlier run
        // beside the basis of its crossover, from which HiGHS would compute a ranging of the earlier point
        // (`highs_ranging_behaviour_test.cc`). The library asks for none after a run of the barrier method.
        TEST_P(ModelAnalysisTest, ThereIsNoRangingAfterARunOfTheBarrierMethod)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            ASSERT_TRUE(is_optimal(outcome_of(built.model)));
            built.model.set_bounds(built.constraints[0], Bounds::at_least(6.0));
            built.model.set(RunSettings::kMethod, Method::kBarrier);

            ASSERT_TRUE(is_optimal(outcome_of(built.model)));
            EXPECT_TRUE(built.model.current_basis().has_value());

            EXPECT_FALSE(built.model.ranging().has_value());
        }

        TEST_P(ModelAnalysisTest, AMixedIntegerModelHasNoRanging)
        {
            BuiltModel built = testing::build(testing::knapsack().model, GetParam());
            ASSERT_TRUE(is_optimal(outcome_of(built.model)));

            EXPECT_FALSE(built.model.ranging().has_value());
        }

        // The ranging reads the matrix column-wise: one taken where a row-wise view turned it gives the same ends.
        TEST_P(ModelAnalysisTest, TheRangingAfterARowwiseViewIsTheSame)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            ASSERT_TRUE(is_optimal(outcome_of(built.model)));
            EXPECT_EQ(built.model.rowwise().rows().size(), 2U);

            const std::optional<Ranging> ranging = built.model.ranging();

            if (!ranging.has_value())
            {
                FAIL() << "`ranging` should be present";
            }
            const std::optional<RangingEnd> x_up = (*ranging)[built.variables[0]].cost.up;
            if (!x_up.has_value())
            {
                FAIL() << "`x_up` should be present";
            }
            EXPECT_NEAR(x_up->value, 3.0, kTolerance);
        }

        // The two rows exclude each other whatever x and y are: the subsystem is the lower bound of r0 and the upper
        // bound of r1, and no bound of x or y, which are no members.
        TEST_P(ModelAnalysisTest, TheSubsystemOfTwoRowsThatExcludeEachOtherIsIrreducible)
        {
            const PlainModel plain = testing::conflicting_rows().model;
            BuiltModel built =
                built_for_iis(plain, GetParam(), Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kIrreducible});

            const std::optional<Iis> iis = subsystem_of(built.model);

            if (!iis.has_value())
            {
                FAIL() << "`iis` should be present";
            }
            EXPECT_EQ(iis->reduction(), IisReduction::kIrreducible);
            ASSERT_EQ(iis->constraints().size(), 2U);
            EXPECT_EQ(iis->constraints()[0].handle, constraint_id(0));
            EXPECT_EQ(iis->constraints()[0].bound, IisBound::kLower);
            EXPECT_EQ(iis->constraints()[1].handle, constraint_id(1));
            EXPECT_EQ(iis->constraints()[1].bound, IisBound::kUpper);
            EXPECT_TRUE(iis->variables().empty());
            EXPECT_FALSE(iis->bound(built.variables[0]).has_value());
            const PlainSubsystem subsystem = plain_subsystem(*iis, built);
            EXPECT_TRUE(testing::check_irreducible_infeasible(plain, subsystem.rows, subsystem.columns, {1.0, -1.0},
                                                              {{0.0, 0.0}, {4.0, 0.0}}, kTolerance));
        }

        // x <= 1 against x >= 2, found by the light test alone, the default.
        TEST_P(ModelAnalysisTest, TheSubsystemOfARowAgainstABoundIsFoundByTheLightTest)
        {
            const PlainModel plain = testing::infeasible_program().model;
            BuiltModel built = built_for_iis(plain, GetParam(), Flags<IisStrategy>{});

            const std::optional<Iis> iis = subsystem_of(built.model);

            if (!iis.has_value())
            {
                FAIL() << "`iis` should be present";
            }
            EXPECT_EQ(iis->reduction(), IisReduction::kIrreducible);
            EXPECT_EQ(iis->bound(built.constraints[0]), std::optional<IisBound>(IisBound::kLower));
            EXPECT_EQ(iis->bound(built.variables[0]), std::optional<IisBound>(IisBound::kUpper));
            const PlainSubsystem subsystem = plain_subsystem(*iis, built);
            // Without the lower bound of the row x = 0 is within; without the upper bound of x, x = 2.
            EXPECT_TRUE(testing::check_irreducible_infeasible(plain, subsystem.rows, subsystem.columns, {1.0},
                                                              {{0.0}, {2.0}}, kTolerance));
        }

        TEST_P(ModelAnalysisTest, TheSubsystemOfTwoBoundsOfOneVariableIsThoseBounds)
        {
            const PlainModel plain = testing::crossing_bounds().model;
            BuiltModel built = built_for_iis(plain, GetParam(), Flags<IisStrategy>{});

            const std::optional<Iis> iis = subsystem_of(built.model);

            if (!iis.has_value())
            {
                FAIL() << "`iis` should be present";
            }
            EXPECT_TRUE(iis->constraints().empty());
            ASSERT_EQ(iis->variables().size(), 1U);
            EXPECT_EQ(iis->variables()[0].handle.id(), variable_id(0));
            EXPECT_EQ(iis->variables()[0].bound, IisBound::kBoth);
            const PlainSubsystem subsystem = plain_subsystem(*iis, built);
            EXPECT_TRUE(testing::check_irreducible_infeasible(plain, subsystem.rows, subsystem.columns, {},
                                                              {{1.0, 0.0}, {3.0, 0.0}}, kTolerance));
        }

        TEST_P(ModelAnalysisTest, TheLightTestAloneFindsNothingInTwoRowsThatExcludeEachOther)
        {
            BuiltModel built = built_for_iis(testing::conflicting_rows().model, GetParam(), Flags<IisStrategy>{});

            EXPECT_EQ(refusal_of(built.model), std::optional<IisError>(IisError::kNoneFound));
        }

        // The elastic form alone finds the rows and names their variables with every bound they have, unreduced.
        TEST_P(ModelAnalysisTest, TheElasticFormAloneFindsASubsystemItDoesNotReduce)
        {
            const PlainModel plain = testing::conflicting_rows().model;
            BuiltModel built = built_for_iis(plain, GetParam(), Flags<IisStrategy>{IisStrategy::kFromLp});

            const std::optional<Iis> iis = subsystem_of(built.model);

            if (!iis.has_value())
            {
                FAIL() << "`iis` should be present";
            }
            EXPECT_EQ(iis->reduction(), IisReduction::kNotReduced);
            EXPECT_EQ(iis->bound(built.constraints[0]), std::optional<IisBound>(IisBound::kLower));
            EXPECT_EQ(iis->bound(built.constraints[1]), std::optional<IisBound>(IisBound::kUpper));
            EXPECT_EQ(iis->bound(built.variables[1]), std::optional<IisBound>(IisBound::kLower));
            const PlainSubsystem subsystem = plain_subsystem(*iis, built);
            EXPECT_TRUE(testing::check_dual_ray(testing::subsystem_of(plain, subsystem.rows, subsystem.columns),
                                                {1.0, -1.0}, kTolerance));
        }

        TEST_P(ModelAnalysisTest, TheReductionAloneStartsFromEveryConstraint)
        {
            BuiltModel built = built_for_iis(testing::conflicting_rows().model, GetParam(),
                                             Flags<IisStrategy>{IisStrategy::kIrreducible});

            const std::optional<Iis> iis = subsystem_of(built.model);

            if (!iis.has_value())
            {
                FAIL() << "`iis` should be present";
            }
            EXPECT_EQ(iis->reduction(), IisReduction::kIrreducible);
            EXPECT_EQ(iis->constraints().size(), 2U);
        }

        // A variable whose bounds cross, beside a row whose bounds cross: rows first by default, the variable first
        // with column priority.
        TEST_P(ModelAnalysisTest, ColumnPriorityFindsTheVariableFirst)
        {
            PlainModel plain = testing::crossing_bounds().model;
            plain.rows[0].lower = 5.0;
            plain.rows[0].upper = 4.0;
            BuiltModel rows_first = built_for_iis(plain, GetParam(), Flags<IisStrategy>{});
            BuiltModel columns_first = built_for_iis(
                plain, GetParam(), Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kColumnPriority});

            const std::optional<Iis> by_rows = subsystem_of(rows_first.model);
            const std::optional<Iis> by_columns = subsystem_of(columns_first.model);

            if (!by_rows.has_value() || !by_columns.has_value())
            {
                FAIL() << "`by_rows` and `by_columns` should be present";
            }
            EXPECT_EQ(by_rows->bound(rows_first.constraints[0]), std::optional<IisBound>(IisBound::kBoth));
            EXPECT_TRUE(by_rows->variables().empty());
            EXPECT_EQ(by_columns->bound(columns_first.variables[0]), std::optional<IisBound>(IisBound::kBoth));
            EXPECT_TRUE(by_columns->constraints().empty());
        }

        // A feasible model has no subsystem, which is an answer: once known optimal, under any strategy; not solved,
        // where the strategy goes past the light test, which then solves it.
        TEST_P(ModelAnalysisTest, AFeasibleModelHasNoSubsystem)
        {
            BuiltModel solved =
                built_for_iis(testing::program(ObjectiveSense::kMinimize).model, GetParam(), Flags<IisStrategy>{});
            ASSERT_TRUE(is_optimal(outcome_of(solved.model)));
            BuiltModel unsolved = built_for_iis(testing::program(ObjectiveSense::kMinimize).model, GetParam(),
                                                Flags<IisStrategy>{IisStrategy::kFromLp});
            BuiltModel light =
                built_for_iis(testing::program(ObjectiveSense::kMinimize).model, GetParam(), Flags<IisStrategy>{});

            const std::expected<std::optional<Iis>, IisError> known = solved.model.compute_iis();
            const std::expected<std::optional<Iis>, IisError> found = unsolved.model.compute_iis();

            if (!known.has_value())
            {
                FAIL() << "`known` should be present";
            }
            EXPECT_FALSE(known->has_value());
            if (!found.has_value())
            {
                FAIL() << "`found` should be present";
            }
            EXPECT_FALSE(found->has_value());
            EXPECT_EQ(refusal_of(light.model), std::optional<IisError>(IisError::kNoneFound));
        }

        // HiGHS's own code takes these for feasible: a continuous model with no constraint and no crossing bounds,
        // whose only infeasibility would be a variable's crossing bounds, and a model with no variable whose rows admit
        // 0, each of whose rows the light test reads. They are answered as feasible under every strategy.
        TEST_P(ModelAnalysisTest, AModelHighsTakesForFeasibleIsFeasibleUnderEveryStrategy)
        {
            PlainModel no_row = testing::program(ObjectiveSense::kMinimize).model;
            no_row.rows.clear();
            const std::array<Flags<IisStrategy>, 3> strategies = {
                Flags<IisStrategy>{},
                Flags<IisStrategy>{IisStrategy::kFromLp},
                Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kIrreducible},
            };
            for (const Flags<IisStrategy> strategy : strategies)
            {
                BuiltModel unconstrained = built_for_iis(no_row, GetParam(), strategy);
                BuiltModel empty = built_for_iis(testing::empty_feasible().model, GetParam(), strategy);
                outcome_of(empty.model);

                const std::expected<std::optional<Iis>, IisError> first = unconstrained.model.compute_iis();
                const std::expected<std::optional<Iis>, IisError> second = empty.model.compute_iis();

                ASSERT_TRUE(first.has_value()) << strategy << ": " << first.error();
                EXPECT_FALSE(first->has_value()) << strategy;
                ASSERT_TRUE(second.has_value()) << strategy << ": " << second.error();
                EXPECT_FALSE(second->has_value()) << strategy;
            }
        }

        // HiGHS's reduction marks a constraint with neither bound dropped, and where it stops early it hands back every
        // constraint and stops at an assertion of its own: the library refuses the reduction of such a model, whatever
        // else the strategy holds, and the same model without the constraint reduces.
        TEST_P(ModelAnalysisTest, TheReductionOfAModelWithAFreeConstraintIsRefused)
        {
            BuiltModel alone = built_for_iis(testing::conflicting_rows().model, GetParam(),
                                             Flags<IisStrategy>{IisStrategy::kIrreducible});
            BuiltModel elastic = built_for_iis(testing::conflicting_rows().model, GetParam(),
                                               Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kIrreducible});
            const ConstraintId free_in_alone =
                alone.model.add_constraint(alone.variables[0] + alone.variables[1] >= -kInfinity);
            elastic.model.add_constraint(elastic.variables[0] <= kInfinity);

            EXPECT_EQ(refusal_of(alone.model), std::optional<IisError>(IisError::kFreeConstraint));
            EXPECT_EQ(refusal_of(elastic.model), std::optional<IisError>(IisError::kFreeConstraint));
            alone.model.remove(free_in_alone);
            const std::optional<Iis> iis = subsystem_of(alone.model);
            if (!iis.has_value())
            {
                FAIL() << "`iis` should be present";
            }
            EXPECT_EQ(iis->reduction(), IisReduction::kIrreducible);
        }

        TEST_P(ModelAnalysisTest, ASearchThatRunsOutOfItsTimeLimitIsRefused)
        {
            BuiltModel built =
                built_for_iis(testing::conflicting_rows().model, GetParam(), Flags<IisStrategy>{IisStrategy::kFromLp});
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            built.model.set(IisSettings::kTimeLimit, Limit<Seconds>::at(Seconds{0.0}));

            EXPECT_EQ(refusal_of(built.model), std::optional<IisError>(IisError::kTimeLimit));
        }

        // A model infeasible by its integrality alone: the light test reads its bounds, the elastic form finds the
        // row but HiGHS proves it on the relaxation, the relaxed elastic form finds it feasible, and a reduction,
        // which HiGHS makes of the relaxation, is refused before HiGHS is called.
        TEST_P(ModelAnalysisTest, AMixedIntegerModelIsSearchedOnItsRelaxation)
        {
            BuiltModel light = built_for_iis(integrality_infeasible(), GetParam(), Flags<IisStrategy>{});
            BuiltModel elastic =
                built_for_iis(integrality_infeasible(), GetParam(), Flags<IisStrategy>{IisStrategy::kFromLp});
            BuiltModel relaxed = built_for_iis(integrality_infeasible(), GetParam(),
                                               Flags<IisStrategy>{IisStrategy::kFromLp, IisStrategy::kRelaxation});
            BuiltModel reduced = built_for_iis(integrality_infeasible(), GetParam(),
                                               Flags<IisStrategy>{IisStrategy::kIrreducible, IisStrategy::kRelaxation});

            EXPECT_EQ(refusal_of(light.model), std::optional<IisError>(IisError::kNoneFound));
            EXPECT_EQ(refusal_of(elastic.model), std::optional<IisError>(IisError::kNotProven));
            EXPECT_EQ(refusal_of(relaxed.model), std::optional<IisError>(IisError::kNotReproduced));
            EXPECT_EQ(refusal_of(reduced.model), std::optional<IisError>(IisError::kReductionOfMixedInteger));
        }

        // Past the light test HiGHS solves an elastic form of the model by adding columns and removing them: the
        // model reads as it was, its names among it, but its basis is gone.
        TEST_P(ModelAnalysisTest, TheElasticFormLeavesTheModelAndItsNamesButDropsTheBasis)
        {
            BuiltModel built =
                built_for_iis(testing::conflicting_rows().model, GetParam(), Flags<IisStrategy>{IisStrategy::kFromLp});
            built.model.set_name(built.constraints[0], "floor");
            outcome_of(built.model);

            static_cast<void>(subsystem_of(built.model));

            EXPECT_FALSE(built.model.current_basis().has_value());
            EXPECT_EQ(built.model.variable_count(), 2U);
            EXPECT_EQ(built.model.constraint_count(), 2U);
            EXPECT_EQ(built.model.name(built.constraints[0]), std::optional<std::string_view>("floor"));
            EXPECT_FALSE(built.model.name(built.variables[0]).has_value());
            EXPECT_EQ(built.model.bounds(built.variables[0]), Bounds::at_least(0.0));
            built.model.set_bounds(built.constraints[1], Bounds::at_most(10.0));
            const Outcome outcome = outcome_of(built.model);
            ASSERT_TRUE(is_optimal(outcome));
            EXPECT_NEAR(std::get<Optimal>(outcome).solution.objective(), 4.0, kTolerance);
        }

        // A model whose removed elements lie between the live ones, so that no constant offset explains where an
        // element stands. Variables added: x (id 0), a gone one (1), y (2); constraints: r0 (0), a gone one (1), r1
        // (2). Once the gone ones are removed, x and y stand at columns 0 and 1, r0 and r1 at rows 0 and 1. The rows
        // are those of `testing::conflicting_rows`, `x + y >= 4` and `x + y <= 2`; or, unbounded, `x - y <= 1` and
        // `x + y >= 0` under the objective `-x`, along whose ray x and y grow together.
        struct UnevenModel
        {
            Model model;
            Variable x;
            Variable y;
            ConstraintId r0;
            ConstraintId r1;
        };

        UnevenModel uneven_model(const bool unbounded)
        {
            Model model;
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            model.set(IisSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            const Variable x = model.add_variable({.objective = unbounded ? -1.0 : 1.0}, "x");
            const Variable gone = model.add_variable({.objective = 7.0});
            const Variable y = model.add_variable({.objective = unbounded ? 0.0 : 1.0}, "y");
            const ConstraintId r0 =
                unbounded ? model.add_constraint(x - y <= 1, "r0") : model.add_constraint(x + y >= 4);
            const ConstraintId gone_row = model.add_constraint(gone + x <= 7);
            const ConstraintId r1 = unbounded ? model.add_constraint(x + y + 3 * gone >= 0)
                                              : model.add_constraint(x + y + 3 * gone <= 2, "r1");
            model.remove(gone_row);
            model.remove(gone);
            return UnevenModel{
                .model = std::move(model),
                .x = x,
                .y = y,
                .r0 = r0,
                .r1 = r1,
            };
        }

        TEST(ModelAnalysisUnevenTest, ADualRayIsReadByIdWhereTheGapsAreUneven)
        {
            UnevenModel uneven = uneven_model(false);
            ASSERT_TRUE(std::holds_alternative<Infeasible>(outcome_of(uneven.model)));

            const std::optional<DualRay> ray = uneven.model.dual_ray();

            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            ASSERT_EQ(ray->size(), 2U);
            EXPECT_NEAR((*ray)[ConstraintId{0}], 1.0, kTolerance);
            EXPECT_FALSE(ray->has_value(ConstraintId{1}));
            EXPECT_NEAR((*ray)[ConstraintId{2}], -1.0, kTolerance);
        }

        TEST(ModelAnalysisUnevenTest, APrimalRayIsReadByIdWhereTheGapsAreUneven)
        {
            UnevenModel uneven = uneven_model(true);
            ASSERT_TRUE(std::holds_alternative<Unbounded>(outcome_of(uneven.model)));

            const std::optional<PrimalRay> ray = uneven.model.primal_ray();

            if (!ray.has_value())
            {
                FAIL() << "`ray` should be present";
            }
            ASSERT_EQ(ray->size(), 2U);
            EXPECT_NEAR((*ray)[Variable(VariableId{0})], 1.0, kTolerance);
            EXPECT_FALSE(ray->has_value(Variable(VariableId{1})));
            EXPECT_NEAR((*ray)[Variable(VariableId{2})], 1.0, kTolerance);
        }

        TEST(ModelAnalysisUnevenTest, TheSubsystemIsReadByIdWhereTheGapsAreUneven)
        {
            UnevenModel uneven = uneven_model(false);
            uneven.model.set(IisSettings::kStrategy, {IisStrategy::kFromLp, IisStrategy::kIrreducible});

            const std::optional<Iis> iis = subsystem_of(uneven.model);

            if (!iis.has_value())
            {
                FAIL() << "`iis` should be present";
            }
            ASSERT_EQ(iis->constraints().size(), 2U);
            EXPECT_EQ(iis->constraints()[0].handle, ConstraintId{0});
            EXPECT_EQ(iis->constraints()[1].handle, ConstraintId{2});
            EXPECT_TRUE(iis->variables().empty());
            EXPECT_EQ(iis->bound(ConstraintId{0}), std::optional<IisBound>(IisBound::kLower));
            EXPECT_EQ(iis->bound(ConstraintId{2}), std::optional<IisBound>(IisBound::kUpper));
            EXPECT_FALSE(iis->bound(ConstraintId{1}).has_value());
            EXPECT_FALSE(iis->bound(Variable(VariableId{1})).has_value());
        }

        // The program of `model_start_test.cc` with its gaps: minimise 2x + 3y + z within floor: x + y >= 4 and cap:
        // x - y <= 2, 0 <= x <= 5; variables x (0), gone (1), y (2), gone (3), z (4); constraints floor (0), gone
        // (1), cap (2). At x = 3, y = 1 the objective is 9. The cost of x rises to 3, where cap enters and x leaves;
        // the cost of z falls to 0, where z enters; the upper bound of cap rises to 4, where y leaves.
        TEST(ModelAnalysisUnevenTest, TheRangingIsReadByIdWhereTheGapsAreUneven)
        {
            Model model;
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            const Variable x = model.add_variable({.bounds = Bounds::between(0.0, 5.0), .objective = 2.0}, "x");
            const Variable first_gone = model.add_variable({.objective = 7.0});
            const Variable y = model.add_variable({.objective = 3.0}, "y");
            const Variable second_gone = model.add_variable({.objective = 1.0});
            const Variable z = model.add_variable({.objective = 1.0}, "z");
            const ConstraintId floor = model.add_constraint(x + y + first_gone >= 4);
            const ConstraintId gone_row = model.add_constraint(second_gone + x <= 7);
            const ConstraintId cap = model.add_constraint(x - y + 5 * second_gone <= 2);
            model.remove(gone_row);
            model.remove(std::array<Variable, 2>{first_gone, second_gone});
            ASSERT_TRUE(is_optimal(outcome_of(model)));

            const std::optional<Ranging> ranging = model.ranging();

            if (!ranging.has_value())
            {
                FAIL() << "`ranging` should be present";
            }
            const std::optional<RangingEnd> x_up = (*ranging)[x].cost.up;
            if (!x_up.has_value())
            {
                FAIL() << "`x_up` should be present";
            }
            EXPECT_NEAR(x_up->value, 3.0, kTolerance);
            EXPECT_NEAR(x_up->objective, 12.0, kTolerance);
            EXPECT_EQ(x_up->entering, std::optional<BasisElement>(ConstraintId{2}));
            EXPECT_EQ(x_up->leaving, std::optional<BasisElement>(VariableId{0}));
            const std::optional<RangingEnd> z_down = (*ranging)[z].cost.down;
            if (!z_down.has_value())
            {
                FAIL() << "`z_down` should be present";
            }
            EXPECT_EQ(z_down->entering, std::optional<BasisElement>(VariableId{4}));
            const std::optional<RangingEnd> cap_up = (*ranging)[cap].bound.up;
            if (!cap_up.has_value())
            {
                FAIL() << "`cap_up` should be present";
            }
            EXPECT_NEAR(cap_up->value, 4.0, kTolerance);
            EXPECT_EQ(cap_up->leaving, std::optional<BasisElement>(VariableId{2}));
            EXPECT_TRUE(ranging->has_ranging(floor));
            EXPECT_FALSE(ranging->has_ranging(gone_row));
            EXPECT_FALSE(ranging->has_ranging(first_gone));
            std::vector<VariableId> variables;
            for (const RangingEntry<Variable> entry : ranging->variables())
            {
                variables.push_back(entry.handle.id());
            }
            EXPECT_EQ(variables, (std::vector<VariableId>{VariableId{0}, VariableId{2}, VariableId{4}}));
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of what a run leaves, run once per history.
        using ModelAnalysisDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelAnalysisDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelAnalysisDeathTest, AReadOfARayOrARangingOfAnElementAddedAfterDies)
        {
            BuiltModel infeasible = built_for_rays(testing::conflicting_rows().model, GetParam());
            outcome_of(infeasible.model);
            const std::optional<DualRay> dual = infeasible.model.dual_ray();
            BuiltModel unbounded = built_for_rays(testing::unbounded_program().model, GetParam());
            outcome_of(unbounded.model);
            const std::optional<PrimalRay> primal = unbounded.model.primal_ray();
            BuiltModel optimal = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            outcome_of(optimal.model);
            const std::optional<Ranging> ranging = optimal.model.ranging();
            if (!dual.has_value() || !primal.has_value() || !ranging.has_value())
            {
                FAIL() << "`dual`, `primal` and `ranging` should be present";
            }
            const ConstraintId later = infeasible.model.add_constraint(infeasible.variables[0] <= 3);
            const Variable added = unbounded.model.add_variable();
            const Variable added_to_optimal = optimal.model.add_variable();
            const ConstraintId later_in_optimal = optimal.model.add_constraint(optimal.variables[0] <= 4);

            EXPECT_DEATH(
                static_cast<void>((*dual)[later]),
                absl::StrCat("called `DualRay::operator\\[\\]` with ", later, ", which the ray holds no value for"));
            EXPECT_DEATH(
                static_cast<void>((*primal)[added]),
                absl::StrCat("called `PrimalRay::operator\\[\\]` with ", added, ", which the ray holds no value for"));
            EXPECT_DEATH(static_cast<void>((*ranging)[added_to_optimal]),
                         absl::StrCat("called `Ranging::operator\\[\\]` with ", added_to_optimal,
                                      ", which the ranging holds no record for"));
            EXPECT_DEATH(static_cast<void>((*ranging)[later_in_optimal]),
                         absl::StrCat("called `Ranging::operator\\[\\]` with ", later_in_optimal,
                                      ", which the ranging holds no record for"));
        }

        TEST_P(ModelAnalysisDeathTest, ASearchForASubsystemInsideAHandlerEndsTheProgram)
        {
            BuiltModel built = testing::build(testing::program(ObjectiveSense::kMinimize).model, GetParam());
            built.model.set(RunSettings::kPresolve, OnOffChoose::kOff);
            BuiltModel other = built_for_iis(testing::conflicting_rows().model, GetParam(), Flags<IisStrategy>{});
            auto search_inside = [&other](const Progress& /*progress*/)
            {
                [[maybe_unused]] const bool found = other.model.compute_iis().has_value();
                return Poll::kContinue;
            };

            EXPECT_DEATH({ [[maybe_unused]] const auto result = built.model.solve(search_inside); },
                         "called `Model::compute_iis` on a thread running a handler of a solve");
        }

        TEST_P(ModelAnalysisDeathTest, AnAnalysisOfAModelMovedFromDies)
        {
            BuiltModel built = testing::build(testing::conflicting_rows().model, GetParam());
            const Model taken = std::move(built.model);

            // NOLINTBEGIN(bugprone-use-after-move): a model moved from is what is tested.
            EXPECT_DEATH(static_cast<void>(built.model.dual_ray()), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(built.model.primal_ray()),
                         "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(built.model.ranging()), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(built.model.compute_iis().has_value()),
                         "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(built.model.assess(taken.make_assignment(0.0))),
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
