// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What needs the model's bounds and names: the least and the greatest value of an expression, `activity_bounds`; the
// text of an expression and of a constraint with the names the model holds, `describe`; and the linearisations of an
// indicator, an and and an or, each held to its truth table through a solve per assignment and to the rows it leaves,
// read back through HiGHS directly. Each test runs on a fresh model and on one that added and removed elements first
// (`testing::ModelHistory`), so that every translation between ids and positions is tested where they differ.
//
// Every solve is of a model of at most five variables, on two threads, bounded by a time limit of ten seconds and
// ten thousand nodes; a truth table is of at most three literals, eight rows.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/indicator_refusal.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/mip.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/highs_model.h"
#include "hylix/testing/model_history.h"
#include "hylix/testing/threadsafe_death_tests.h"
#include "hylix/testing/truth_table.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;
        using testing::HighsEntry;
        using testing::HighsRow;

        // The tests of what needs the model's bounds and names, run once per history.
        using ModelLogicTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelLogicTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        // The most literals a truth table of these tests has: 2^3 assignments, each solved twice.
        constexpr std::size_t kMostLiterals = 3;

        // A model that lived through `history`, quiet, on two threads, and bounded by ten seconds and ten thousand
        // nodes.
        Model quiet_model(const testing::ModelHistory history)
        {
            Model model = testing::model_after(history);
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            model.set(MipSettings::kNodeLimit, Limit<std::int32_t>::at(10000));
            return model;
        }

        // A binary `b` and the continuous `x` within `[0, 10]` and `y` within `[0, 5]`, at the columns 0 to 2.
        struct Indicated
        {
            Model model;
            BinaryVariable b;
            Variable x;
            Variable y;
        };

        // The model of `Indicated`, on a model that lived through `history`.
        Indicated indicated(const testing::ModelHistory history)
        {
            Model model = quiet_model(history);
            const BinaryVariable b = model.add_binary("b");
            const Variable x = model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 10.0)}, "x");
            const Variable y = model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 5.0)});
            return Indicated{
                .model = std::move(model),
                .b = b,
                .x = x,
                .y = y,
            };
        }

        // The optimum of `expression` in the sense `sense` with the binary `b` fixed at `value`, which must exist.
        template<typename E>
            requires(LinearExpression<E>)
        double optimum_with(Model& model, const BinaryVariable b, const double value, const ObjectiveSense sense,
                            const E& expression)
        {
            model.set_bounds(b, Bounds::equal(value));
            model.set_objective(sense, expression);
            const std::expected<SolveResult, SolveError> result = model.solve();
            EXPECT_TRUE(result.has_value() && is_optimal(result->outcome));
            if (!result.has_value() || !is_optimal(result->outcome))
            {
                return kInfinity;
            }
            return std::get<Optimal>(result->outcome).solution.objective();
        }

        // The row HiGHS holds at `place` among the rows of `model`.
        HighsRow row_at(const Model& model, const std::size_t place)
        {
            const testing::HighsModel held = testing::highs_model_of(model);
            EXPECT_LT(place, held.rows.size());
            return place < held.rows.size() ? held.rows[place] : HighsRow{};
        }

        // The entry of `value` at the column `column`.
        HighsEntry entry(const std::size_t column, const double value)
        {
            return HighsEntry{
                .column = column,
                .value = value,
            };
        }

        // Whether `block` holds the `size` ids from `first` on.
        ::testing::AssertionResult is_block(const IdBlock<ConstraintId>& block, const ConstraintId first,
                                            const std::size_t size)
        {
            if (block.size() != size || block.first() != first)
            {
                return ::testing::AssertionFailure() << "the block holds " << block.size() << " ids from "
                                                     << block.first() << ", not " << size << " from " << first;
            }
            return ::testing::AssertionSuccess();
        }

        TEST_P(ModelLogicTest, TheActivityBoundsOfAnExpressionAreItsLeastAndGreatestValue)
        {
            const Indicated built = indicated(GetParam());

            EXPECT_EQ(built.model.activity_bounds(2 * built.x - 3 * built.y + 1), Bounds::between(-14.0, 21.0));
            EXPECT_EQ(built.model.activity_bounds(built.x - built.x + built.y), Bounds::between(0.0, 5.0));
            EXPECT_EQ(built.model.activity_bounds(built.x - built.x + 4), Bounds::equal(4.0));
            EXPECT_EQ(built.model.activity_bounds(built.b + 0.5 * built.y), Bounds::between(0.0, 3.5));
        }

        TEST_P(ModelLogicTest, TheActivityBoundsAreReadFromTheBoundsAtTheCall)
        {
            Indicated built = indicated(GetParam());
            const Variable z = built.model.add_variable();

            EXPECT_EQ(built.model.activity_bounds(built.x + z), Bounds::at_least(0.0));
            EXPECT_EQ(built.model.activity_bounds(built.x - z), Bounds::at_most(10.0));
            built.model.set_bounds(z, Bounds::between(-1.0, 2.0));
            EXPECT_EQ(built.model.activity_bounds(built.x + z), Bounds::between(-1.0, 12.0));
        }

        TEST_P(ModelLogicTest, AnExpressionIsDescribedWithTheNamesTheModelHolds)
        {
            const Indicated built = indicated(GetParam());

            EXPECT_EQ(built.model.describe(2 * built.x - built.y + 5),
                      absl::StrCat("2 x - variable ", variable_id(2).value(), " + 5"));
            EXPECT_EQ(built.model.describe(built.b + built.b), "b + b");
            EXPECT_EQ(built.model.describe(!built.b), "-b + 1");
            EXPECT_EQ(built.model.describe(LinExpr()), "0");
        }

        TEST_P(ModelLogicTest, AConstraintIsDescribedWithTheNamesTheModelHolds)
        {
            Indicated built = indicated(GetParam());
            built.model.set_name(built.y, "y");

            EXPECT_EQ(built.model.describe(built.x + built.y <= 4), "x + y <= 4");
            EXPECT_EQ(built.model.describe(1 <= built.x - 2 * built.y <= 3), "1 <= x - 2 y <= 3");
            EXPECT_EQ(built.model.describe(built.x + 1 == 2), "x + 1 == 2");
            EXPECT_EQ(built.model.describe(built.x >= 0), "x >= 0");
        }

        TEST_P(ModelLogicTest, AConstraintOfTheModelIsDescribedAsItsRowWithTheNamesTheModelHolds)
        {
            Indicated built = indicated(GetParam());
            built.model.set_name(built.y, "y");
            const ConstraintId cap = built.model.add_constraint(built.x + 2 * built.y <= 4);
            const ConstraintId range = built.model.add_constraint(1 <= built.x - built.y + 1 <= 3);
            const ConstraintId empty = built.model.add_constraint(Bounds::at_least(2.0));

            EXPECT_EQ(built.model.describe(cap), "x + 2 y <= 4");
            // The constant was moved into the bounds when the row was added.
            EXPECT_EQ(built.model.describe(range), "0 <= x - y <= 2");
            EXPECT_EQ(built.model.describe(empty), "0 >= 2");
        }

        TEST_P(ModelLogicTest, AnIndicatorOfAnUpperBoundHoldsWhereItsLiteralIsOne)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(built.b, built.x + built.y <= 4);

            ASSERT_TRUE(block.has_value());
            EXPECT_EQ(block->size(), std::size_t{1});
            EXPECT_EQ(block->front(), constraint_id(0));
            const HighsRow row = row_at(built.model, 0);
            EXPECT_EQ(row.lower, -kInfinity);
            EXPECT_EQ(row.upper, 15.0);
            EXPECT_THAT(row.entries, ElementsAre(entry(0, 11.0), entry(1, 1.0), entry(2, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMaximize, built.x + built.y), 4.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x + built.y), 15.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorOfALowerBoundHoldsWhereItsLiteralIsOne)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(built.b, built.x - built.y >= 2);

            ASSERT_TRUE(block.has_value());
            EXPECT_EQ(block->size(), std::size_t{1});
            const HighsRow row = row_at(built.model, 0);
            EXPECT_EQ(row.lower, -5.0);
            EXPECT_EQ(row.upper, kInfinity);
            EXPECT_THAT(row.entries, ElementsAre(entry(0, -7.0), entry(1, 1.0), entry(2, -1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMinimize, built.x - built.y), 2.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMinimize, built.x - built.y), -5.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorOfBothBoundsAddsARowForEach)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(built.b, 1 <= built.x + built.y <= 4);

            ASSERT_TRUE(block.has_value());
            EXPECT_TRUE(is_block(*block, constraint_id(0), 2));
            const HighsRow upper = row_at(built.model, 0);
            const HighsRow lower = row_at(built.model, 1);
            EXPECT_EQ(upper.upper, 15.0);
            EXPECT_THAT(upper.entries, ElementsAre(entry(0, 11.0), entry(1, 1.0), entry(2, 1.0)));
            EXPECT_EQ(lower.lower, 0.0);
            EXPECT_THAT(lower.entries, ElementsAre(entry(0, -1.0), entry(1, 1.0), entry(2, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMinimize, built.x + built.y), 1.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMaximize, built.x + built.y), 4.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMinimize, built.x + built.y), 0.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x + built.y), 15.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorOfAnEqualityAddsARowForEachSide)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(built.b, built.x + built.y == 3);

            ASSERT_TRUE(block.has_value());
            EXPECT_EQ(block->size(), std::size_t{2});
            EXPECT_EQ(row_at(built.model, 0).upper, 15.0);
            EXPECT_THAT(row_at(built.model, 0).entries, ElementsAre(entry(0, 12.0), entry(1, 1.0), entry(2, 1.0)));
            EXPECT_EQ(row_at(built.model, 1).lower, 0.0);
            EXPECT_THAT(row_at(built.model, 1).entries, ElementsAre(entry(0, -3.0), entry(1, 1.0), entry(2, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMinimize, built.x + built.y), 3.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMaximize, built.x + built.y), 3.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x + built.y), 15.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorOfANegatedLiteralHoldsWhereTheVariableIsZero)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(!built.b, built.x <= 2);

            ASSERT_TRUE(block.has_value());
            EXPECT_EQ(block->size(), std::size_t{1});
            const HighsRow row = row_at(built.model, 0);
            EXPECT_EQ(row.upper, 2.0);
            EXPECT_THAT(row.entries, ElementsAre(entry(0, -8.0), entry(1, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x), 2.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMaximize, built.x), 10.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorMovesTheConstantOfItsExpressionIntoTheBound)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(built.b, built.x + 3 <= 5);

            ASSERT_TRUE(block.has_value());
            const HighsRow row = row_at(built.model, 0);
            EXPECT_EQ(row.upper, 10.0);
            EXPECT_THAT(row.entries, ElementsAre(entry(0, 8.0), entry(1, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMaximize, built.x), 2.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorWhoseLiteralStandsInItsExpressionMergesIt)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(built.b, built.x + built.b <= 2);

            ASSERT_TRUE(block.has_value());
            const HighsRow row = row_at(built.model, 0);
            EXPECT_EQ(row.upper, 11.0);
            EXPECT_THAT(row.entries, ElementsAre(entry(0, 10.0), entry(1, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMaximize, built.x), 1.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x), 10.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorTheBoundsAlreadyImplyAddsNoRow)
        {
            Indicated built = indicated(GetParam());

            const auto upper = built.model.add_indicator(built.b, built.x + built.y <= 15);
            const auto lower = built.model.add_indicator(built.b, built.x >= 0);
            const auto free = built.model.add_indicator(built.b, between(-kInfinity, built.x, kInfinity));

            ASSERT_TRUE(upper.has_value() && lower.has_value() && free.has_value());
            EXPECT_TRUE(is_block(*upper, constraint_id(0), 0));
            EXPECT_TRUE(is_block(*lower, constraint_id(0), 0));
            EXPECT_TRUE(is_block(*free, constraint_id(0), 0));
            EXPECT_EQ(built.model.constraint_count(), std::size_t{0});
            EXPECT_EQ(built.model.add_constraint(built.x <= 9), constraint_id(0));
        }

        TEST_P(ModelLogicTest, AnIndicatorWhoseRowNeedsAnInfiniteEndIsRefusedAndNamesTheVariable)
        {
            Indicated built = indicated(GetParam());
            const Variable z = built.model.add_variable();

            const auto above = built.model.add_indicator(built.b, built.x + z <= 4);
            const auto below = built.model.add_indicator(built.b, built.x - z >= 1);

            ASSERT_FALSE(above.has_value());
            EXPECT_EQ(above.error(), IndicatorRefusal::infinite_end(ActivityEnd::kGreatest, z.id()));
            ASSERT_FALSE(below.has_value());
            EXPECT_EQ(below.error(), IndicatorRefusal::infinite_end(ActivityEnd::kLeast, z.id()));
            EXPECT_EQ(built.model.constraint_count(), std::size_t{0});
            EXPECT_EQ(absl::StrCat(above.error()),
                      absl::StrCat("the expression has no greatest value within the bounds of its variables: variable ",
                                   variable_id(3).value(), " makes it grow without end"));
            EXPECT_EQ(built.model.add_constraint(built.x <= 9), constraint_id(0));
        }

        TEST_P(ModelLogicTest, AnIndicatorWhoseRowNeedsOneEndIsTakenThoughTheOtherIsInfinite)
        {
            Indicated built = indicated(GetParam());
            const Variable z = built.model.add_variable(VariableSpec{.bounds = Bounds::at_most(2.0)});

            const auto block = built.model.add_indicator(built.b, built.x + z <= 4);

            ASSERT_TRUE(block.has_value());
            EXPECT_EQ(block->size(), std::size_t{1});
            EXPECT_EQ(row_at(built.model, 0).upper, 12.0);
            EXPECT_THAT(row_at(built.model, 0).entries, ElementsAre(entry(0, 8.0), entry(1, 1.0), entry(3, 1.0)));
        }

        TEST_P(ModelLogicTest, AnIndicatorWhoseBigMReachesTheLargeMatrixValueIsRefusedAndAddsNothing)
        {
            Indicated built = indicated(GetParam());
            const Variable wide = built.model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 2e16)});

            const auto refused = built.model.add_indicator(built.b, wide <= 0);

            ASSERT_FALSE(refused.has_value());
            EXPECT_EQ(refused.error(),
                      IndicatorRefusal::coefficient_beyond_limit(ActivityEnd::kGreatest, built.b.id(), 2e16, 1e15));
            EXPECT_EQ(built.model.constraint_count(), std::size_t{0});
            EXPECT_EQ(built.model.add_constraint(built.x <= 9), constraint_id(0));
        }

        TEST_P(ModelLogicTest, AnIndicatorWhoseRowBoundReachesTheInfiniteBoundIsRefusedAndAddsNothing)
        {
            Indicated built = indicated(GetParam());
            const Variable near = built.model.add_variable(
                VariableSpec{.bounds = Bounds::between(9.9999999999999e19, 9.99999999999999e19)});

            const auto refused = built.model.add_indicator(built.b, 2 * near <= 1.9999999999999e20);

            ASSERT_FALSE(refused.has_value());
            EXPECT_EQ(refused.error().failure, IndicatorFailure::kBoundBeyondLimit);
            EXPECT_EQ(refused.error().end, ActivityEnd::kGreatest);
            EXPECT_EQ(built.model.constraint_count(), std::size_t{0});
        }

        TEST_P(ModelLogicTest, AnIndicatorOfANegatedLiteralWhoseVariableStandsInItsExpressionMergesIt)
        {
            Indicated built = indicated(GetParam());

            const auto block = built.model.add_indicator(!built.b, built.x + built.b <= 2);

            ASSERT_TRUE(block.has_value());
            const HighsRow row = row_at(built.model, 0);
            EXPECT_EQ(row.upper, 2.0);
            EXPECT_THAT(row.entries, ElementsAre(entry(0, -8.0), entry(1, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x), 2.0);
            EXPECT_EQ(optimum_with(built.model, built.b, 1.0, ObjectiveSense::kMaximize, built.x), 10.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorOfAConstantAddsARowOfTheLiteralAloneWhereTheConstantBreaksIt)
        {
            Indicated built = indicated(GetParam());

            const auto holds = built.model.add_indicator(built.b, built.x - built.x + 1 <= 2);
            const auto above = built.model.add_indicator(built.b, built.x - built.x + 3 <= 2);
            const auto below = built.model.add_indicator(built.b, between(5.0, built.x - built.x + 3, 6.0));

            ASSERT_TRUE(holds.has_value() && above.has_value() && below.has_value());
            EXPECT_EQ(holds->size(), std::size_t{0});
            EXPECT_EQ(above->size(), std::size_t{1});
            EXPECT_EQ(below->size(), std::size_t{1});
            EXPECT_EQ(row_at(built.model, 0).upper, 0.0);
            EXPECT_THAT(row_at(built.model, 0).entries, ElementsAre(entry(0, 1.0)));
            EXPECT_EQ(row_at(built.model, 1).lower, 0.0);
            EXPECT_THAT(row_at(built.model, 1).entries, ElementsAre(entry(0, -2.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x), 10.0);
        }

        TEST_P(ModelLogicTest, AnIndicatorWhoseInfiniteEndNeedsNoRowIsTaken)
        {
            Indicated built = indicated(GetParam());
            const Variable z = built.model.add_variable();

            const auto block = built.model.add_indicator(built.b, built.x + z >= 0);

            ASSERT_TRUE(block.has_value());
            EXPECT_EQ(block->size(), std::size_t{0});
        }

        TEST_P(ModelLogicTest, AnIndicatorsRowIsMadeOfTheBoundsAtTheCall)
        {
            Indicated built = indicated(GetParam());

            ASSERT_TRUE(built.model.add_indicator(built.b, built.x <= 4).has_value());
            built.model.set_bounds(built.x, Bounds::between(0.0, 20.0));

            const HighsRow row = row_at(built.model, 0);
            EXPECT_EQ(row.upper, 10.0);
            EXPECT_THAT(row.entries, ElementsAre(entry(0, 6.0), entry(1, 1.0)));
            EXPECT_EQ(optimum_with(built.model, built.b, 0.0, ObjectiveSense::kMaximize, built.x), 10.0);
        }

        // The literals at the places `0` to `count - 1` of the binaries `binaries`, the one at `negated` negated.
        std::vector<Literal> literals_of(const std::vector<BinaryVariable>& binaries, const std::size_t count,
                                         const std::optional<std::size_t> negated)
        {
            std::vector<Literal> literals;
            literals.reserve(count);
            for (std::size_t place = 0; place < count; ++place)
            {
                literals.push_back(negated == place ? !binaries.at(place) : Literal(binaries.at(place)));
            }
            return literals;
        }

        // Fixes the variable of each of `literals` so that the literal takes its value in `row`.
        void fix_literals(Model& model, const std::vector<Literal>& literals, const testing::TruthRow row)
        {
            for (std::size_t place = 0; place < literals.size(); ++place)
            {
                const bool one = row.is_one(place);
                const bool variable_one = literals[place].is_negated() ? !one : one;
                model.set_bounds(Variable(literals[place].variable()), Bounds::equal(variable_one ? 1.0 : 0.0));
            }
        }

        // The value `result` takes in every optimum of `model`, minimised and maximised; absent where the two differ.
        std::optional<double> forced_value(Model& model, const BinaryVariable result)
        {
            std::array<double, 2> values{};
            std::size_t place = 0;
            for (const ObjectiveSense sense : {ObjectiveSense::kMinimize, ObjectiveSense::kMaximize})
            {
                model.set_objective(sense, Variable(result));
                const std::expected<SolveResult, SolveError> solved = model.solve();
                if (!solved.has_value() || !is_optimal(solved->outcome))
                {
                    return std::nullopt;
                }
                values.at(place) = std::get<Optimal>(solved->outcome).solution[result];
                ++place;
            }
            if (values[0] != values[1])
            {
                return std::nullopt;
            }
            return values[0];
        }

        // The kind of a logic of several literals: and, or.
        enum class Logic
        {
            kAnd,
            kOr,
        };

        // Checks the logic `logic` over `count` literals, the one at `negated` negated, by its truth table: for every
        // assignment of the literals, the result is forced to their and or their or.
        void check_truth_table(const testing::ModelHistory history, const Logic logic, const std::size_t count,
                               const std::optional<std::size_t> negated)
        {
            ASSERT_LE(count, kMostLiterals) << "a truth table of " << count << " literals is too large for a test";
            Model model = quiet_model(history);
            std::vector<BinaryVariable> binaries;
            binaries.reserve(count);
            for (std::size_t place = 0; place < count; ++place)
            {
                binaries.push_back(model.add_binary());
            }
            const BinaryVariable result = model.add_binary();
            const std::vector<Literal> literals = literals_of(binaries, count, negated);
            const IdBlock<ConstraintId> block =
                logic == Logic::kAnd ? model.add_and(result, literals) : model.add_or(result, literals);
            EXPECT_EQ(block.size(), count + 1);

            std::size_t rows = 0;
            for (const testing::TruthRow row : testing::truth_table(count))
            {
                ++rows;
                ASSERT_LE(rows, std::size_t{1} << kMostLiterals);
                SCOPED_TRACE(absl::StrCat(row));
                fix_literals(model, literals, row);
                const bool expected = logic == Logic::kAnd ? row.one_count() == count : row.one_count() > 0;

                EXPECT_EQ(forced_value(model, result), expected ? 1.0 : 0.0);
            }
        }

        // Checks a new binary made the logic `logic` of `count` literals, the one at `negated` negated, by
        // `add_binary_and` or `add_binary_or`, by its truth table, as `check_truth_table` checks a given result.
        void check_new_binary_truth_table(const testing::ModelHistory history, const Logic logic,
                                          const std::size_t count, const std::optional<std::size_t> negated)
        {
            ASSERT_LE(count, kMostLiterals) << "a truth table of " << count << " literals is too large for a test";
            Model model = quiet_model(history);
            std::vector<BinaryVariable> binaries;
            binaries.reserve(count);
            for (std::size_t place = 0; place < count; ++place)
            {
                binaries.push_back(model.add_binary());
            }
            const std::vector<Literal> literals = literals_of(binaries, count, negated);
            const BinaryVariable result =
                logic == Logic::kAnd ? model.add_binary_and(literals) : model.add_binary_or(literals);
            EXPECT_EQ(model.constraint_count(), count + 1);
            EXPECT_EQ(model.type(result), VariableType::kInteger);
            EXPECT_EQ(model.bounds(result), Bounds::between(0.0, 1.0));

            std::size_t rows = 0;
            for (const testing::TruthRow row : testing::truth_table(count))
            {
                ++rows;
                ASSERT_LE(rows, std::size_t{1} << kMostLiterals);
                SCOPED_TRACE(absl::StrCat(row));
                fix_literals(model, literals, row);
                const bool expected = logic == Logic::kAnd ? row.one_count() == count : row.one_count() > 0;

                EXPECT_EQ(forced_value(model, result), expected ? 1.0 : 0.0);
            }
        }

        TEST_P(ModelLogicTest, ANewBinaryAndIsOneExactlyWhereEveryLiteralIsOne)
        {
            for (std::size_t count = 0; count <= kMostLiterals; ++count)
            {
                SCOPED_TRACE(count);
                check_new_binary_truth_table(GetParam(), Logic::kAnd, count, std::nullopt);
            }
            check_new_binary_truth_table(GetParam(), Logic::kAnd, 3, 1);
        }

        TEST_P(ModelLogicTest, ANewBinaryOrIsOneExactlyWhereSomeLiteralIsOne)
        {
            for (std::size_t count = 0; count <= kMostLiterals; ++count)
            {
                SCOPED_TRACE(count);
                check_new_binary_truth_table(GetParam(), Logic::kOr, count, std::nullopt);
            }
            check_new_binary_truth_table(GetParam(), Logic::kOr, 3, 0);
        }

        TEST_P(ModelLogicTest, ANewBinaryOfARangeIsNamedWhereANameIsGiven)
        {
            Model model = quiet_model(GetParam());
            const BinaryVariable a = model.add_binary();
            const BinaryVariable b = model.add_binary();
            const std::vector<Literal> literals = {a, !b};

            const BinaryVariable both = model.add_binary_and(literals, "both");
            const BinaryVariable either = model.add_binary_or(literals, "either");
            const BinaryVariable unnamed = model.add_binary_or(literals);

            EXPECT_EQ(model.name(both), "both");
            EXPECT_EQ(model.name(either), "either");
            EXPECT_EQ(model.name(unnamed), std::nullopt);
            EXPECT_EQ(model.constraint_count(), 9);
        }

        // The form with the literals as arguments adds what `add_binary` and `add_and` or `add_or` of the literals
        // add.
        TEST_P(ModelLogicTest, ANewBinaryOfLiteralsAsArgumentsIsTheBinaryAndItsRows)
        {
            for (const Logic logic : {Logic::kAnd, Logic::kOr})
            {
                SCOPED_TRACE(logic == Logic::kAnd ? "and" : "or");
                Model by_hand = quiet_model(GetParam());
                const BinaryVariable a = by_hand.add_binary();
                const BinaryVariable b = by_hand.add_binary();
                const BinaryVariable result = by_hand.add_binary();
                if (logic == Logic::kAnd)
                {
                    by_hand.add_and(result, a, !b);
                }
                else
                {
                    by_hand.add_or(result, a, !b);
                }
                Model made = quiet_model(GetParam());
                const BinaryVariable c = made.add_binary();
                const BinaryVariable d = made.add_binary();

                const BinaryVariable new_result =
                    logic == Logic::kAnd ? made.add_binary_and(c, !d) : made.add_binary_or(c, !d);

                EXPECT_EQ(new_result.id(), result.id());
                EXPECT_EQ(testing::highs_model_of(made), testing::highs_model_of(by_hand));
            }
        }

        TEST_P(ModelLogicTest, AnAndIsOneExactlyWhereEveryLiteralIsOne)
        {
            for (std::size_t count = 0; count <= kMostLiterals; ++count)
            {
                SCOPED_TRACE(count);
                check_truth_table(GetParam(), Logic::kAnd, count, std::nullopt);
            }
            check_truth_table(GetParam(), Logic::kAnd, 3, 1);
        }

        TEST_P(ModelLogicTest, AnOrIsOneExactlyWhereSomeLiteralIsOne)
        {
            for (std::size_t count = 0; count <= kMostLiterals; ++count)
            {
                SCOPED_TRACE(count);
                check_truth_table(GetParam(), Logic::kOr, count, std::nullopt);
            }
            check_truth_table(GetParam(), Logic::kOr, 3, 0);
        }

        // A literal of a truth table over three binaries: the place of its binary, and whether it is negated.
        struct PlacedLiteralSpec
        {
            std::size_t place;
            bool negated;
        };

        // The literal `spec` names among `binaries`.
        Literal literal_at(const std::vector<BinaryVariable>& binaries, const PlacedLiteralSpec spec)
        {
            return spec.negated ? !binaries.at(spec.place) : Literal(binaries.at(spec.place));
        }

        // The value of the literal `spec` names in the assignment `row`.
        bool value_at(const testing::TruthRow row, const PlacedLiteralSpec spec)
        {
            return row.is_one(spec.place) != spec.negated;
        }

        // Checks the logic `logic` of the literal `result` over `literals`, each named among three binaries, by its
        // truth table: with the three binaries fixed at every assignment, the model is feasible exactly where the
        // result's value is the and or the or of the literals'.
        void check_by_feasibility(const testing::ModelHistory history, const Logic logic,
                                  const std::vector<PlacedLiteralSpec>& literals, const PlacedLiteralSpec result)
        {
            constexpr std::size_t kBinaries = 3;
            Model model = quiet_model(history);
            std::vector<BinaryVariable> binaries;
            binaries.reserve(kBinaries);
            for (std::size_t place = 0; place < kBinaries; ++place)
            {
                binaries.push_back(model.add_binary());
            }
            std::vector<Literal> held;
            held.reserve(literals.size());
            for (const PlacedLiteralSpec spec : literals)
            {
                held.push_back(literal_at(binaries, spec));
            }
            if (logic == Logic::kAnd)
            {
                model.add_and(literal_at(binaries, result), held);
            }
            else
            {
                model.add_or(literal_at(binaries, result), held);
            }

            std::size_t rows = 0;
            for (const testing::TruthRow row : testing::truth_table(kBinaries))
            {
                ++rows;
                ASSERT_LE(rows, std::size_t{1} << kBinaries);
                SCOPED_TRACE(absl::StrCat(row));
                for (std::size_t place = 0; place < kBinaries; ++place)
                {
                    model.set_bounds(binaries[place], Bounds::equal(row.is_one(place) ? 1.0 : 0.0));
                }
                bool expected = logic == Logic::kAnd;
                for (const PlacedLiteralSpec spec : literals)
                {
                    expected = logic == Logic::kAnd ? expected && value_at(row, spec) : expected || value_at(row, spec);
                }
                const std::expected<SolveResult, SolveError> solved = model.solve();

                ASSERT_TRUE(solved.has_value());
                EXPECT_EQ(is_optimal(solved->outcome), value_at(row, result) == expected);
            }
        }

        TEST_P(ModelLogicTest, AnAndOrAnOrHoldsForANegatedResultARepeatedLiteralAndTheResultAmongItsLiterals)
        {
            for (const Logic logic : {Logic::kAnd, Logic::kOr})
            {
                SCOPED_TRACE(logic == Logic::kAnd ? "and" : "or");
                check_by_feasibility(GetParam(), logic, {{0, false}, {1, false}}, {2, true});
                check_by_feasibility(GetParam(), logic, {{0, false}, {0, false}, {1, true}}, {2, false});
                check_by_feasibility(GetParam(), logic, {{2, false}, {0, false}}, {2, false});
                check_by_feasibility(GetParam(), logic, {{0, false}, {0, true}}, {2, false});
            }
        }

        TEST_P(ModelLogicTest, AnAndLeavesARowPerLiteralAndOneOfTheirSum)
        {
            Model model = quiet_model(GetParam());
            const BinaryVariable a = model.add_binary();
            const BinaryVariable b = model.add_binary();
            const BinaryVariable result = model.add_binary();

            const IdBlock<ConstraintId> block = model.add_and(result, a, !b);

            EXPECT_TRUE(is_block(block, constraint_id(0), 3));
            const testing::HighsModel held = testing::highs_model_of(model);
            ASSERT_EQ(held.rows.size(), std::size_t{3});
            EXPECT_EQ(held.rows[0].upper, 0.0);
            EXPECT_THAT(held.rows[0].entries, ElementsAre(entry(0, -1.0), entry(2, 1.0)));
            EXPECT_EQ(held.rows[1].upper, 1.0);
            EXPECT_THAT(held.rows[1].entries, ElementsAre(entry(1, 1.0), entry(2, 1.0)));
            EXPECT_EQ(held.rows[2].upper, 0.0);
            EXPECT_EQ(held.rows[2].lower, -kInfinity);
            EXPECT_THAT(held.rows[2].entries, ElementsAre(entry(0, 1.0), entry(1, -1.0), entry(2, -1.0)));
        }

        TEST_P(ModelLogicTest, AnOrLeavesARowPerLiteralAndOneOfTheirSum)
        {
            Model model = quiet_model(GetParam());
            const BinaryVariable a = model.add_binary();
            const BinaryVariable b = model.add_binary();
            const BinaryVariable result = model.add_binary();

            const IdBlock<ConstraintId> block = model.add_or(result, std::vector<Literal>{a, !b});

            EXPECT_TRUE(is_block(block, constraint_id(0), 3));
            const testing::HighsModel held = testing::highs_model_of(model);
            ASSERT_EQ(held.rows.size(), std::size_t{3});
            EXPECT_EQ(held.rows[0].upper, 0.0);
            EXPECT_THAT(held.rows[0].entries, ElementsAre(entry(0, 1.0), entry(2, -1.0)));
            EXPECT_EQ(held.rows[1].upper, -1.0);
            EXPECT_THAT(held.rows[1].entries, ElementsAre(entry(1, -1.0), entry(2, -1.0)));
            EXPECT_EQ(held.rows[2].upper, 1.0);
            EXPECT_THAT(held.rows[2].entries, ElementsAre(entry(0, -1.0), entry(1, 1.0), entry(2, 1.0)));
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of what needs the model's bounds and names, run once per history.
        using ModelLogicDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelLogicDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelLogicDeathTest, AnExpressionOfARemovedVariableDies)
        {
            Indicated built = indicated(GetParam());
            const Variable removed = built.model.add_variable();
            built.model.remove(removed);

            EXPECT_DEATH(static_cast<void>(built.model.activity_bounds(built.x + removed)),
                         absl::StrCat("called `Model::activity_bounds` with an expression of ", removed.id(),
                                      ", which was removed"));
            EXPECT_DEATH(
                static_cast<void>(built.model.describe(built.x + removed)),
                absl::StrCat("called `Model::describe` with an expression of ", removed.id(), ", which was removed"));
            EXPECT_DEATH(
                static_cast<void>(built.model.describe(built.x + removed <= 1)),
                absl::StrCat("called `Model::describe` with a constraint of ", removed.id(), ", which was removed"));
            EXPECT_DEATH(static_cast<void>(built.model.add_indicator(built.b, built.x + removed <= 1).has_value()),
                         absl::StrCat("called `Model::add_indicator` with a constraint of ", removed.id(),
                                      ", which was removed"));
        }

        TEST_P(ModelLogicDeathTest, DescribingARemovedConstraintDies)
        {
            Indicated built = indicated(GetParam());
            const ConstraintId removed = built.model.add_constraint(built.x <= 1);
            built.model.remove(removed);

            EXPECT_DEATH(static_cast<void>(built.model.describe(removed)),
                         absl::StrCat("called `Model::describe` with ", removed, ", which was removed"));
        }

        TEST_P(ModelLogicDeathTest, ALiteralOfARemovedVariableDies)
        {
            Indicated built = indicated(GetParam());
            const BinaryVariable removed = built.model.add_binary();
            built.model.remove(Variable(removed));

            EXPECT_DEATH(static_cast<void>(built.model.add_indicator(removed, built.x <= 1).has_value()),
                         absl::StrCat("called `Model::add_indicator` with the literal of ", removed.id(),
                                      ", which was removed"));
            EXPECT_DEATH(built.model.add_and(removed, built.b),
                         absl::StrCat("called `Model::add_and` with the result ", removed.id(), ", which was removed"));
            EXPECT_DEATH(built.model.add_or(built.b, removed),
                         absl::StrCat("called `Model::add_or` with the literal of ", removed.id(),
                                      " at place 0, which was removed"));
        }

        TEST_P(ModelLogicDeathTest, AnInfiniteCoefficientDies)
        {
            Indicated built = indicated(GetParam());
            LinExpr huge(built.x);
            huge += 1e308 * built.x;
            huge += 1e308 * built.x;

            EXPECT_DEATH(static_cast<void>(built.model.activity_bounds(huge)),
                         absl::StrCat("called `Model::activity_bounds` with an expression whose merged coefficient of ",
                                      built.x.id(), " is inf"));
            EXPECT_DEATH(static_cast<void>(built.model.add_indicator(built.b, huge <= 1).has_value()),
                         absl::StrCat("called `Model::add_indicator` with a constraint whose merged coefficient of ",
                                      built.x.id(), " is inf"));
        }

        TEST_P(ModelLogicDeathTest, AnyCallOnAModelMovedFromDies)
        {
            Indicated built = indicated(GetParam());
            const Model taken = std::move(built.model);

            // NOLINTBEGIN(bugprone-use-after-move): a model moved from is what is tested.
            EXPECT_DEATH(static_cast<void>(built.model.activity_bounds(built.x)),
                         "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(built.model.describe(built.x)),
                         "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(built.model.add_indicator(built.b, built.x <= 1).has_value()),
                         "called a member of a `Model` that was moved from");
            EXPECT_DEATH(built.model.add_and(built.b, built.b), "called a member of a `Model` that was moved from");
            // NOLINTEND(bugprone-use-after-move)
        }

#endif

    } // namespace
} // namespace hylix

int main(int argc, char** argv)
{
    return hylix::testing::run_with_threadsafe_death_tests(argc, argv);
}
