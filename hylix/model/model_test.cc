// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Each test builds a model through hylix and reads it back two ways: through the model's own reads, and through
// `testing::highs_model_of`, which reads the `Highs` instance directly and shares no code with them.
//
// Each runs twice: on a fresh model, where each id is its element's position, and on a model that added and removed
// elements first, where ids and positions differ (`testing::ModelHistory`).

#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/collection/product.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/constraint/logic.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/live_handles.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/testing/highs_model.h"
#include "hylix/testing/model_history.h"

namespace hylix
{
    // A key of a map that hashes and compares and does not print. It stands outside the unnamed namespace, so that
    // a build that uses it only in concepts does not call its comparison unused.
    struct QuietKey
    {
        int value;

        friend bool operator==(const QuietKey&, const QuietKey&) = default;

        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const QuietKey& key)
        {
            return State::combine(std::move(state), static_cast<std::size_t>(key.value));
        }
    };

    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::FieldsAre;
        using testing::highs_model_of;
        using testing::HighsColumn;
        using testing::HighsEntry;
        using testing::HighsModel;
        using ::testing::IsEmpty;

        constexpr double kInfinity = std::numeric_limits<double>::infinity();

        static_assert(!std::is_copy_constructible_v<Model> && !std::is_copy_assignable_v<Model>);
        static_assert(std::is_nothrow_move_constructible_v<Model> && std::is_nothrow_move_assignable_v<Model>);

        // What `add_constraints` takes as its range and projection: the ranges and projections a caller writes.
        template<typename Range, typename Projection>
        concept AddsConstraints = requires(Model& model, Range&& range, Projection projection) {
            model.add_constraints(std::forward<Range>(range), projection);
        };

        // A projection of a number that gives no constraint is refused at compile time, as is one of the wrong
        // arity for an array.
        static_assert(AddsConstraints<std::vector<int>, LinearConstraint<Variable> (*)(int)>);
        static_assert(!AddsConstraints<std::vector<int>, double (*)(int)>);
        static_assert(AddsConstraints<Extents<2>, LinearConstraint<Variable> (*)(std::size_t, std::size_t)>);
        static_assert(!AddsConstraints<Extents<2>, LinearConstraint<Variable> (*)(std::size_t)>);

        // Whether the keyed adds take keys of type `Key`, unnamed and named: the named form asks that the key prints,
        // the unnamed form asks nothing of it.
        template<typename Key>
        concept AddsVariablesOf =
            requires(Model& model, const std::vector<Key>& keys) { model.add_variables(keys, VariableSpec{}); };
        template<typename Key>
        concept AddsNamedVariablesOf = requires(Model& model, const std::vector<Key>& keys) {
            model.add_variables(keys, VariableSpec{}, std::string_view("x"));
        };
        template<typename Key>
        concept AddsVariablesBySpecOf =
            requires(Model& model, const std::vector<Key>& keys, VariableSpec (*spec_of)(const Key&)) {
                model.add_variables(keys, spec_of);
            };
        template<typename Key>
        concept AddsNamedVariablesBySpecOf =
            requires(Model& model, const std::vector<Key>& keys, VariableSpec (*spec_of)(const Key&)) {
                model.add_variables(keys, spec_of, std::string_view("x"));
            };
        template<typename Key>
        concept AddsBinariesOf = requires(Model& model, const std::vector<Key>& keys) { model.add_binaries(keys); };
        template<typename Key>
        concept AddsNamedBinariesOf =
            requires(Model& model, const std::vector<Key>& keys) { model.add_binaries(keys, std::string_view("x")); };
        template<typename Key>
        concept AddsConstraintsByKeyOf =
            requires(Model& model, const std::vector<Key>& keys, LinearConstraint<Variable> (*row_of)(const Key&)) {
                model.add_constraints_by_key(keys, row_of);
            };
        template<typename Key>
        concept AddsNamedConstraintsByKeyOf =
            requires(Model& model, const std::vector<Key>& keys, LinearConstraint<Variable> (*row_of)(const Key&)) {
                model.add_constraints_by_key(keys, row_of, std::string_view("x"));
            };
        template<typename Key>
        concept AddsConstraintsOf =
            requires(Model& model, const std::vector<Key>& elements, LinearConstraint<Variable> (*row_of)(const Key&)) {
                model.add_constraints(elements, row_of);
            };
        template<typename Key>
        concept AddsNamedConstraintsOf =
            requires(Model& model, const std::vector<Key>& elements, LinearConstraint<Variable> (*row_of)(const Key&)) {
                model.add_constraints(elements, row_of, std::string_view("x"));
            };

        static_assert(AddsVariablesOf<QuietKey> && !AddsNamedVariablesOf<QuietKey> && AddsNamedVariablesOf<int>);
        static_assert(AddsVariablesBySpecOf<QuietKey> && !AddsNamedVariablesBySpecOf<QuietKey> &&
                      AddsNamedVariablesBySpecOf<int>);
        static_assert(AddsBinariesOf<QuietKey> && !AddsNamedBinariesOf<QuietKey> && AddsNamedBinariesOf<int>);
        static_assert(AddsConstraintsByKeyOf<QuietKey> && !AddsNamedConstraintsByKeyOf<QuietKey> &&
                      AddsNamedConstraintsByKeyOf<int>);
        static_assert(AddsConstraintsOf<QuietKey> && !AddsNamedConstraintsOf<QuietKey> && AddsNamedConstraintsOf<int>);

        // Whether each way of writing a variable add compiles. Which overload each reaches, and whether it names, is
        // read by value below.
        template<typename... Arguments>
        concept AddsVariable = requires(Model& model, Arguments&&... arguments) {
            model.add_variable(std::forward<Arguments>(arguments)...);
        };
        template<typename... Arguments>
        concept AddsVariables = requires(Model& model, Arguments&&... arguments) {
            model.add_variables(std::forward<Arguments>(arguments)...);
        };

        static_assert(AddsVariable<> && AddsVariable<const char (&)[2]> && AddsVariable<std::string> &&
                      AddsVariable<std::string_view> && AddsVariable<VariableSpec> &&
                      AddsVariable<VariableSpec, const char (&)[2]>);
        static_assert(AddsVariables<Extents<2>> && AddsVariables<Extents<2>, const char (&)[2]> &&
                      AddsVariables<Extents<2>, VariableSpec> &&
                      AddsVariables<Extents<2>, VariableSpec, const char (&)[2]>);
        static_assert(
            AddsVariables<std::vector<std::string>&> && AddsVariables<std::vector<std::string>&, const char (&)[2]> &&
            AddsVariables<std::vector<std::string>&, VariableSpec> &&
            AddsVariables<std::vector<std::string>&, VariableSpec, const char (&)[2]> &&
            AddsVariables<std::vector<std::string>&, VariableSpec (*)(const std::string&)> &&
            AddsVariables<std::vector<std::string>&, VariableSpec (*)(const std::string&), const char (&)[2]>);
        // The name alone of a keyed add asks that the key prints, as every named keyed form does.
        static_assert(AddsVariables<std::vector<QuietKey>&> &&
                      !AddsVariables<std::vector<QuietKey>&, const char (&)[2]>);

        // Whether `is_live` takes a `T`, as every member that takes a variable takes its handle.
        template<typename T>
        concept AsksLivenessOf = requires(const Model& model, const T& element) { model.is_live(element); };

        static_assert(AsksLivenessOf<Variable> && AsksLivenessOf<BinaryVariable> && AsksLivenessOf<VariableId> &&
                      AsksLivenessOf<ConstraintId>);

        // Whether the range form of `set_bounds` takes `Elements` with `BoundsRange`: alike for variables and for
        // constraints, a range whose values convert to the handle and a range of `Bounds`.
        template<typename Elements, typename BoundsRange>
        concept SetsBoundsOf = requires(Model& model, const Elements& elements, const BoundsRange& bounds) {
            model.set_bounds(elements, bounds);
        };

        static_assert(SetsBoundsOf<std::vector<Variable>, std::vector<Bounds>> &&
                      SetsBoundsOf<std::vector<BinaryVariable>, std::vector<Bounds>> &&
                      SetsBoundsOf<std::vector<ConstraintId>, std::vector<Bounds>> &&
                      SetsBoundsOf<IdBlock<ConstraintId>, std::vector<Bounds>>);
        static_assert(!SetsBoundsOf<std::vector<VariableId>, std::vector<Bounds>> &&
                      !SetsBoundsOf<std::vector<std::size_t>, std::vector<Bounds>> &&
                      !SetsBoundsOf<std::vector<ConstraintId>, std::vector<double>> &&
                      !SetsBoundsOf<std::vector<Variable>, std::vector<double>>);

        // A column of HiGHS as hylix gives one untold.
        HighsColumn default_column()
        {
            return HighsColumn{
                .cost = 0.0,
                .lower = 0.0,
                .upper = kInfinity,
                .type = VariableType::kContinuous,
                .name = std::nullopt,
            };
        }

        // The tests of the model, run once per history.
        using ModelTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelTest, ::testing::ValuesIn(testing::kHistories), testing::history_name);

        TEST_P(ModelTest, ANewModelIsEmptyAndMinimisesWithNoName)
        {
            const Model model = new_model();

            EXPECT_EQ(model.variable_count(), 0);
            EXPECT_EQ(model.constraint_count(), 0);
            EXPECT_EQ(model.nonzero_count(), 0);
            EXPECT_EQ(model.objective_sense(), ObjectiveSense::kMinimize);
            EXPECT_EQ(model.objective_offset(), 0.0);
            EXPECT_EQ(model.name(), std::nullopt);
            EXPECT_THAT(model.variables(), IsEmpty());
            EXPECT_THAT(model.constraints(), IsEmpty());

            const HighsModel highs = highs_model_of(model);
            EXPECT_EQ(highs.name, std::nullopt);
            EXPECT_EQ(highs.sense, ObjectiveSense::kMinimize);
            EXPECT_EQ(highs.offset, 0.0);
            EXPECT_THAT(highs.columns, IsEmpty());
            EXPECT_THAT(highs.rows, IsEmpty());
        }

        TEST_P(ModelTest, AModelMadeWithANameHoldsIt)
        {
            const Model model = new_model("diet");

            EXPECT_EQ(model.name(), "diet");
            EXPECT_EQ(highs_model_of(model).name, "diet");
        }

        TEST_P(ModelTest, AModelMadeWithAnEmptyNameHasNone)
        {
            const Model model = new_model("");

            EXPECT_EQ(model.name(), std::nullopt);
        }

        TEST_P(ModelTest, AVariableOfEachKindIsReadBackValueForValue)
        {
            Model model = new_model();

            const Variable plain = model.add_variable();
            const Variable bounded = model.add_variable({
                .bounds = Bounds::between(-2.0, 7.5),
                .objective = 3.0,
            });
            const Variable integer = model.add_variable(
                {
                    .bounds = Bounds::at_most(4.0),
                    .type = VariableType::kInteger,
                    .objective = -1.0,
                },
                "n");
            const Variable free = model.add_variable({.bounds = Bounds::free()});
            const Variable empty = model.add_variable({.bounds = Bounds::between(3.0, 1.0)});
            const BinaryVariable binary = model.add_binary("b");

            EXPECT_EQ(plain.id(), variable_id(0));
            EXPECT_EQ(binary.id(), variable_id(5));
            EXPECT_EQ(model.variable_count(), 6);
            EXPECT_EQ(model.bounds(plain), Bounds::non_negative());
            EXPECT_EQ(model.bounds(bounded), Bounds::between(-2.0, 7.5));
            EXPECT_EQ(model.bounds(integer), Bounds::at_most(4.0));
            EXPECT_EQ(model.bounds(free), Bounds::free());
            EXPECT_EQ(model.bounds(empty), Bounds::between(3.0, 1.0));
            EXPECT_EQ(model.bounds(binary), Bounds::between(0.0, 1.0));
            EXPECT_EQ(model.type(plain), VariableType::kContinuous);
            EXPECT_EQ(model.type(integer), VariableType::kInteger);
            EXPECT_EQ(model.type(binary), VariableType::kInteger);
            EXPECT_EQ(model.objective_coefficient(plain), 0.0);
            EXPECT_EQ(model.objective_coefficient(bounded), 3.0);
            EXPECT_EQ(model.objective_coefficient(integer), -1.0);
            EXPECT_EQ(model.name(plain), std::nullopt);
            EXPECT_EQ(model.name(integer), "n");
            EXPECT_EQ(model.name(binary), "b");

            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.columns,
                        ElementsAre(default_column(),
                                    FieldsAre(3.0, -2.0, 7.5, VariableType::kContinuous, std::nullopt),
                                    FieldsAre(-1.0, -kInfinity, 4.0, VariableType::kInteger, "n"),
                                    FieldsAre(0.0, -kInfinity, kInfinity, VariableType::kContinuous, std::nullopt),
                                    FieldsAre(0.0, 3.0, 1.0, VariableType::kContinuous, std::nullopt),
                                    FieldsAre(0.0, 0.0, 1.0, VariableType::kInteger, "b")));
        }

        TEST_P(ModelTest, ARowOfEachKindOfBoundsIsReadBackValueForValue)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();

            const ConstraintId at_most = model.add_constraint(x + 2 * y <= 4);
            const ConstraintId at_least = model.add_constraint(x - y >= -1, "floor");
            const ConstraintId equal = model.add_constraint(3 * x == 6);
            const ConstraintId ranged = model.add_constraint(1 <= x + y <= 5);
            const ConstraintId empty = model.add_constraint(between(5.0, y, 2.0));

            EXPECT_EQ(at_most, constraint_id(0));
            EXPECT_EQ(empty, constraint_id(4));
            EXPECT_EQ(model.constraint_count(), 5);
            EXPECT_EQ(model.nonzero_count(), 8);
            EXPECT_EQ(model.bounds(at_most), Bounds::at_most(4.0));
            EXPECT_EQ(model.bounds(at_least), Bounds::at_least(-1.0));
            EXPECT_EQ(model.bounds(equal), Bounds::equal(6.0));
            EXPECT_EQ(model.bounds(ranged), Bounds::between(1.0, 5.0));
            EXPECT_EQ(model.bounds(empty), Bounds::between(5.0, 2.0));
            EXPECT_EQ(model.name(at_most), std::nullopt);
            EXPECT_EQ(model.name(at_least), "floor");

            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(
                highs.rows,
                ElementsAre(
                    FieldsAre(-kInfinity, 4.0, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 2.0}), std::nullopt),
                    FieldsAre(-1.0, kInfinity, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, -1.0}), "floor"),
                    FieldsAre(6.0, 6.0, ElementsAre(HighsEntry{0, 3.0}), std::nullopt),
                    FieldsAre(1.0, 5.0, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 1.0}), std::nullopt),
                    FieldsAre(5.0, 2.0, ElementsAre(HighsEntry{1, 1.0}), std::nullopt)));
        }

        TEST_P(ModelTest, ARowWithAVariableNamedTwiceHoldsItOnceWithTheSum)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();

            model.add_constraint(x + y + 2 * x <= 4);

            EXPECT_THAT(highs_model_of(model).rows[0].entries, ElementsAre(HighsEntry{0, 3.0}, HighsEntry{1, 1.0}));
        }

        TEST_P(ModelTest, ARowWhoseTermsCancelHoldsNoEntryForThatVariable)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();

            model.add_constraint(x + y - x <= 4);

            EXPECT_THAT(highs_model_of(model).rows[0].entries, ElementsAre(HighsEntry{1, 1.0}));
            EXPECT_EQ(model.nonzero_count(), 1);
        }

        TEST_P(ModelTest, AConstantOnEitherSideMovesIntoTheBounds)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            const ConstraintId left = model.add_constraint(2 * x + 3 <= 10);
            const ConstraintId right = model.add_constraint(4 <= x - 1);
            const ConstraintId both = model.add_constraint(x + 1 == 2 * x - 5);
            const ConstraintId ranged = model.add_constraint(0 <= x + 2 <= 5);

            EXPECT_EQ(model.bounds(left), Bounds::at_most(7.0));
            EXPECT_EQ(model.bounds(right), Bounds::at_least(5.0));
            EXPECT_EQ(model.bounds(both), Bounds::equal(-6.0));
            EXPECT_EQ(model.bounds(ranged), Bounds::between(-2.0, 3.0));
            EXPECT_THAT(highs_model_of(model).rows[2].entries, ElementsAre(HighsEntry{0, -1.0}));
        }

        TEST_P(ModelTest, AnExplicitZeroCoefficientLeavesNoEntry)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();

            model.add_constraint(0 * x + y <= 1);

            EXPECT_THAT(highs_model_of(model).rows[0].entries, ElementsAre(HighsEntry{1, 1.0}));
        }

        TEST_P(ModelTest, ARowOfNothingButZerosIsAnEmptyRow)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();

            const ConstraintId row = model.add_constraint(0 * x + 0 * y + x - x <= 2);

            EXPECT_EQ(model.constraint_count(), 1);
            EXPECT_EQ(model.nonzero_count(), 0);
            EXPECT_EQ(model.bounds(row), Bounds::at_most(2.0));
            EXPECT_THAT(highs_model_of(model).rows[0].entries, IsEmpty());
        }

        TEST_P(ModelTest, ARowOfAnOwningExpressionIsTheExpressionMerged)
        {
            Model model = new_model();
            const VariableArray<1> x = model.add_variables(Extents{3});
            LinExpr load;
            for (const Variable variable : x)
            {
                load += 2 * variable;
            }
            load += x[1];

            model.add_constraint(load <= 10);

            EXPECT_THAT(highs_model_of(model).rows[0].entries,
                        ElementsAre(HighsEntry{0, 2.0}, HighsEntry{1, 3.0}, HighsEntry{2, 2.0}));
        }

        TEST_P(ModelTest, ALogicConstraintOfBinariesIsARow)
        {
            Model model = new_model();
            const BinaryVariable a = model.add_binary();
            const BinaryVariable b = model.add_binary();

            model.add_constraint(at_least_one(a, !b));

            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows,
                        ElementsAre(FieldsAre(0.0, kInfinity, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, -1.0}),
                                              std::nullopt)));
        }

        TEST_P(ModelTest, AnArrayOfVariablesIsOneBlockOfConsecutiveIds)
        {
            Model model = new_model();
            model.add_variable();

            const VariableArray<2> x = model.add_variables(Extents{2, 3}, {.bounds = Bounds::between(0.0, 9.0)});

            EXPECT_EQ(x.size(), 6);
            EXPECT_EQ((x[0, 0]).id(), variable_id(1));
            EXPECT_EQ((x[1, 2]).id(), variable_id(6));
            EXPECT_EQ(model.variable_count(), 7);
            EXPECT_EQ(model.bounds(x[1, 1]), Bounds::between(0.0, 9.0));
            EXPECT_EQ(model.name(x[0, 1]), std::nullopt);
        }

        TEST_P(ModelTest, AnArrayGivenANameNamesEachElementByItsIndices)
        {
            Model model = new_model();

            const VariableArray<2> x = model.add_variables(Extents{2, 2}, {}, "x");

            EXPECT_EQ(model.name(x[0, 0]), "x[0,0]");
            EXPECT_EQ(model.name(x[1, 0]), "x[1,0]");
            EXPECT_EQ(model.name(x[1, 1]), "x[1,1]");
            EXPECT_EQ(highs_model_of(model).columns[1].name, "x[0,1]");
        }

        TEST_P(ModelTest, AnArrayOfBinariesIsIntegerWithinZeroAndOne)
        {
            Model model = new_model();

            const BinaryArray<1> open = model.add_binaries(Extents{3}, "open");

            EXPECT_EQ(model.bounds(open[2]), Bounds::between(0.0, 1.0));
            EXPECT_EQ(model.type(open[2]), VariableType::kInteger);
            EXPECT_EQ(model.name(open[2]), "open[2]");
        }

        TEST_P(ModelTest, AnEmptyArrayAddsNothing)
        {
            Model model = new_model();

            const VariableArray<2> x = model.add_variables(Extents{0, 4});

            EXPECT_TRUE(x.empty());
            EXPECT_EQ(model.variable_count(), 0);
        }

        TEST_P(ModelTest, AMapOfVariablesIsOneBlockInTheOrderOfTheKeys)
        {
            Model model = new_model();
            const std::vector<std::string> cities = {"berlin", "paris", "rome"};

            const VariableMap<std::string> ship = model.add_variables(cities, {.objective = 2.0}, "ship");

            EXPECT_EQ(ship["paris"].id(), variable_id(1));
            EXPECT_EQ(model.objective_coefficient(ship["rome"]), 2.0);
            EXPECT_EQ(model.name(ship["berlin"]), "ship[berlin]");
        }

        TEST_P(ModelTest, AMapOfKeysInPartsNamesEachByItsParts)
        {
            Model model = new_model();
            const std::vector<int> depots = {1, 2};
            const std::vector<std::string> customers = {"a", "b"};

            const BinaryMap<std::tuple<int, std::string>> open = model.add_binaries(product(depots, customers), "open");

            EXPECT_EQ(open.size(), 4);
            EXPECT_EQ((open[2, std::string("a")]).id(), variable_id(2));
            EXPECT_EQ(model.name(open[1, std::string("b")]), "open[1,b]");
            EXPECT_EQ(model.type(open[2, std::string("b")]), VariableType::kInteger);
        }

        TEST_P(ModelTest, AMapWithASpecPerKeyGivesEachVariableItsOwn)
        {
            Model model = new_model();
            const std::vector<int> sizes = {1, 2, 3};

            const VariableMap<int> take = model.add_variables(sizes, [](const int size)
            {
                return VariableSpec{
                    .bounds = Bounds::between(0.0, static_cast<double>(size)),
                    .type = size == 2 ? VariableType::kInteger : VariableType::kContinuous,
                    .objective = -static_cast<double>(size),
                };
            });

            EXPECT_EQ(model.bounds(take[3]), Bounds::between(0.0, 3.0));
            EXPECT_EQ(model.type(take[2]), VariableType::kInteger);
            EXPECT_EQ(model.type(take[1]), VariableType::kContinuous);
            EXPECT_EQ(model.objective_coefficient(take[1]), -1.0);
            EXPECT_EQ(model.name(take[1]), std::nullopt);
        }

        TEST_P(ModelTest, AConstraintPerElementOfARangeIsOneBlock)
        {
            Model model = new_model();
            const VariableArray<1> x = model.add_variables(Extents{3});
            const std::vector<std::size_t> places = {2, 0};

            const IdBlock<ConstraintId> rows = model.add_constraints(places, [&](const std::size_t place)
            {
                return x[place] <= static_cast<double>(place + 1);
            }, "cap");

            EXPECT_EQ(rows.first(), constraint_id(0));
            EXPECT_EQ(rows.size(), 2);
            EXPECT_EQ(model.bounds(rows[0]), Bounds::at_most(3.0));
            EXPECT_EQ(model.bounds(rows[1]), Bounds::at_most(1.0));
            EXPECT_EQ(model.name(rows[0]), "cap[2]");
            EXPECT_EQ(model.name(rows[1]), "cap[0]");
            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows[0].entries, ElementsAre(HighsEntry{2, 1.0}));
            EXPECT_THAT(highs.rows[1].entries, ElementsAre(HighsEntry{0, 1.0}));
        }

        TEST_P(ModelTest, AnArrayOfConstraintsHandsTheProjectionTheIndices)
        {
            Model model = new_model();
            const VariableArray<2> x = model.add_variables(Extents{2, 3});

            const ConstraintArray<2> cells =
                model.add_constraints(Extents{2, 3}, [&](const std::size_t row, const std::size_t column)
            {
                return x[row, column] >= static_cast<double>(10 * row + column);
            }, "cell");

            EXPECT_EQ((cells[0, 0]), constraint_id(0));
            EXPECT_EQ((cells[1, 2]), constraint_id(5));
            EXPECT_EQ(model.bounds(cells[1, 2]), Bounds::at_least(12.0));
            EXPECT_EQ(model.name(cells[1, 0]), "cell[1,0]");
            EXPECT_THAT(highs_model_of(model).rows[4].entries, ElementsAre(HighsEntry{4, 1.0}));
        }

        TEST_P(ModelTest, AMapOfConstraintsIsKeyedAsTheKeysWereGiven)
        {
            Model model = new_model();
            const std::vector<std::string> cities = {"berlin", "paris"};
            const VariableMap<std::string> ship = model.add_variables(cities);

            const ConstraintMap<std::string> demand = model.add_constraints_by_key(cities, [&](const std::string& city)
            {
                return ship[city] >= static_cast<double>(city.size());
            }, "demand");

            EXPECT_EQ(demand["paris"], constraint_id(1));
            EXPECT_EQ(model.bounds(demand["berlin"]), Bounds::at_least(6.0));
            EXPECT_EQ(model.name(demand["paris"]), "demand[paris]");
        }

        TEST_P(ModelTest, AConstraintOfBoundsAloneIsAnEmptyRowForColumnsToCome)
        {
            Model model = new_model();

            const ConstraintId cap = model.add_constraint(Bounds::at_most(4.0), "cap");
            const ConstraintId unnamed = model.add_constraint(Bounds::between(1.0, 2.0));

            EXPECT_EQ(cap, constraint_id(0));
            EXPECT_EQ(model.bounds(cap), Bounds::at_most(4.0));
            EXPECT_EQ(model.bounds(unnamed), Bounds::between(1.0, 2.0));
            EXPECT_EQ(model.name(cap), "cap");
            EXPECT_EQ(model.name(unnamed), std::nullopt);
            const HighsModel highs = highs_model_of(model);
            EXPECT_TRUE(highs.rows[0].entries.empty());
            EXPECT_TRUE(highs.rows[1].entries.empty());
        }

        TEST_P(ModelTest, AProjectionOfAPluralAddMayGiveBoundsAlone)
        {
            Model model = new_model();
            const std::vector<std::size_t> places = {2, 0};
            const std::vector<std::string> cities = {"berlin", "paris"};

            const IdBlock<ConstraintId> rows = model.add_constraints(places, [](const std::size_t place)
            {
                return Bounds::at_most(static_cast<double>(place + 1));
            });
            const ConstraintArray<2> cells =
                model.add_constraints(Extents{1, 2}, [](const std::size_t /*row*/, const std::size_t column)
            {
                return Bounds::at_least(static_cast<double>(column));
            });
            const ConstraintMap<std::string> demand = model.add_constraints_by_key(cities, [](const std::string& city)
            {
                return Bounds::equal(static_cast<double>(city.size()));
            });

            EXPECT_EQ(model.bounds(rows[0]), Bounds::at_most(3.0));
            EXPECT_EQ(model.bounds(cells[0, 1]), Bounds::at_least(1.0));
            EXPECT_EQ(model.bounds(demand["paris"]), Bounds::equal(5.0));
            EXPECT_EQ(model.constraint_count(), 6);
            EXPECT_EQ(model.nonzero_count(), 0);
        }

        TEST_P(ModelTest, AnEmptyRangeOfConstraintsAddsNothing)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const std::vector<int> none;

            const IdBlock<ConstraintId> rows = model.add_constraints(none, [&](const int)
            {
                return x <= 1;
            });

            EXPECT_TRUE(rows.empty());
            EXPECT_EQ(rows.first(), constraint_id(0));
            EXPECT_EQ(model.constraint_count(), 0);
        }

        // A thousand rows of three terms each, one by one and in one call, give the same model.
        TEST_P(ModelTest, AThousandRowsByAddConstraintAndByAddConstraintsGiveTheSameModel)
        {
            constexpr std::size_t kRows = 1000;
            Model one_by_one = new_model();
            Model all_at_once = new_model();
            const VariableArray<1> x = one_by_one.add_variables(Extents{kRows + 2});
            const VariableArray<1> y = all_at_once.add_variables(Extents{kRows + 2});
            const auto row_of = [](const VariableArray<1>& variables, const std::size_t row)
            {
                return 1.0 * static_cast<double>(row) <=
                    variables[row] + 2 * variables[row + 1] - variables[row + 2] + variables[row] <=
                    static_cast<double>(row + 5);
            };

            for (std::size_t row = 0; row < kRows; ++row)
            {
                one_by_one.add_constraint(row_of(x, row));
            }
            const IdBlock<ConstraintId> rows =
                all_at_once.add_constraints(std::views::iota(std::size_t{0}, kRows), [&](const std::size_t row)
            {
                return row_of(y, row);
            });

            EXPECT_EQ(rows.size(), kRows);
            EXPECT_EQ(one_by_one.nonzero_count(), 3 * kRows);
            EXPECT_EQ(highs_model_of(one_by_one), highs_model_of(all_at_once));
        }

        TEST_P(ModelTest, MinimisingAnExpressionMakesItTheObjective)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();
            const Variable z = model.add_variable({.objective = 9.0});

            model.minimize(2 * x - y + x + 4);

            EXPECT_EQ(model.objective_sense(), ObjectiveSense::kMinimize);
            EXPECT_EQ(model.objective_coefficient(x), 3.0);
            EXPECT_EQ(model.objective_coefficient(y), -1.0);
            EXPECT_EQ(model.objective_coefficient(z), 0.0);
            EXPECT_EQ(model.objective_offset(), 4.0);
            const HighsModel highs = highs_model_of(model);
            EXPECT_EQ(highs.columns[0].cost, 3.0);
            EXPECT_EQ(highs.columns[2].cost, 0.0);
            EXPECT_EQ(highs.offset, 4.0);
        }

        TEST_P(ModelTest, MaximisingAnExpressionReplacesTheObjectiveAndItsSense)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();
            model.minimize(x + y + 1);

            model.maximize(5 * y);

            EXPECT_EQ(model.objective_sense(), ObjectiveSense::kMaximize);
            EXPECT_EQ(model.objective_coefficient(x), 0.0);
            EXPECT_EQ(model.objective_coefficient(y), 5.0);
            EXPECT_EQ(model.objective_offset(), 0.0);
            EXPECT_EQ(highs_model_of(model).sense, ObjectiveSense::kMaximize);
        }

        TEST_P(ModelTest, TheObjectiveIsEditedPieceByPiece)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            model.set_objective(ObjectiveSense::kMaximize, 2 * x);
            model.set_objective_coefficient(x, -7.5);
            model.set_objective_offset(1.25);
            model.set_objective_sense(ObjectiveSense::kMinimize);

            EXPECT_EQ(model.objective_coefficient(x), -7.5);
            EXPECT_EQ(model.objective_offset(), 1.25);
            EXPECT_EQ(model.objective_sense(), ObjectiveSense::kMinimize);
            const HighsModel highs = highs_model_of(model);
            EXPECT_EQ(highs.columns[0].cost, -7.5);
            EXPECT_EQ(highs.offset, 1.25);
            EXPECT_EQ(highs.sense, ObjectiveSense::kMinimize);
        }

        TEST_P(ModelTest, TheBoundsAndTheTypeOfAVariableAreEdited)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            model.set_bounds(x, Bounds::between(-1.0, 1.0));
            model.set_type(x, VariableType::kInteger);

            EXPECT_EQ(model.bounds(x), Bounds::between(-1.0, 1.0));
            EXPECT_EQ(model.type(x), VariableType::kInteger);
            EXPECT_THAT(highs_model_of(model).columns,
                        ElementsAre(FieldsAre(0.0, -1.0, 1.0, VariableType::kInteger, std::nullopt)));

            model.set_type(x, VariableType::kContinuous);
            EXPECT_EQ(model.type(x), VariableType::kContinuous);
        }

        TEST_P(ModelTest, OneBoundOfAVariableOrAConstraintIsSetAloneAndTheOtherKept)
        {
            Model model = new_model();
            const Variable oats = model.add_variable({.bounds = Bounds::between(0.0, 4.0)});
            const ConstraintId cap = model.add_constraint(1 <= oats <= 3);

            model.set_upper(oats, 1.0);
            model.set_lower(cap, -2.0);

            EXPECT_EQ(model.bounds(oats), Bounds::between(0.0, 1.0));
            EXPECT_EQ(model.bounds(cap), Bounds::between(-2.0, 3.0));

            model.set_lower(oats, -kInfinity);
            model.set_upper(cap, kInfinity);

            EXPECT_EQ(model.bounds(oats), Bounds::at_most(1.0));
            EXPECT_EQ(model.bounds(cap), Bounds::at_least(-2.0));
            // A lower bound above the upper is the empty interval, as `set_bounds` takes it.
            model.set_lower(oats, 5.0);
            EXPECT_TRUE(model.bounds(oats).is_empty());
            EXPECT_THAT(highs_model_of(model).rows,
                        ElementsAre(FieldsAre(-2.0, kInfinity, ElementsAre(HighsEntry{0, 1.0}), std::nullopt)));
        }

        TEST_P(ModelTest, FreeBoundsSwitchARowOffAndKeepItsId)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const ConstraintId row = model.add_constraint(x <= 1);

            model.set_bounds(row, Bounds::free());

            EXPECT_TRUE(model.is_live(row));
            EXPECT_EQ(model.bounds(row), Bounds::free());
            EXPECT_EQ(model.constraint_count(), 1);
            EXPECT_THAT(highs_model_of(model).rows,
                        ElementsAre(FieldsAre(-kInfinity, kInfinity, ElementsAre(HighsEntry{0, 1.0}), std::nullopt)));
        }

        TEST_P(ModelTest, TheBoundsOfARangeOfVariablesAreSetInOneEdit)
        {
            Model model = new_model();
            const VariableArray<1> x = model.add_variables(Extents{4});
            const std::array<Bounds, 2> bounds = {Bounds::equal(2.0), Bounds::at_most(3.0)};

            model.set_bounds(x[Slice{1, 2}], bounds);

            EXPECT_EQ(model.bounds(x[0]), Bounds::non_negative());
            EXPECT_EQ(model.bounds(x[1]), Bounds::equal(2.0));
            EXPECT_EQ(model.bounds(x[2]), Bounds::at_most(3.0));
            EXPECT_EQ(model.bounds(x[3]), Bounds::non_negative());
        }

        TEST_P(ModelTest, TheBoundsOfARangeOfConstraintsAreSetInOneEdit)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const IdBlock<ConstraintId> rows = model.add_constraints(std::views::iota(0, 3), [&](const int)
            {
                return x <= 1;
            });
            const std::vector<Bounds> bounds = {Bounds::at_least(1.0), Bounds::equal(0.0)};
            const std::vector<ConstraintId> chosen = {rows[2], rows[0]};

            model.set_bounds(chosen, bounds);

            EXPECT_EQ(model.bounds(rows[0]), Bounds::equal(0.0));
            EXPECT_EQ(model.bounds(rows[1]), Bounds::at_most(1.0));
            EXPECT_EQ(model.bounds(rows[2]), Bounds::at_least(1.0));
        }

        TEST_P(ModelTest, AVariableIsBinaryWhereItIsIntegerWithinZeroAndOne)
        {
            Model model = new_model();
            const BinaryVariable made = model.add_binary();
            const Variable fixed = model.add_variable({.bounds = Bounds::equal(1.0), .type = VariableType::kInteger});
            const Variable wide =
                model.add_variable({.bounds = Bounds::between(0.0, 2.0), .type = VariableType::kInteger});
            const Variable continuous = model.add_variable({.bounds = Bounds::between(0.0, 1.0)});

            ASSERT_TRUE(model.as_binary(made).has_value());
            EXPECT_EQ(model.as_binary(made).value_or(BinaryVariable()).id(), made.id());
            EXPECT_TRUE(model.as_binary(fixed).has_value());
            EXPECT_EQ(model.as_binary(wide), std::nullopt);
            EXPECT_EQ(model.as_binary(continuous), std::nullopt);
        }

        TEST_P(ModelTest, TheLiveVariablesAndConstraintsAreWalkedInTheOrderHighsHoldsThem)
        {
            Model model = new_model();
            const VariableArray<1> x = model.add_variables(Extents{3});
            const ConstraintId row = model.add_constraint(x[0] <= 1);

            std::vector<VariableId> variables;
            for (const Variable variable : model.variables())
            {
                variables.push_back(variable.id());
            }

            EXPECT_THAT(variables, ElementsAre(variable_id(0), variable_id(1), variable_id(2)));
            const LiveConstraints constraints = model.constraints();
            EXPECT_THAT(std::vector<ConstraintId>(constraints.begin(), constraints.end()), ElementsAre(row));
            EXPECT_EQ(model.variables().size(), 3);
            EXPECT_TRUE(model.is_live(variable_id(2)));
            EXPECT_FALSE(model.is_live(variable_id(3)));
            EXPECT_FALSE(model.is_live(VariableId{}));
            EXPECT_FALSE(model.is_live(constraint_id(1)));
        }

        TEST_P(ModelTest, NamesAreAbsentUntilGivenAndThenRead)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();
            const ConstraintId row = model.add_constraint(x + y <= 1);

            EXPECT_EQ(model.name(x), std::nullopt);
            EXPECT_EQ(model.name(row), std::nullopt);

            model.set_name(y, "y");
            model.set_name(row, "budget");
            model.set_name("plan");

            EXPECT_EQ(model.name(x), std::nullopt);
            EXPECT_EQ(model.name(y), "y");
            EXPECT_EQ(model.name(row), "budget");
            EXPECT_EQ(model.name(), "plan");
            const HighsModel highs = highs_model_of(model);
            EXPECT_EQ(highs.columns[0].name, std::nullopt);
            EXPECT_EQ(highs.columns[1].name, "y");
            EXPECT_EQ(highs.rows[0].name, "budget");
            EXPECT_EQ(highs.name, "plan");
        }

        TEST_P(ModelTest, AnEmptyNameGivenWhereAnElementIsMadeIsNoName)
        {
            Model model = new_model();
            const Variable x = model.add_variable({}, "");
            const BinaryVariable b = model.add_binary("");
            const VariableArray<1> block = model.add_variables(Extents{2}, {}, "");
            const ConstraintId row = model.add_constraint(x <= 1, "");

            EXPECT_EQ(model.name(x), std::nullopt);
            EXPECT_EQ(model.name(b), std::nullopt);
            EXPECT_EQ(model.name(block[1]), std::nullopt);
            EXPECT_EQ(model.name(row), std::nullopt);
        }

        TEST_P(ModelTest, TheModelsNameIsClearedByNoNameOrAnEmptyOne)
        {
            Model model = new_model("named");

            model.set_name(std::nullopt);
            EXPECT_EQ(model.name(), std::nullopt);

            model.set_name("again");
            model.set_name("");
            EXPECT_EQ(model.name(), std::nullopt);
        }

        TEST_P(ModelTest, AVariableRenamedKeepsTheNewName)
        {
            Model model = new_model();
            const Variable x = model.add_variable({}, "x");

            model.set_name(x, "y");

            EXPECT_EQ(model.name(x), "y");
            EXPECT_EQ(model.find_variable("y").value_or(Variable()).id(), x.id());
        }

        TEST_P(ModelTest, AVariableAddedAfterOthersWereNamedHasNoName)
        {
            Model model = new_model();
            model.add_variable({}, "x");

            const Variable later = model.add_variable();

            EXPECT_EQ(model.name(later), std::nullopt);
        }

        TEST_P(ModelTest, AVariableAndAConstraintAreFoundByTheirNames)
        {
            Model model = new_model();
            const Variable x = model.add_variable({}, "x");
            const Variable y = model.add_variable({}, "y");
            const ConstraintId row = model.add_constraint(x + y <= 1, "cap");

            ASSERT_TRUE(model.find_variable("y").has_value());
            EXPECT_EQ(model.find_variable("y").value_or(Variable()).id(), y.id());
            EXPECT_EQ(model.find_constraint("cap"), row);
            EXPECT_EQ(model.find_variable("z"), std::nullopt);
            EXPECT_EQ(model.find_constraint("z"), std::nullopt);
        }

        TEST_P(ModelTest, NothingIsFoundWhereNoNameWasGiven)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            model.add_constraint(x <= 1);

            EXPECT_EQ(model.find_variable("x"), std::nullopt);
            EXPECT_EQ(model.find_constraint("c"), std::nullopt);
        }

        TEST_P(ModelTest, TheEmptyNameAndANameHeldTwiceFindNothing)
        {
            Model model = new_model();
            model.add_variable({}, "x");
            model.add_variable({}, "x");
            model.add_variable();

            EXPECT_EQ(model.find_variable("x"), std::nullopt);
            EXPECT_EQ(model.find_variable(""), std::nullopt);
        }

        TEST_P(ModelTest, AMovedModelIsTheModelItWasMovedFrom)
        {
            Model first = new_model("first");
            const Variable x = first.add_variable({.objective = 2.0});

            Model second(std::move(first));
            EXPECT_EQ(second.objective_coefficient(x), 2.0);
            EXPECT_EQ(second.name(), "first");

            Model third = new_model();
            third = std::move(second);
            EXPECT_EQ(third.variable_count(), 1);
            const Variable y = third.add_variable();
            EXPECT_EQ(y.id(), variable_id(1));
        }

        TEST_P(ModelTest, AModelMovedFromCanBeAssignedTo)
        {
            Model first = new_model();
            const Model second(std::move(first));

            first = Model("again");

            EXPECT_EQ(first.name(), "again");
            EXPECT_EQ(second.variable_count(), 0);
        }

        TEST_P(ModelTest, AMapWithASpecPerKeyGivenANameNamesEachByItsKey)
        {
            Model model = new_model();
            const std::vector<int> sizes = {1, 2};

            const VariableMap<int> take = model.add_variables(sizes, [](const int size)
            {
                return VariableSpec{.objective = static_cast<double>(size)};
            }, "take");

            EXPECT_EQ(model.name(take[2]), "take[2]");
            EXPECT_EQ(model.objective_coefficient(take[2]), 2.0);
        }

        TEST_P(ModelTest, AVariableIsAddedWithANameAloneOrASpecOrBoth)
        {
            Model model = new_model();

            const Variable plain = model.add_variable();
            const Variable braced = model.add_variable({});
            const Variable literal = model.add_variable("a");
            const Variable owned = model.add_variable(std::string("b"));
            const Variable viewed = model.add_variable(std::string_view("c"));
            const Variable integer = model.add_variable({.type = VariableType::kInteger});
            const Variable both = model.add_variable({.type = VariableType::kInteger}, "d");
            const Variable unnamed = model.add_variable("");

            EXPECT_EQ(model.name(plain), std::nullopt);
            EXPECT_EQ(model.name(braced), std::nullopt);
            EXPECT_EQ(model.name(literal), "a");
            EXPECT_EQ(model.name(owned), "b");
            EXPECT_EQ(model.name(viewed), "c");
            EXPECT_EQ(model.name(integer), std::nullopt);
            EXPECT_EQ(model.name(both), "d");
            EXPECT_EQ(model.name(unnamed), std::nullopt);
            EXPECT_EQ(model.type(literal), VariableType::kContinuous);
            EXPECT_EQ(model.bounds(literal), Bounds::non_negative());
            EXPECT_EQ(model.type(integer), VariableType::kInteger);
            EXPECT_EQ(model.type(both), VariableType::kInteger);
        }

        TEST_P(ModelTest, AnArrayIsAddedWithANameAloneOrASpecOrBoth)
        {
            Model model = new_model();

            const VariableArray<2> plain = model.add_variables(Extents{2, 3});
            const VariableArray<2> named = model.add_variables(Extents{2, 3}, "x");
            const VariableArray<2> both = model.add_variables(Extents{2, 3}, {}, "y");
            const VariableArray<2> integer = model.add_variables(Extents{2, 3}, {.type = VariableType::kInteger});
            const VariableArray<2> unnamed = model.add_variables(Extents{2, 3}, "");

            EXPECT_EQ(model.name(plain[1, 2]), std::nullopt);
            EXPECT_EQ(model.name(named[1, 2]), "x[1,2]");
            EXPECT_EQ(model.type(named[1, 2]), VariableType::kContinuous);
            EXPECT_EQ(model.name(both[0, 1]), "y[0,1]");
            EXPECT_EQ(model.name(integer[0, 0]), std::nullopt);
            EXPECT_EQ(model.type(integer[0, 0]), VariableType::kInteger);
            EXPECT_EQ(model.name(unnamed[0, 0]), std::nullopt);
            EXPECT_EQ(model.variable_count(), 30);
        }

        TEST_P(ModelTest, AMapIsAddedWithANameAloneOrASpecOrAProjectionOrBoth)
        {
            Model model = new_model();
            const std::vector<std::string> keys = {"p", "q"};
            const VariableSpec spec{.objective = 3.0};
            const auto spec_of_key = [](const std::string& key)
            {
                return VariableSpec{.objective = static_cast<double>(key.size())};
            };

            const VariableMap<std::string> plain = model.add_variables(keys);
            const VariableMap<std::string> named = model.add_variables(keys, "x");
            const VariableMap<std::string> specified = model.add_variables(keys, spec);
            const VariableMap<std::string> specified_named = model.add_variables(keys, spec, "y");
            const VariableMap<std::string> projected = model.add_variables(keys, spec_of_key);
            const VariableMap<std::string> projected_named = model.add_variables(keys, spec_of_key, "z");
            const VariableMap<std::string> unnamed = model.add_variables(keys, "");

            EXPECT_EQ(model.name(plain["q"]), std::nullopt);
            EXPECT_EQ(model.name(named["q"]), "x[q]");
            EXPECT_EQ(model.objective_coefficient(named["q"]), 0.0);
            EXPECT_EQ(model.name(specified["q"]), std::nullopt);
            EXPECT_EQ(model.objective_coefficient(specified["q"]), 3.0);
            EXPECT_EQ(model.name(specified_named["p"]), "y[p]");
            EXPECT_EQ(model.objective_coefficient(projected["p"]), 1.0);
            EXPECT_EQ(model.name(projected["p"]), std::nullopt);
            EXPECT_EQ(model.name(projected_named["q"]), "z[q]");
            EXPECT_EQ(model.name(unnamed["p"]), std::nullopt);
            EXPECT_EQ(model.variable_count(), 14);
        }

        TEST_P(ModelTest, LivenessIsAskedOfAHandleOrOfAnId)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const BinaryVariable b = model.add_binary();

            EXPECT_TRUE(model.is_live(x));
            EXPECT_TRUE(model.is_live(b));
            EXPECT_TRUE(model.is_live(x.id()));
            EXPECT_FALSE(model.is_live(Variable()));
            EXPECT_FALSE(model.is_live(Variable(variable_id(2))));
        }

        TEST_P(ModelTest, ABinaryOfBoundsWithinZeroAndOneThatHoldNoIntegerIsStillBinary)
        {
            Model model = new_model();
            const Variable x = model.add_variable({
                .bounds = Bounds::between(0.3, 0.6),
                .type = VariableType::kInteger,
            });

            EXPECT_TRUE(model.as_binary(x).has_value());
        }

        TEST_P(ModelTest, AModelMoveAssignedToItselfIsUnchanged)
        {
            Model model = new_model("same");
            const Variable x = model.add_variable({.objective = 4.0});
            Model& alias = model;

            model = std::move(alias);

            EXPECT_EQ(model.name(), "same");
            EXPECT_EQ(model.objective_coefficient(x), 4.0);
            EXPECT_EQ(model.add_variable().id(), variable_id(1));
        }

        TEST_P(ModelTest, AConstraintNameHeldTwiceOrEmptyFindsNothing)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            model.add_constraint(x <= 1, "cap");
            model.add_constraint(x <= 2, "cap");
            model.add_constraint(x <= 3);

            EXPECT_EQ(model.find_constraint("cap"), std::nullopt);
            EXPECT_EQ(model.find_constraint(""), std::nullopt);
        }

        TEST_P(ModelTest, ABatchOfEmptyRowsAddsEmptyRows)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            const IdBlock<ConstraintId> rows = model.add_constraints(std::views::iota(0, 3), [&](const int place)
            {
                return 0 * x <= static_cast<double>(place);
            });

            EXPECT_EQ(rows.size(), 3);
            EXPECT_EQ(model.nonzero_count(), 0);
            EXPECT_EQ(model.bounds(rows[2]), Bounds::at_most(2.0));
            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows[0].entries, IsEmpty());
            EXPECT_THAT(highs.rows[2].entries, IsEmpty());
        }

        TEST_P(ModelTest, APluralAddInsideAProjectionComesBeforeTheOuterBlockAndLeavesItConsecutive)
        {
            Model model = new_model();
            const VariableArray<1> x = model.add_variables(Extents{4});
            ConstraintArray<1> inner;

            const IdBlock<ConstraintId> outer =
                model.add_constraints(std::views::iota(std::size_t{0}, std::size_t{3}), [&](const std::size_t place)
            {
                if (place == 1)
                {
                    inner = model.add_constraints(Extents{2}, [&](const std::size_t index)
                    {
                        return x[index] >= static_cast<double>(10 + index);
                    });
                }
                return x[place] <= static_cast<double>(place);
            });

            EXPECT_EQ((inner[0]), constraint_id(0));
            EXPECT_EQ((inner[1]), constraint_id(1));
            EXPECT_EQ(outer.first(), constraint_id(2));
            EXPECT_EQ(outer.size(), 3);
            EXPECT_EQ(model.constraint_count(), 5);
            EXPECT_EQ(model.bounds(inner[1]), Bounds::at_least(11.0));
            EXPECT_EQ(model.bounds(outer[0]), Bounds::at_most(0.0));
            EXPECT_EQ(model.bounds(outer[2]), Bounds::at_most(2.0));
            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows,
                        ElementsAre(FieldsAre(10.0, kInfinity, ElementsAre(HighsEntry{0, 1.0}), std::nullopt),
                                    FieldsAre(11.0, kInfinity, ElementsAre(HighsEntry{1, 1.0}), std::nullopt),
                                    FieldsAre(-kInfinity, 0.0, ElementsAre(HighsEntry{0, 1.0}), std::nullopt),
                                    FieldsAre(-kInfinity, 1.0, ElementsAre(HighsEntry{1, 1.0}), std::nullopt),
                                    FieldsAre(-kInfinity, 2.0, ElementsAre(HighsEntry{2, 1.0}), std::nullopt)));
        }

        TEST_P(ModelTest, PluralAddsNestedTwiceEachLeaveTheirBlockConsecutive)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            IdBlock<ConstraintId> middle(constraint_id(0), 0);
            IdBlock<ConstraintId> innermost(constraint_id(0), 0);

            const IdBlock<ConstraintId> outer = model.add_constraints(std::views::iota(0, 2), [&](const int outer_place)
            {
                if (outer_place == 0)
                {
                    middle = model.add_constraints(std::views::iota(0, 2), [&](const int middle_place)
                    {
                        if (middle_place == 0)
                        {
                            innermost = model.add_constraints(std::views::iota(0, 1), [&](const int)
                            {
                                return x <= 100;
                            });
                        }
                        return x <= static_cast<double>(10 + middle_place);
                    });
                }
                return x <= static_cast<double>(20 + outer_place);
            });

            EXPECT_EQ(innermost.first(), constraint_id(0));
            EXPECT_EQ(innermost.size(), 1);
            EXPECT_EQ(middle.first(), constraint_id(1));
            EXPECT_EQ(middle.size(), 2);
            EXPECT_EQ(outer.first(), constraint_id(3));
            EXPECT_EQ(outer.size(), 2);
            EXPECT_EQ(model.bounds(innermost[0]), Bounds::at_most(100.0));
            EXPECT_EQ(model.bounds(middle[1]), Bounds::at_most(11.0));
            EXPECT_EQ(model.bounds(outer[0]), Bounds::at_most(20.0));
            EXPECT_EQ(model.bounds(outer[1]), Bounds::at_most(21.0));
            EXPECT_EQ(highs_model_of(model).rows.size(), 5);
        }

        TEST_P(ModelTest, AConstraintAddedInsideAProjectionComesBeforeTheBlock)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            ConstraintId single;

            const IdBlock<ConstraintId> rows = model.add_constraints(std::views::iota(0, 2), [&](const int place)
            {
                if (place == 1)
                {
                    single = model.add_constraint(x == 7);
                }
                return x <= static_cast<double>(place);
            });

            EXPECT_EQ(single, constraint_id(0));
            EXPECT_EQ(rows.first(), constraint_id(1));
            EXPECT_EQ(model.bounds(single), Bounds::equal(7.0));
            EXPECT_EQ(model.bounds(rows[0]), Bounds::at_most(0.0));
            EXPECT_EQ(model.bounds(rows[1]), Bounds::at_most(1.0));
        }

        TEST_P(ModelTest, AVariableAddedInsideAProjectionStandsInItsRow)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            const IdBlock<ConstraintId> rows = model.add_constraints(std::views::iota(0, 2), [&](const int place)
            {
                const Variable fresh = model.add_variable({.objective = 1.0});
                return x + 2 * fresh <= static_cast<double>(place);
            });

            EXPECT_EQ(model.variable_count(), 3);
            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows[0].entries, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 2.0}));
            EXPECT_THAT(highs.rows[1].entries, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{2, 2.0}));
            EXPECT_EQ(model.bounds(rows[1]), Bounds::at_most(1.0));
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of the model, run once per history.
        using ModelDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        TEST_P(ModelDeathTest, AnEmptyNameGivenToAnElementDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const ConstraintId row = model.add_constraint(x <= 1);

            EXPECT_DEATH(model.set_name(x, ""), absl::StrCat("called `Model::set_name` with an empty name for ", x));
            EXPECT_DEATH(model.set_name(row, ""),
                         absl::StrCat("called `Model::set_name` with an empty name for ", row));
        }

        // Each of these dies at its first check, before any loop and any allocation: the shapes and the ranges hold
        // no storage of their own, and every count is known without a walk.
        TEST_P(ModelDeathTest, AddingPastTheLargestCountOfVariablesDies)
        {
            Model model = new_model();
            model.add_variable();
            const auto keys = std::views::iota(std::size_t{0}, std::size_t{1} << 32U);

            EXPECT_DEATH(model.add_variables(Extents{100000, 100000}),
                         absl::StrCat("called `Model::add_variables` with 10000000000 variables, which take the count "
                                      "of variables from ",
                                      variables_before() + 1, " past 2147483646"));
            EXPECT_DEATH(model.add_binaries(Extents{65536, 65536}),
                         absl::StrCat("called `Model::add_binaries` with 4294967296 variables, which take the count of "
                                      "variables from ",
                                      variables_before() + 1, " past 2147483646"));
            EXPECT_DEATH(model.add_variables(keys), "called `Model::add_variables` with 4294967296 variables");
            EXPECT_DEATH(model.add_variables(keys,
                                             [](const std::size_t)
            {
                return VariableSpec{};
            }),
                         "called `Model::add_variables` with 4294967296 variables");
            EXPECT_DEATH(model.add_binaries(keys), "called `Model::add_binaries` with 4294967296 variables");
        }

        TEST_P(ModelDeathTest, AddingPastTheLargestCountOfConstraintsDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const auto keys = std::views::iota(std::size_t{0}, std::size_t{1} << 32U);
            const auto row_of = [&](const std::size_t)
            {
                return x <= 1;
            };

            EXPECT_DEATH(model.add_constraints(Extents{65536, 65536},
                                               [&](const std::size_t, const std::size_t)
            {
                return x <= 1;
            }),
                         absl::StrCat("called `Model::add_constraints` with 4294967296 constraints, which take the "
                                      "count of constraints from ",
                                      constraints_before(), " past 2147483646"));
            EXPECT_DEATH(model.add_constraints(keys, row_of),
                         "called `Model::add_constraints` with 4294967296 constraints");
            EXPECT_DEATH(model.add_constraints_by_key(keys, row_of),
                         "called `Model::add_constraints_by_key` with 4294967296 constraints");
        }

        TEST_P(ModelDeathTest, AnyMemberOfAModelMovedFromDies)
        {
            Model first = new_model();
            const Variable x = first.add_variable();
            [[maybe_unused]] const Model second(std::move(first));

            // NOLINTBEGIN(bugprone-use-after-move): reading a moved-from model is what is tested.
            EXPECT_DEATH(static_cast<void>(first.variable_count()), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(first.add_variable(), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(first.add_constraint(x <= 1), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(first.minimize(x), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(first.name()), "called a member of a `Model` that was moved from");
            // NOLINTEND(bugprone-use-after-move)
        }

        TEST_P(ModelDeathTest, AVariableOfNoModelOrOfAnotherDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            Model other = new_model();
            other.add_variable();
            const Variable foreign = other.add_variable();

            EXPECT_DEATH(static_cast<void>(model.bounds(Variable())),
                         absl::StrCat("called `Model::bounds` with no variable, which was never given; ",
                                      variables_before() + 1, " have been"));
            EXPECT_DEATH(model.set_bounds(foreign, Bounds::free()),
                         absl::StrCat("called `Model::set_bounds` with ", foreign, ", which was never given"));
            EXPECT_DEATH(model.add_constraint(x + foreign <= 1),
                         absl::StrCat("called `Model::add_constraint` with an expression of ", foreign,
                                      ", which was never given"));
            EXPECT_DEATH(model.minimize(foreign),
                         absl::StrCat("called `Model::set_objective` with an expression of ", foreign,
                                      ", which was never given"));
            EXPECT_DEATH(static_cast<void>(model.bounds(constraint_id(0))),
                         absl::StrCat("called `Model::bounds` with ", constraint_id(0), ", which was never given; ",
                                      constraints_before(), " have been"));
        }

        // Every member that takes a variable or a constraint checks it first, in its own name.
        TEST_P(ModelDeathTest, EveryMemberThatTakesAnIdNamesItselfWhereTheIdIsNotTheModels)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            [[maybe_unused]] const ConstraintId row = model.add_constraint(x <= 1.0);
            const Variable foreign(variable_id(5));
            const ConstraintId alien = constraint_id(3);
            const std::array<Variable, 1> foreigners = {foreign};
            const std::array<ConstraintId, 1> aliens = {alien};
            const std::array<Bounds, 1> free = {Bounds::free()};

            const std::string never = ", which was never given";
            EXPECT_DEATH(model.set_objective_coefficient(foreign, 1.0),
                         absl::StrCat("called `Model::set_objective_coefficient` with ", foreign, never, "; ",
                                      variables_before() + 1, " have been"));
            EXPECT_DEATH(model.set_type(foreign, VariableType::kInteger),
                         absl::StrCat("called `Model::set_type` with ", foreign, never));
            EXPECT_DEATH(model.set_bounds(alien, Bounds::free()),
                         absl::StrCat("called `Model::set_bounds` with ", alien, never, "; ", constraints_before() + 1,
                                      " have been"));
            EXPECT_DEATH(model.set_bounds(foreigners, free),
                         absl::StrCat("called `Model::set_bounds` with ", foreign, never));
            EXPECT_DEATH(model.set_bounds(aliens, free),
                         absl::StrCat("called `Model::set_bounds` with ", alien, never));
            EXPECT_DEATH(static_cast<void>(model.type(foreign)),
                         absl::StrCat("called `Model::type` with ", foreign, never));
            EXPECT_DEATH(static_cast<void>(model.objective_coefficient(foreign)),
                         absl::StrCat("called `Model::objective_coefficient` with ", foreign, never));
            EXPECT_DEATH(static_cast<void>(model.as_binary(foreign)),
                         absl::StrCat("called `Model::as_binary` with ", foreign, never));
            EXPECT_DEATH(static_cast<void>(model.name(foreign)),
                         absl::StrCat("called `Model::name` with ", foreign, never));
            EXPECT_DEATH(static_cast<void>(model.name(alien)),
                         absl::StrCat("called `Model::name` with ", alien, never));
            EXPECT_DEATH(model.set_name(foreign, "y"), absl::StrCat("called `Model::set_name` with ", foreign, never));
            EXPECT_DEATH(model.set_name(alien, "c"), absl::StrCat("called `Model::set_name` with ", alien, never));
            EXPECT_DEATH(model.add_constraints(std::array<int, 1>{0},
                                               [&](const int)
            {
                return foreign <= 1.0;
            }),
                         absl::StrCat("called `Model::add_constraints` with a row at place 0 of ", foreign, never));
        }

        TEST_P(ModelDeathTest, AVariableWhoseObjectiveIsNotFiniteDies)
        {
            Model model = new_model();

            EXPECT_DEATH(model.add_variable({.objective = kInfinity}),
                         "called `Model::add_variable` with the objective coefficient inf");
            EXPECT_DEATH(model.add_variables(Extents{2}, {.objective = -kInfinity}),
                         "called `Model::add_variables` with the objective coefficient -inf");
        }

        TEST_P(ModelDeathTest, AVariableWhoseBoundReachesTheInfiniteBoundDies)
        {
            Model model = new_model();

            EXPECT_DEATH(model.add_variable({.bounds = Bounds::at_least(1e20)}),
                         "called `Model::add_variable` with the lower bound 1e\\+20, not below the infinite bound "
                         "1e\\+20 of the model");
            EXPECT_DEATH(model.add_variable({.bounds = Bounds::at_most(-1e25)}),
                         "called `Model::add_variable` with the upper bound -1e\\+25, not above the negative of the "
                         "infinite bound 1e\\+20 of the model");
        }

        TEST_P(ModelDeathTest, OneBoundSetPastTheInfiniteBoundOrOfARemovedElementDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const ConstraintId row = model.add_constraint(x <= 1);
            const Variable removed = model.add_variable();
            const ConstraintId removed_row = model.add_constraint(x <= 2);
            model.remove(removed);
            model.remove(removed_row);

            EXPECT_DEATH(model.set_lower(x, 1e20),
                         "called `Model::set_lower` with the lower bound 1e\\+20, not below "
                         "the infinite bound 1e\\+20 of the model");
            EXPECT_DEATH(model.set_upper(x, -1e20),
                         "called `Model::set_upper` with the upper bound -1e\\+20, not above "
                         "the negative of the infinite bound 1e\\+20 of the model");
            EXPECT_DEATH(model.set_lower(row, 1e21), "called `Model::set_lower` with the lower bound 1e\\+21");
            EXPECT_DEATH(model.set_upper(row, std::numeric_limits<double>::quiet_NaN()),
                         "called `Model::set_upper` with the upper bound nan");
            EXPECT_DEATH(model.set_upper(removed, 1.0),
                         absl::StrCat("called `Model::set_upper` with ", removed, ", which was removed"));
            EXPECT_DEATH(model.set_lower(removed_row, 1.0),
                         absl::StrCat("called `Model::set_lower` with ", removed_row, ", which was removed"));
        }

        TEST_P(ModelDeathTest, AConstraintOfBoundsTheModelDoesNotTakeDies)
        {
            Model model = new_model();

            EXPECT_DEATH(model.add_constraint(Bounds::at_least(1e20), "cap"),
                         "called `Model::add_constraint` with the lower bound 1e\\+20 once the constant is moved into "
                         "it, not below the infinite bound 1e\\+20 of the model");
            EXPECT_DEATH(model.add_constraint(Bounds::at_most(-1e21)),
                         "called `Model::add_constraint` with the upper bound -1e\\+21 once the constant is moved into "
                         "it, not above the negative of the infinite bound 1e\\+20 of the model");
        }

        TEST_P(ModelDeathTest, ASpecPerKeyThatBreaksAPreconditionDies)
        {
            Model model = new_model();
            const std::vector<int> keys = {1, 2};

            EXPECT_DEATH(
                model.add_variables(keys,
                                    [](const int key)
            {
                return VariableSpec{.objective = key == 2 ? kInfinity : 0.0};
            }),
                "called `Model::add_variables` with the objective coefficient inf for the variable at place 1");
        }

        TEST_P(ModelDeathTest, ARowWhoseConstantIsNotFiniteDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            LinExpr big;
            big += 1e308;

            EXPECT_DEATH(model.add_constraint(x + big + big <= 1),
                         "called `Model::add_constraint` with an expression whose constant is inf");
        }

        TEST_P(ModelDeathTest, ARowWhoseBoundsMovedByTheConstantReachTheInfiniteBoundDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            EXPECT_DEATH(model.add_constraint(x - 1e21 >= 0),
                         "called `Model::add_constraint` with the lower bound 1e\\+21 once the constant is moved into "
                         "it, not below the infinite bound 1e\\+20 of the model");
            EXPECT_DEATH(model.add_constraint(x + 1e21 <= 0),
                         "called `Model::add_constraint` with the upper bound -1e\\+21 once the constant is moved into "
                         "it, not above the negative of the infinite bound 1e\\+20 of the model");
        }

        TEST_P(ModelDeathTest, ARowWhoseMergedCoefficientIsNotFiniteDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            EXPECT_DEATH(
                model.add_constraint(1e308 * x + 1e308 * x <= 1),
                absl::StrCat("called `Model::add_constraint` with a row whose merged coefficient of ", x, " is inf"));
        }

        TEST_P(ModelDeathTest, ARowWhoseMergedCoefficientReachesTheLargeMatrixValueDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            EXPECT_DEATH(model.add_constraint(6e14 * x + 6e14 * x <= 1),
                         absl::StrCat("called `Model::add_constraint` with a row whose merged coefficient of ", x,
                                      " is 1.2e\\+15, not below the large matrix value 1e\\+15 of the model"));
        }

        TEST_P(ModelDeathTest, ARowOfABatchThatBreaksAPreconditionDiesWithItsPlace)
        {
            Model model = new_model();
            const Variable x = model.add_variable();

            EXPECT_DEATH(model.add_constraints(std::views::iota(0, 3),
                                               [&](const int place)
            {
                return (place == 2 ? 2e15 : 1.0) * x <= 1;
            }),
                         absl::StrCat("called `Model::add_constraints` with a row at place 2 whose merged coefficient "
                                      "of ",
                                      x, " is 2e\\+15, not below the large matrix value 1e\\+15 of the model"));
        }

        TEST_P(ModelDeathTest, AnObjectiveWhoseCoefficientOrConstantIsNotFiniteDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            LinExpr big;
            big += 1e308;

            EXPECT_DEATH(model.minimize(1e308 * x + 1e308 * x),
                         absl::StrCat("called `Model::set_objective` with an expression whose merged coefficient of ",
                                      x, " is inf"));
            EXPECT_DEATH(model.maximize(x + big + big),
                         "called `Model::set_objective` with an expression whose constant is inf");
        }

        TEST_P(ModelDeathTest, AnEditThatBreaksAPreconditionDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            const ConstraintId row = model.add_constraint(x <= 1);
            const double nan = std::numeric_limits<double>::quiet_NaN();

            EXPECT_DEATH(model.set_bounds(x, Bounds::at_least(1e20)),
                         "called `Model::set_bounds` with the lower bound 1e\\+20, not below the infinite bound");
            EXPECT_DEATH(model.set_bounds(row, Bounds::at_most(-1e20)),
                         "called `Model::set_bounds` with the upper bound -1e\\+20, not above the negative of the "
                         "infinite bound");
            EXPECT_DEATH(model.set_objective_coefficient(x, nan),
                         "called `Model::set_objective_coefficient` with the coefficient nan");
            EXPECT_DEATH(model.set_objective_offset(kInfinity),
                         "called `Model::set_objective_offset` with the offset inf");
        }

        TEST_P(ModelDeathTest, ARangeEditThatBreaksAPreconditionDies)
        {
            Model model = new_model();
            const VariableArray<1> x = model.add_variables(Extents{3});
            const std::vector<Bounds> two = {Bounds::free(), Bounds::free()};
            const std::vector<Variable> twice = {x[1], x[1]};

            EXPECT_DEATH(model.set_bounds(x, two), "called `Model::set_bounds` with 3 elements and 2 bounds");
            EXPECT_DEATH(model.set_bounds(twice, two),
                         absl::StrCat("called `Model::set_bounds` with ", twice[0], " named twice"));
        }

        TEST_P(ModelDeathTest, ABlockWhoseBoundReachesTheInfiniteBoundDies)
        {
            Model model = new_model();
            const std::vector<int> keys = {1, 2};

            EXPECT_DEATH(model.add_variables(Extents{2}, {.bounds = Bounds::at_least(2e20)}),
                         "called `Model::add_variables` with the lower bound 2e\\+20, not below the infinite bound");
            EXPECT_DEATH(model.add_variables(keys, {.bounds = Bounds::at_most(-2e20)}),
                         "called `Model::add_variables` with the upper bound -2e\\+20, not above the negative of the "
                         "infinite bound");
            EXPECT_DEATH(model.add_variables(keys,
                                             [](const int key)
            {
                return VariableSpec{.bounds = key == 1 ? Bounds::at_least(1e20) : Bounds::free()};
            }),
                         "called `Model::add_variables` with the lower bound 1e\\+20 for the variable at place 0, not "
                         "below the infinite bound");
        }

        TEST_P(ModelDeathTest, ARowOfABatchWhoseConstantOrBoundsOrCoefficientsBreakAPreconditionDies)
        {
            Model model = new_model();
            const Variable x = model.add_variable();
            LinExpr big;
            big += 1e308;

            EXPECT_DEATH(model.add_constraints(std::views::iota(0, 2),
                                               [&](const int)
            {
                return x + big + big <= 1;
            }),
                         "called `Model::add_constraints` with a row at place 0 whose constant is inf");
            EXPECT_DEATH(model.add_constraints(Extents{2},
                                               [&](const std::size_t place)
            {
                return x - (place == 1 ? 1e21 : 0.0) >= 0;
            }),
                         "called `Model::add_constraints` with a row at place 1 whose lower bound is 1e\\+21 once the "
                         "constant is moved into it, not below the infinite bound");
            EXPECT_DEATH(model.add_constraints(Extents{1},
                                               [&](const std::size_t)
            {
                return x + 1e21 <= 0;
            }),
                         "called `Model::add_constraints` with a row at place 0 whose upper bound is -1e\\+21");
            EXPECT_DEATH(model.add_constraints(Extents{1},
                                               [&](const std::size_t)
            {
                return 1e308 * x + 1e308 * x <= 1;
            }),
                         absl::StrCat("called `Model::add_constraints` with a row at place 0 whose merged coefficient "
                                      "of ",
                                      x, " is inf"));
        }

        TEST_P(ModelDeathTest, ARangeEditOfBoundsBeyondTheInfiniteBoundOrOfAConstraintNamedTwiceDies)
        {
            Model model = new_model();
            const VariableArray<1> x = model.add_variables(Extents{2});
            const ConstraintArray<1> rows = model.add_constraints(Extents{2}, [&](const std::size_t place)
            {
                return x[place] <= 1;
            });
            const std::vector<Bounds> wide = {Bounds::free(), Bounds::at_least(1e20)};
            const std::vector<ConstraintId> twice = {rows[0], rows[0]};
            const std::vector<Bounds> two = {Bounds::free(), Bounds::free()};

            EXPECT_DEATH(model.set_bounds(x, wide),
                         absl::StrCat("called `Model::set_bounds` with the lower bound 1e\\+20 for ", x[1],
                                      ", not below the infinite bound"));
            EXPECT_DEATH(model.set_bounds(twice, two),
                         absl::StrCat("called `Model::set_bounds` with ", rows[0], " named twice"));
        }

#endif

    } // namespace
} // namespace hylix
