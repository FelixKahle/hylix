// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Removing variables and constraints: the ids of the survivors are kept and the ids of the removed are dead for
// good; HiGHS's columns and rows move up; names, kinds, bounds and costs travel with their element; a collection's
// handles go on naming their variables; and every read and edit of a removed element dies, named by the function
// called. Each model is read back two ways, through the library's own reads and through `highs_model_of`, which
// reads HiGHS directly.

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/columnwise_matrix.h"
#include "hylix/matrix/compressed_matrix.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/rowwise_matrix.h"
#include "hylix/model/live_handles.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/events.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/mip.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/highs_model.h"
#include "hylix/testing/threadsafe_death_tests.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;
        using ::testing::FieldsAre;
        using testing::highs_model_of;
        using testing::HighsEntry;
        using testing::HighsModel;
        using ::testing::IsEmpty;

        constexpr double kInfinity = std::numeric_limits<double>::infinity();

        // Whether `remove` takes a `T`: a handle, or a range of handles of one kind.
        template<typename T>
        concept Removes = requires(Model& model, T&& removed) { model.remove(std::forward<T>(removed)); };

        static_assert(Removes<Variable> && Removes<BinaryVariable> && Removes<ConstraintId>);
        static_assert(Removes<std::vector<Variable>&> && Removes<const VariableArray<2>&> &&
                      Removes<IdBlock<ConstraintId>> && Removes<std::vector<ConstraintId>>);
        static_assert(Removes<std::vector<VariableId>&> && Removes<IdBlock<VariableId>> &&
                      Removes<const std::vector<ConstraintId>&>);
        static_assert(!Removes<VariableId> && !Removes<int> && !Removes<std::vector<double>>);

        // A handle of either kind: a range of it would be removed as either, so it is no range `remove` takes.
        struct EitherHandle
        {
            // NOLINTNEXTLINE(google-explicit-constructor): the conversion is what is tested.
            operator Variable() const
            {
                return Variable(VariableId{0});
            }

            // NOLINTNEXTLINE(google-explicit-constructor): the conversion is what is tested.
            operator ConstraintId() const
            {
                return ConstraintId{0};
            }
        };

        static_assert(!Removes<std::vector<EitherHandle>&>);

        // Whether `remove` takes a braced list of a `First` and a `Second`.
        template<typename First, typename Second>
        concept RemovesBracedPair =
            requires(Model& model, First first, Second second) { model.remove({first, second}); };

        static_assert(RemovesBracedPair<Variable, Variable> && RemovesBracedPair<Variable, BinaryVariable> &&
                      RemovesBracedPair<ConstraintId, ConstraintId>);
        static_assert(!RemovesBracedPair<Variable, ConstraintId> && !RemovesBracedPair<ConstraintId, Variable>);

        // The ids of `variables`, in order: a `Variable` compares into a constraint, not a `bool`.
        std::vector<VariableId> ids_of(const LiveVariables variables)
        {
            std::vector<VariableId> ids;
            for (const Variable variable : variables)
            {
                ids.push_back(variable.id());
            }
            return ids;
        }

        // The id of the variable a lookup found; absent where it found none.
        std::optional<VariableId> id_of(const std::optional<Variable> found)
        {
            if (!found.has_value())
            {
                return std::nullopt;
            }
            return found->id();
        }

        // Four variables and three constraints, each named:
        //   c0: x0 + 2 x2 <= 4
        //   c1: 3 x1 - x3 >= 1
        //   c2: x0 + x1 + x2 + x3 == 5
        // x1 is integer; the costs are 1, 2, 3, 4.
        struct Small
        {
            Model model;
            std::vector<Variable> x;
            std::vector<ConstraintId> c;

            Small()
            {
                for (std::size_t place = 0; place < 4; ++place)
                {
                    x.push_back(model.add_variable(
                        VariableSpec{
                            .bounds = Bounds::between(0.0, 10.0 + static_cast<double>(place)),
                            .type = place == 1 ? VariableType::kInteger : VariableType::kContinuous,
                            .objective = static_cast<double>(place + 1),
                        },
                        "x" + std::to_string(place)));
                }
                c.push_back(model.add_constraint(x[0] + 2 * x[2] <= 4, "c0"));
                c.push_back(model.add_constraint(3 * x[1] - x[3] >= 1, "c1"));
                c.push_back(model.add_constraint(x[0] + x[1] + x[2] + x[3] == 5, "c2"));
            }
        };

        TEST(ModelRemoveTest, RemovingAVariableKeepsTheIdsAndTheDataOfTheSurvivors)
        {
            Small small;
            Model& model = small.model;

            model.remove(small.x[1]);

            EXPECT_FALSE(model.is_live(small.x[1]));
            EXPECT_TRUE(model.is_live(small.x[0]) && model.is_live(small.x[2]) && model.is_live(small.x[3]));
            EXPECT_EQ(model.variable_count(), 3);
            EXPECT_EQ(model.constraint_count(), 3);
            EXPECT_THAT(ids_of(model.variables()), ElementsAre(small.x[0].id(), small.x[2].id(), small.x[3].id()));
            EXPECT_EQ(small.x[3].id(), VariableId{3});
            EXPECT_EQ(model.column_of(small.x[3]), Column{2});
            EXPECT_EQ(model.variable_at(Column{1}).id(), small.x[2].id());
            EXPECT_EQ(model.bounds(small.x[3]), Bounds::between(0.0, 13.0));
            EXPECT_EQ(model.objective_coefficient(small.x[2]), 3.0);
            EXPECT_EQ(model.type(small.x[3]), VariableType::kContinuous);
            EXPECT_EQ(model.name(small.x[3]), "x3");
            EXPECT_EQ(model.coefficient(small.c[1], small.x[3]), -1.0);
            EXPECT_EQ(model.nonzero_count(), 6);

            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.columns,
                        ElementsAre(FieldsAre(1.0, 0.0, 10.0, VariableType::kContinuous, "x0"),
                                    FieldsAre(3.0, 0.0, 12.0, VariableType::kContinuous, "x2"),
                                    FieldsAre(4.0, 0.0, 13.0, VariableType::kContinuous, "x3")));
            EXPECT_THAT(
                highs.rows,
                ElementsAre(FieldsAre(-kInfinity, 4.0, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 2.0}), "c0"),
                            FieldsAre(1.0, kInfinity, ElementsAre(HighsEntry{2, -1.0}), "c1"),
                            FieldsAre(5.0, 5.0, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 1.0}, HighsEntry{2, 1.0}),
                                      "c2")));
        }

        TEST(ModelRemoveTest, RemovingAConstraintKeepsTheIdsAndTheDataOfTheSurvivors)
        {
            Small small;
            Model& model = small.model;

            model.remove(small.c[0]);

            EXPECT_FALSE(model.is_live(small.c[0]));
            EXPECT_TRUE(model.is_live(small.c[1]) && model.is_live(small.c[2]));
            EXPECT_EQ(model.constraint_count(), 2);
            EXPECT_THAT(model.constraints(), ElementsAre(small.c[1], small.c[2]));
            EXPECT_EQ(model.row_of(small.c[2]), Row{1});
            EXPECT_EQ(model.constraint_at(Row{0}), small.c[1]);
            EXPECT_EQ(model.bounds(small.c[2]), Bounds::equal(5.0));
            EXPECT_EQ(model.name(small.c[1]), "c1");
            EXPECT_EQ(model.coefficient(small.c[2], small.x[0]), 1.0);
            EXPECT_EQ(model.nonzero_count(), 6);

            const HighsModel highs = highs_model_of(model);
            ASSERT_EQ(highs.rows.size(), 2);
            EXPECT_EQ(highs.rows[0].name, "c1");
            EXPECT_THAT(highs.rows[0].entries, ElementsAre(HighsEntry{1, 3.0}, HighsEntry{3, -1.0}));
            EXPECT_EQ(highs.rows[1].name, "c2");
        }

        TEST(ModelRemoveTest, AnElementAddedAfterARemovalHasAFreshId)
        {
            Small small;
            Model& model = small.model;
            model.remove(small.x[3]);
            model.remove(small.c[2]);

            const Variable added = model.add_variable();
            const ConstraintId row = model.add_constraint(added + small.x[0] <= 1);

            EXPECT_EQ(added.id(), VariableId{4});
            EXPECT_EQ(row, ConstraintId{3});
            EXPECT_EQ(model.column_of(added), Column{3});
            EXPECT_EQ(model.row_of(row), Row{2});
            EXPECT_FALSE(model.is_live(small.x[3]));
            EXPECT_THAT(highs_model_of(model).rows[2].entries, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{3, 1.0}));
        }

        TEST(ModelRemoveTest, ARangeOfVariablesIsRemovedInOneCall)
        {
            Model model;
            const VariableArray<2> grid = model.add_variables(Extents{2, 3}, {}, "g");
            const Variable last = model.add_variable({.objective = 7.0}, "last");

            model.remove(grid);

            EXPECT_EQ(model.variable_count(), 1);
            EXPECT_THAT(ids_of(model.variables()), ElementsAre(last.id()));
            EXPECT_EQ(model.column_of(last), Column{0});
            EXPECT_EQ(model.objective_coefficient(last), 7.0);
            EXPECT_EQ(model.name(last), "last");
            for (const Variable removed : grid)
            {
                EXPECT_FALSE(model.is_live(removed));
            }
        }

        TEST(ModelRemoveTest, ABracedListAndARangeOfIdsAreRemovedEachInOneCall)
        {
            Small small;
            Model& model = small.model;
            const std::expected<CompressedColumns, MatrixBreach> columns =
                CompressedColumns::make({0, 1, 2}, {small.c[0], small.c[2]}, {1.0, 1.0});
            ASSERT_TRUE(columns.has_value());
            const std::array<VariableSpec, 2> specs = {VariableSpec{}, VariableSpec{}};
            const VariableArray<1> added = model.add_variables(*columns, specs);

            model.remove({small.x[0], small.x[2]});
            model.remove(added);
            model.remove({small.c[1]});

            EXPECT_THAT(ids_of(model.variables()), ElementsAre(small.x[1].id(), small.x[3].id()));
            EXPECT_THAT(model.constraints(), ElementsAre(small.c[0], small.c[2]));
            EXPECT_EQ(model.variable_count(), 2);
        }

        TEST(ModelRemoveTest, ARangeOfConstraintsIsRemovedInAnyOrder)
        {
            Small small;
            Model& model = small.model;
            const std::vector<ConstraintId> removed = {small.c[2], small.c[0]};

            model.remove(removed);

            EXPECT_THAT(model.constraints(), ElementsAre(small.c[1]));
            EXPECT_EQ(model.row_of(small.c[1]), Row{0});
            EXPECT_THAT(
                highs_model_of(model).rows,
                ElementsAre(FieldsAre(1.0, kInfinity, ElementsAre(HighsEntry{1, 3.0}, HighsEntry{3, -1.0}), "c1")));
        }

        TEST(ModelRemoveTest, ARangeOfBinariesIsARangeOfVariables)
        {
            Model model;
            const BinaryArray<1> open = model.add_binaries(Extents{3});
            const std::vector<BinaryVariable> two = {open[0], open[2]};

            model.remove(two);

            EXPECT_THAT(ids_of(model.variables()), ElementsAre(open[1].id()));
            EXPECT_EQ(model.type(open[1]), VariableType::kInteger);
        }

        TEST(ModelRemoveTest, RemovingNothingChangesNothing)
        {
            Small small;
            Model& model = small.model;
            const HighsModel before = highs_model_of(model);

            model.remove(std::vector<Variable>{});
            model.remove(IdBlock<ConstraintId>(ConstraintId{3}, 0));

            EXPECT_EQ(model.variable_count(), 4);
            EXPECT_EQ(model.constraint_count(), 3);
            EXPECT_EQ(highs_model_of(model), before);
        }

        TEST(ModelRemoveTest, RemovingEverythingLeavesAnEmptyModelThatTakesNewElements)
        {
            Small small;
            Model& model = small.model;

            model.remove(small.c);
            model.remove(small.x);

            EXPECT_EQ(model.variable_count(), 0);
            EXPECT_EQ(model.constraint_count(), 0);
            EXPECT_EQ(model.nonzero_count(), 0);
            EXPECT_THAT(model.variables(), IsEmpty());
            EXPECT_THAT(model.constraints(), IsEmpty());
            EXPECT_THAT(highs_model_of(model).columns, IsEmpty());

            const Variable fresh = model.add_variable();
            const ConstraintId row = model.add_constraint(fresh >= 1);
            EXPECT_EQ(fresh.id(), VariableId{4});
            EXPECT_EQ(row, ConstraintId{3});
            EXPECT_EQ(model.column_of(fresh), Column{0});
            EXPECT_EQ(model.row_of(row), Row{0});
        }

        TEST(ModelRemoveTest, RemovingAVariableRemovesItsEntriesFromEveryRow)
        {
            Small small;
            Model& model = small.model;

            model.remove(small.x[0]);

            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows[0].entries, ElementsAre(HighsEntry{1, 2.0}));
            EXPECT_THAT(highs.rows[2].entries, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 1.0}, HighsEntry{2, 1.0}));
        }

        TEST(ModelRemoveTest, ARemovedNameIsFoundNoMoreAndASurvivorIsFoundWhereItStands)
        {
            Small small;
            Model& model = small.model;
            model.set(LogSettings::kOutput, false);
            ASSERT_EQ(id_of(model.find_variable("x2")), small.x[2].id());
            ASSERT_EQ(model.find_constraint("c2"), small.c[2]);

            model.remove(small.x[0]);
            model.remove(small.c[1]);

            EXPECT_EQ(id_of(model.find_variable("x0")), std::nullopt);
            EXPECT_EQ(id_of(model.find_variable("x2")), small.x[2].id());
            EXPECT_EQ(id_of(model.find_variable("x3")), small.x[3].id());
            EXPECT_EQ(model.find_constraint("c1"), std::nullopt);
            EXPECT_EQ(model.find_constraint("c2"), small.c[2]);
            EXPECT_EQ(model.name(small.x[1]), "x1");
        }

        TEST(ModelRemoveTest, RemovingTheLastIntegerVariableLeavesTheRestContinuous)
        {
            Small small;
            Model& model = small.model;

            model.remove(small.x[1]);

            EXPECT_EQ(model.type(small.x[0]), VariableType::kContinuous);
            EXPECT_EQ(model.type(small.x[3]), VariableType::kContinuous);
            EXPECT_EQ(model.as_binary(small.x[0]), std::nullopt);
        }

        TEST(ModelRemoveTest, ACollectionsHandlesNameTheirVariablesAfterARemoval)
        {
            Model model;
            const Variable first = model.add_variable();
            const VariableArray<1> x = model.add_variables(Extents{3}, {}, "x");
            const std::vector<std::string> cities = {"berlin", "paris"};
            const VariableMap<std::string> ship = model.add_variables(cities, {.objective = 2.0}, "ship");
            model.set_bounds(x[2], Bounds::between(1.0, 2.0));
            model.set_bounds(ship["paris"], Bounds::between(3.0, 4.0));

            model.remove(first);
            model.remove(x[0]);

            EXPECT_EQ(model.bounds(x[2]), Bounds::between(1.0, 2.0));
            EXPECT_EQ(model.name(x[1]), "x[1]");
            EXPECT_EQ(model.bounds(ship["paris"]), Bounds::between(3.0, 4.0));
            EXPECT_EQ(model.name(ship["berlin"]), "ship[berlin]");
            EXPECT_EQ(model.column_of(ship["berlin"]), Column{2});
            EXPECT_EQ(model.objective_coefficient(ship["paris"]), 2.0);
        }

        TEST(ModelRemoveTest, ARowAddedAfterARemovalNamesTheColumnsWhereTheVariablesStand)
        {
            Small small;
            Model& model = small.model;
            model.remove(small.x[0]);
            model.remove(small.x[2]);

            const ConstraintId row = model.add_constraint(2 * small.x[3] + small.x[1] <= 9);

            EXPECT_EQ(model.coefficient(row, small.x[3]), 2.0);
            EXPECT_EQ(model.coefficient(row, small.x[1]), 1.0);
            EXPECT_THAT(highs_model_of(model).rows[3].entries, ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 2.0}));
        }

        TEST(ModelRemoveTest, ARemovalFromInsideAProjectionOfAPluralAddOfConstraintsIsWellDefined)
        {
            Small small;
            Model& model = small.model;

            const IdBlock<ConstraintId> rows = model.add_constraints(std::views::iota(0, 2), [&](const int place)
            {
                if (place == 0)
                {
                    model.remove(small.c[0]);
                }
                return small.x[0] <= place;
            });

            EXPECT_EQ(rows[0], ConstraintId{3});
            EXPECT_EQ(model.row_of(rows[0]), Row{2});
            EXPECT_EQ(model.row_of(rows[1]), Row{3});
            EXPECT_EQ(model.bounds(rows[1]), Bounds::at_most(1.0));
        }

        // Small with x1 and c0 removed, so that the survivors stand at positions that differ from their ids by a
        // different amount each: x0 at column 0, x2 at 1, x3 at 2; c1 at row 0, c2 at 1.
        Small with_middle_removed()
        {
            Small small;
            small.model.remove(small.x[1]);
            small.model.remove(small.c[0]);
            return small;
        }

        TEST(ModelRemoveTest, BothViewsOfTheMatrixReadByIdAndByPositionAfterARemovalInTheMiddle)
        {
            Small small = with_middle_removed();
            Model& model = small.model;

            const RowwiseMatrix rows = model.rowwise();
            EXPECT_THAT(rows[small.c[1]], ElementsAre(Entry<VariableId>{small.x[3].id(), -1.0}));
            EXPECT_THAT(rows[small.c[2]],
                        ElementsAre(Entry<VariableId>{small.x[0].id(), 1.0}, Entry<VariableId>{small.x[2].id(), 1.0},
                                    Entry<VariableId>{small.x[3].id(), 1.0}));
            EXPECT_THAT(rows.vector(Row{0}), ElementsAre(Entry<Column>{Column{2}, -1.0}));
            EXPECT_EQ(rows.row_count(), 2);

            const ColumnwiseMatrix columns = model.columnwise();
            EXPECT_THAT(columns[small.x[3]],
                        ElementsAre(Entry<ConstraintId>{small.c[1], -1.0}, Entry<ConstraintId>{small.c[2], 1.0}));
            EXPECT_THAT(columns[small.x[2]], ElementsAre(Entry<ConstraintId>{small.c[2], 1.0}));
            EXPECT_THAT(columns.vector(Column{2}), ElementsAre(Entry<Row>{Row{0}, -1.0}, Entry<Row>{Row{1}, 1.0}));
        }

        TEST(ModelRemoveTest, TheBulkAddsTranslateIdsWhereTheyStandAfterARemovalInTheMiddle)
        {
            Small small = with_middle_removed();
            Model& model = small.model;
            const std::expected<CompressedRows, MatrixBreach> rows =
                CompressedRows::make({0, 2}, {small.x[3].id(), small.x[2].id()}, {5.0, 6.0});
            ASSERT_TRUE(rows.has_value());
            const std::array<Bounds, 1> row_bounds = {Bounds::at_most(9.0)};
            const std::expected<CompressedColumns, MatrixBreach> columns =
                CompressedColumns::make({0, 2}, {small.c[2], small.c[1]}, {7.0, 8.0});
            ASSERT_TRUE(columns.has_value());
            const std::array<VariableSpec, 1> specs = {VariableSpec{}};

            const IdBlock<ConstraintId> added_rows = model.add_constraints(*rows, row_bounds);
            const VariableArray<1> added_columns = model.add_variables(*columns, specs);
            const Variable single =
                model.add_variable(VariableSpec{}, std::vector<Entry<ConstraintId>>{{.id = small.c[2], .value = 4.0}});

            EXPECT_EQ(added_rows.front(), ConstraintId{3});
            EXPECT_EQ(added_columns.front().id(), VariableId{4});
            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows[2].entries, ElementsAre(HighsEntry{1, 6.0}, HighsEntry{2, 5.0}));
            EXPECT_THAT(highs.rows[0].entries, ElementsAre(HighsEntry{2, -1.0}, HighsEntry{3, 8.0}));
            EXPECT_THAT(highs.rows[1].entries,
                        ElementsAre(HighsEntry{0, 1.0}, HighsEntry{1, 1.0}, HighsEntry{2, 1.0}, HighsEntry{3, 7.0},
                                    HighsEntry{4, 4.0}));
            EXPECT_EQ(model.coefficient(small.c[2], single), 4.0);
            EXPECT_EQ(model.coefficient(added_rows.front(), small.x[2]), 6.0);
        }

        TEST(ModelRemoveTest, TheEditsOfTheMatrixReachTheEntryOfTheIdsAfterARemovalInTheMiddle)
        {
            Small small = with_middle_removed();
            Model& model = small.model;

            model.set_coefficient(small.c[1], small.x[2], 9.0);
            model.scale_row(small.c[2], 2.0);
            model.scale_column(small.x[3], -1.0);
            model.replace_row(small.c[1], 3 * small.x[0] + small.x[2]);

            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.rows[0].entries, ElementsAre(HighsEntry{0, 3.0}, HighsEntry{1, 1.0}));
            EXPECT_THAT(highs.rows[1].entries,
                        ElementsAre(HighsEntry{0, 2.0}, HighsEntry{1, 2.0}, HighsEntry{2, -2.0}));
            EXPECT_EQ(model.bounds(small.c[2]), Bounds::equal(10.0));
            EXPECT_EQ(model.bounds(small.x[3]), Bounds::between(-13.0, 0.0));
            EXPECT_EQ(model.objective_coefficient(small.x[3]), -4.0);
            EXPECT_EQ(model.bounds(small.c[1]), Bounds::at_least(1.0));
        }

        // Five variables and three constraints, of which the second and the fourth variable and the second constraint
        // are removed, so that no constant offset explains where an element stands: x (id 0), y (2) and z (4) at
        // columns 0, 1 and 2; floor (0) and cap (2) at rows 0 and 1. x is binary, y integer within [0, 3].
        struct Uneven
        {
            Model model;
            Variable x;
            Variable y;
            Variable z;
            ConstraintId floor;
            ConstraintId cap;
        };

        Uneven uneven()
        {
            Model model;
            model.set(LogSettings::kOutput, false);
            const Variable x = model.add_binary("x");
            const Variable first_gone = model.add_variable({}, "gone");
            const Variable y =
                model.add_variable({.bounds = Bounds::between(0.0, 3.0), .type = VariableType::kInteger}, "y");
            const Variable second_gone = model.add_variable();
            const Variable z = model.add_variable({}, "z");
            const ConstraintId floor = model.add_constraint(x + first_gone >= 0, "floor");
            const ConstraintId gone = model.add_constraint(y + second_gone <= 1, "gone");
            const ConstraintId cap = model.add_constraint(y + z <= 2, "cap");
            model.remove(gone);
            model.remove({first_gone, second_gone});
            return Uneven{
                .model = std::move(model),
                .x = x,
                .y = y,
                .z = z,
                .floor = floor,
                .cap = cap,
            };
        }

        TEST(ModelRemoveTest, TheReadsOfAModelFindEachElementWhereTheGapsAreUneven)
        {
            const Uneven held = uneven();
            const Model& model = held.model;

            EXPECT_THAT(ids_of(model.variables()), ElementsAre(VariableId{0}, VariableId{2}, VariableId{4}));
            EXPECT_THAT(model.constraints(), ElementsAre(ConstraintId{0}, ConstraintId{2}));
            EXPECT_EQ(id_of(model.find_variable("y")), VariableId{2});
            EXPECT_EQ(id_of(model.find_variable("z")), VariableId{4});
            EXPECT_EQ(id_of(model.find_variable("gone")), std::nullopt);
            EXPECT_EQ(model.find_constraint("cap"), ConstraintId{2});
            EXPECT_EQ(model.find_constraint("gone"), std::nullopt);
            EXPECT_EQ(model.name(held.z), "z");
            EXPECT_EQ(model.name(held.cap), "cap");
            EXPECT_TRUE(model.as_binary(held.x).has_value());
            EXPECT_FALSE(model.as_binary(held.y).has_value());
            EXPECT_EQ(model.type(held.y), VariableType::kInteger);
            EXPECT_EQ(model.bounds(held.y), Bounds::between(0.0, 3.0));
            EXPECT_EQ(model.column_of(held.z), Column{2});
            EXPECT_EQ(model.row_of(held.cap), Row{1});
        }

        TEST(ModelRemoveTest, TheRangeFormsOfSetBoundsReachTheirElementsWhereTheGapsAreUneven)
        {
            Uneven held = uneven();
            Model& model = held.model;

            model.set_bounds(std::vector<Variable>{held.z, held.x},
                             std::vector<Bounds>{Bounds::between(1.0, 2.0), Bounds::between(0.0, 0.0)});
            model.set_bounds(std::vector<ConstraintId>{held.cap}, std::vector<Bounds>{Bounds::at_most(7.0)});

            const HighsModel highs = highs_model_of(model);
            EXPECT_THAT(highs.columns,
                        ElementsAre(FieldsAre(0.0, 0.0, 0.0, VariableType::kInteger, "x"),
                                    FieldsAre(0.0, 0.0, 3.0, VariableType::kInteger, "y"),
                                    FieldsAre(0.0, 1.0, 2.0, VariableType::kContinuous, "z")));
            EXPECT_THAT(
                highs.rows,
                ElementsAre(FieldsAre(0.0, kInfinity, ElementsAre(HighsEntry{0, 1.0}), "floor"),
                            FieldsAre(-kInfinity, 7.0, ElementsAre(HighsEntry{1, 1.0}, HighsEntry{2, 1.0}), "cap")));
        }

        // A quiet model bounded by ten seconds, of the name `name`.
        Model quiet_model(const std::string_view name = {})
        {
            Model model(name);
            model.set(LogSettings::kOutput, false);
            model.set(RunSettings::kThreads, ThreadCount::of(2));
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
            return model;
        }

        // The outcome of a solve of `model`, which must not be refused.
        Outcome outcome_of(Model& model)
        {
            std::expected<SolveResult, SolveError> result = model.solve();
            EXPECT_TRUE(result.has_value());
            return result.has_value() ? result->outcome : Outcome(Infeasible{});
        }

        // HiGHS's check of a model's bounds at a run reads the name of an element whose bounds cross through the data
        // of its names; a removal of every element of a kind that has named one leaves that data with no name in it.
        // The library hands HiGHS a copy of its model then, which the sanitizers of the debug presets hold to.
        TEST(ModelRemoveTest, AModelThatRemovedEveryNamedVariableSolvesAVariableWhoseBoundsCross)
        {
            Model model = quiet_model();
            const Variable named = model.add_variable(VariableSpec{}, "named");
            model.remove(named);
            const Variable crossing = model.add_variable(VariableSpec{.bounds = Bounds::between(3.0, 1.0)});
            model.add_constraint(crossing <= 10);

            EXPECT_TRUE(std::holds_alternative<Infeasible>(outcome_of(model)));
            EXPECT_FALSE(model.name(crossing).has_value());
        }

        TEST(ModelRemoveTest, AModelThatRemovedEveryNamedConstraintSolvesAConstraintWhoseBoundsCross)
        {
            Model model = quiet_model();
            const Variable x = model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 4.0)});
            const ConstraintId named = model.add_constraint(x <= 3, "named");
            model.remove(named);
            const ConstraintId crossing = model.add_constraint(between(5.0, x, 4.0));

            EXPECT_TRUE(std::holds_alternative<Infeasible>(outcome_of(model)));
            EXPECT_FALSE(model.name(crossing).has_value());
        }

        TEST(ModelRemoveTest, AModelThatRemovedSomeNamedElementsSolvesBoundsThatCross)
        {
            Model model = quiet_model();
            const Variable kept = model.add_variable(VariableSpec{}, "kept");
            const Variable gone = model.add_variable(VariableSpec{}, "gone");
            const ConstraintId kept_row = model.add_constraint(kept + gone <= 5, "kept_row");
            const ConstraintId gone_row = model.add_constraint(kept <= 4, "gone_row");
            model.remove(gone);
            model.remove(gone_row);
            model.add_variable(VariableSpec{.bounds = Bounds::between(3.0, 1.0)});

            EXPECT_TRUE(std::holds_alternative<Infeasible>(outcome_of(model)));
            EXPECT_EQ(model.name(kept), std::optional<std::string_view>("kept"));
            EXPECT_EQ(model.name(kept_row), std::optional<std::string_view>("kept_row"));
        }

        // What the copy HiGHS is handed keeps: the model's name, sense and constant, the other kind's elements with
        // their bounds, kinds, costs and names, the ids, the settings and the log handler.
        TEST(ModelRemoveTest, TheModelHandedAgainReadsAsItDidAndKeepsItsSettingsAndHandler)
        {
            Model model = quiet_model("plant");
            const Variable x = model.add_variable(
                VariableSpec{.bounds = Bounds::between(0.0, 4.0), .type = VariableType::kInteger, .objective = 2.0},
                "x");
            const ConstraintId cap = model.add_constraint(x <= 3, "cap");
            model.set_objective_sense(ObjectiveSense::kMaximize);
            model.set_objective_offset(3.0);
            model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{7.0}));
            model.set(MipSettings::kNodeLimit, Limit<std::int32_t>::at(1000));
            std::size_t lines = 0;
            model.on_log([&lines](const LogLine& /*line*/)
            {
                ++lines;
            });

            model.remove(cap);

            EXPECT_EQ(model.name(), std::optional<std::string_view>("plant"));
            EXPECT_EQ(model.objective_sense(), ObjectiveSense::kMaximize);
            EXPECT_EQ(model.objective_offset(), 3.0);
            EXPECT_EQ(model.bounds(x), Bounds::between(0.0, 4.0));
            EXPECT_EQ(model.type(x), VariableType::kInteger);
            EXPECT_EQ(model.objective_coefficient(x), 2.0);
            EXPECT_EQ(model.name(x), std::optional<std::string_view>("x"));
            EXPECT_EQ(model.get(RunSettings::kTimeLimit), Limit<Seconds>::at(Seconds{7.0}));
            EXPECT_EQ(model.constraint_count(), 0U);
            const ConstraintId next = model.add_constraint(x <= 2);
            EXPECT_EQ(next, ConstraintId{1});
            model.set(LogSettings::kOutput, true);
            model.set(LogSettings::kToConsole, false);
            const Outcome outcome = outcome_of(model);
            ASSERT_TRUE(is_optimal(outcome));
            EXPECT_EQ(std::get<Optimal>(outcome).solution.objective(), 7.0);
            EXPECT_GT(lines, 0U);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(ModelRemoveDeathTest, EveryReadOfARemovedVariableDiesWithItsOwnName)
        {
            Small small;
            Model& model = small.model;
            const Variable x = small.x[1];
            model.remove(x);

            EXPECT_DEATH(static_cast<void>(model.bounds(x)),
                         "called `Model::bounds` with variable 1, which was removed");
            EXPECT_DEATH(static_cast<void>(model.type(x)), "called `Model::type` with variable 1, which was removed");
            EXPECT_DEATH(static_cast<void>(model.objective_coefficient(x)),
                         "called `Model::objective_coefficient` with variable 1, which was removed");
            EXPECT_DEATH(static_cast<void>(model.name(x)), "called `Model::name` with variable 1, which was removed");
            EXPECT_DEATH(static_cast<void>(model.as_binary(x)),
                         "called `Model::as_binary` with variable 1, which was removed");
            EXPECT_DEATH(static_cast<void>(model.column_of(x)),
                         "called `Model::column_of` with variable 1, which was removed");
            EXPECT_DEATH(static_cast<void>(model.column_of(x.id())),
                         "called `Model::column_of` with variable 1, which was removed");
            EXPECT_DEATH(static_cast<void>(model.coefficient(small.c[1], x)),
                         "called `Model::coefficient` with variable 1, which was removed");
        }

        TEST(ModelRemoveDeathTest, EveryEditOfARemovedVariableDiesWithItsOwnName)
        {
            Small small;
            Model& model = small.model;
            const Variable x = small.x[1];
            model.remove(x);

            EXPECT_DEATH(model.set_bounds(x, Bounds::free()),
                         "called `Model::set_bounds` with variable 1, which was removed");
            EXPECT_DEATH(model.set_bounds(std::vector<Variable>{x}, std::vector<Bounds>{Bounds::free()}),
                         "called `Model::set_bounds` with variable 1, which was removed");
            EXPECT_DEATH(model.set_type(x, VariableType::kContinuous),
                         "called `Model::set_type` with variable 1, which was removed");
            EXPECT_DEATH(model.set_objective_coefficient(x, 1.0),
                         "called `Model::set_objective_coefficient` with variable 1, which was removed");
            EXPECT_DEATH(model.set_name(x, "y"), "called `Model::set_name` with variable 1, which was removed");
            EXPECT_DEATH(model.set_coefficient(small.c[0], x, 1.0),
                         "called `Model::set_coefficient` with variable 1, which was removed");
            EXPECT_DEATH(model.scale_column(x, 2.0), "called `Model::scale_column` with variable 1, which was removed");
            EXPECT_DEATH(model.add_constraint(x <= 1),
                         "called `Model::add_constraint` with an expression of variable 1, which was removed");
            EXPECT_DEATH(model.minimize(x + small.x[0]),
                         "called `Model::set_objective` with an expression of variable 1, which was removed");
            EXPECT_DEATH(model.replace_row(small.c[0], 2 * x),
                         "called `Model::replace_row` with an expression of variable 1, which was removed");
            EXPECT_DEATH(model.remove(x), "called `Model::remove` with variable 1, which was removed");
        }

        TEST(ModelRemoveDeathTest, EveryReadAndEditOfARemovedConstraintDiesWithItsOwnName)
        {
            Small small;
            Model& model = small.model;
            const ConstraintId c = small.c[2];
            model.remove(c);

            EXPECT_DEATH(static_cast<void>(model.bounds(c)),
                         "called `Model::bounds` with constraint 2, which was removed");
            EXPECT_DEATH(static_cast<void>(model.name(c)), "called `Model::name` with constraint 2, which was removed");
            EXPECT_DEATH(static_cast<void>(model.row_of(c)),
                         "called `Model::row_of` with constraint 2, which was removed");
            EXPECT_DEATH(static_cast<void>(model.coefficient(c, small.x[0])),
                         "called `Model::coefficient` with constraint 2, which was removed");
            EXPECT_DEATH(model.set_bounds(c, Bounds::free()),
                         "called `Model::set_bounds` with constraint 2, which was removed");
            EXPECT_DEATH(model.set_name(c, "d"), "called `Model::set_name` with constraint 2, which was removed");
            EXPECT_DEATH(model.set_coefficient(c, small.x[0], 1.0),
                         "called `Model::set_coefficient` with constraint 2, which was removed");
            EXPECT_DEATH(model.scale_row(c, 2.0), "called `Model::scale_row` with constraint 2, which was removed");
            EXPECT_DEATH(model.replace_row(c, small.x[0] + 0),
                         "called `Model::replace_row` with constraint 2, which was "
                         "removed");
            EXPECT_DEATH(model.remove(c), "called `Model::remove` with constraint 2, which was removed");
            EXPECT_DEATH(model.add_variable(VariableSpec{}, std::vector<Entry<ConstraintId>>{{.id = c, .value = 1.0}}),
                         "called `Model::add_variable` with constraint 2 in its column, which was removed");
        }

        TEST(ModelRemoveDeathTest, AViewOrABulkAddOfARemovedElementDiesWithItsOwnName)
        {
            Small small;
            Model& model = small.model;
            model.remove(small.x[1]);
            model.remove(small.c[0]);
            const std::expected<CompressedRows, MatrixBreach> rows =
                CompressedRows::make({0, 1}, {small.x[1].id()}, {1.0});
            ASSERT_TRUE(rows.has_value());
            const std::array<Bounds, 1> row_bounds = {Bounds::free()};
            const std::expected<CompressedColumns, MatrixBreach> columns =
                CompressedColumns::make({0, 1}, {small.c[0]}, {1.0});
            ASSERT_TRUE(columns.has_value());
            const std::array<VariableSpec, 1> specs = {VariableSpec{}};

            EXPECT_DEATH(static_cast<void>(model.rowwise()[small.c[0]]),
                         "called `RowwiseMatrix::operator\\[\\]` with constraint 0, which was removed");
            EXPECT_DEATH(static_cast<void>(model.columnwise()[small.x[1]]),
                         "called `ColumnwiseMatrix::operator\\[\\]` with variable 1, which was removed");
            EXPECT_DEATH(model.add_constraints(*rows, row_bounds),
                         "called `Model::add_constraints` with variable 1 at entry 0, which was removed");
            EXPECT_DEATH(model.add_variables(*columns, specs),
                         "called `Model::add_variables` with constraint 0 at entry 0, which was removed");
            EXPECT_DEATH(model.set_bounds(std::vector<ConstraintId>{small.c[0]}, std::vector<Bounds>{Bounds::free()}),
                         "called `Model::set_bounds` with constraint 0, which was removed");
        }

        TEST(ModelRemoveDeathTest, ARangeThatNamesAnElementTwiceOrADeadOneDies)
        {
            Small small;
            Model& model = small.model;
            const std::vector<Variable> twice = {small.x[2], small.x[0], small.x[2]};
            const std::vector<ConstraintId> repeated = {small.c[1], small.c[1]};
            const std::vector<Variable> never = {small.x[0], Variable(VariableId{9})};
            model.remove(small.c[0]);
            const std::vector<ConstraintId> dead = {small.c[1], small.c[0]};

            EXPECT_DEATH(model.remove(twice), "called `Model::remove` with variable 2 named twice");
            EXPECT_DEATH(model.remove(repeated), "called `Model::remove` with constraint 1 named twice");
            EXPECT_DEATH(model.remove(never),
                         "called `Model::remove` with variable 9, which was never given; 4 have been");
            EXPECT_DEATH(model.remove(dead), "called `Model::remove` with constraint 0, which was removed");
        }

        TEST(ModelRemoveDeathTest, RemovingAVariableFromInsideAPluralAddOfConstraintsDies)
        {
            Small small;
            Model& model = small.model;

            EXPECT_DEATH(model.add_constraints(std::views::iota(0, 2),
                                               [&](const int place)
            {
                if (place == 1)
                {
                    model.remove(small.x[3]);
                }
                return small.x[0] <= place;
            }),
                         "called `Model::remove` with variable 3 inside a plural add of constraints, whose rows "
                         "gathered so far name columns by where they stand");
        }

        TEST(ModelRemoveDeathTest, ARemovalFromAModelMovedFromDies)
        {
            Small small;
            const Model taken = std::move(small.model);

            // NOLINTNEXTLINE(bugprone-use-after-move): removing from a moved-from model is what is tested.
            EXPECT_DEATH(small.model.remove(small.x[0]), "called a member of a `Model` that was moved from");
        }

#endif

    } // namespace
} // namespace hylix

int main(int argc, char** argv)
{
    return hylix::testing::run_with_threadsafe_death_tests(argc, argv);
}
