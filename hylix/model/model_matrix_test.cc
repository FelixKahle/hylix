// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The matrix of a model, for the power user: read through both orientations, by id and by position; translated
// between ids and positions; added in bulk from compressed arrays and a column at a time; altered entry by entry,
// scaled and replaced; and a model made from arrays. Each is read back two ways, through the library's own views and
// through `highs_model_of`, which reads HiGHS directly.
//
// The tests of a model built through its members run twice: on a fresh model, where each id is its element's
// position, and on one that added and removed elements first, where ids and positions differ by a different amount
// per kind (`testing::ModelHistory`), so that a translation that took a table for the other, or an id for a position,
// fails. A model made from arrays has ids that are its positions, and is tested once.
//
// Every model that is solved here runs on two threads and has a time limit of ten seconds, far above what it needs.

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/lin_expr.h"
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
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/settings/log.h"
#include "hylix/solve/settings/run.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/statistics.h"
#include "hylix/solve/thread_count.h"
#include "hylix/testing/highs_model.h"
#include "hylix/testing/model_history.h"
#include "hylix/testing/threadsafe_death_tests.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;
        using testing::ModelHistory;
        using ::testing::UnorderedElementsAreArray;

        constexpr double kNan = std::numeric_limits<double>::quiet_NaN();

        // A set of rows cannot be handed where columns are asked, nor the reverse, nor a column over variables.
        template<typename Matrix>
        concept AddsConstraintsFrom = requires(Model& model, const Matrix& matrix, std::span<const Bounds> bounds) {
            model.add_constraints(matrix, bounds);
        };
        template<typename Matrix>
        concept AddsVariablesFrom = requires(Model& model, const Matrix& matrix, std::span<const VariableSpec> specs) {
            model.add_variables(matrix, specs);
        };
        template<typename Entries>
        concept AddsAVariableWith = requires(Model& model, const VariableSpec& spec, const Entries& entries) {
            model.add_variable(spec, entries);
        };
        template<typename Matrix>
        concept MakesAModelFromRows =
            requires(const Matrix& matrix, std::span<const Bounds> bounds, std::span<const VariableSpec> specs) {
                Model::from_rows(matrix, bounds, specs, ObjectiveSense::kMinimize);
            };
        template<typename Matrix>
        concept MakesAModelFromColumns =
            requires(const Matrix& matrix, std::span<const Bounds> bounds, std::span<const VariableSpec> specs) {
                Model::from_columns(matrix, specs, bounds, ObjectiveSense::kMinimize);
            };

        static_assert(AddsConstraintsFrom<CompressedRows> && !AddsConstraintsFrom<CompressedColumns>);
        static_assert(AddsVariablesFrom<CompressedColumns> && !AddsVariablesFrom<CompressedRows>);
        // The bulk add of variables gives handles, as every other add of variables does.
        static_assert(
            std::same_as<decltype(std::declval<Model&>().add_variables(std::declval<const CompressedColumns&>(),
                                                                       std::declval<std::span<const VariableSpec>>())),
                         VariableArray<1>>);
        static_assert(AddsAVariableWith<std::vector<Entry<ConstraintId>>>);
        static_assert(AddsAVariableWith<CompressedVector<ConstraintId>>);
        static_assert(!AddsAVariableWith<std::vector<Entry<VariableId>>>);
        static_assert(!AddsAVariableWith<CompressedVector<VariableId>>);
        static_assert(!AddsAVariableWith<std::vector<Entry<Row>>>);
        static_assert(MakesAModelFromRows<CompressedRows> && !MakesAModelFromRows<CompressedColumns>);
        static_assert(MakesAModelFromColumns<CompressedColumns> && !MakesAModelFromColumns<CompressedRows>);

        // A model whose log is off, that lived through `history`.
        Model quiet_model(const ModelHistory history)
        {
            Model model = testing::model_after(history);
            model.set(LogSettings::kOutput, false);
            return model;
        }

        // The specs of the four variables of the small model: within [0, 10], of the costs 1, 2, 3, 4.
        std::array<VariableSpec, 4> small_specs()
        {
            std::array<VariableSpec, 4> specs{};
            for (std::size_t place = 0; place < specs.size(); ++place)
            {
                specs.at(place) = VariableSpec{
                    .bounds = Bounds::between(0.0, 10.0),
                    .objective = static_cast<double>(place + 1),
                };
            }
            return specs;
        }

        // The bounds of the three constraints of the small model.
        std::array<Bounds, 3> small_bounds()
        {
            return {Bounds::at_most(4.0), Bounds::at_least(1.0), Bounds::between(5.0, 5.0)};
        }

        // Four variables and three constraints, added one by one:
        //   c0: x0 + 2 x2 <= 4
        //   c1: 3 x1 - x3 >= 1
        //   c2: x0 + x1 + x2 + x3 == 5
        // with the objective x0 + 2 x1 + 3 x2 + 4 x3 + 0.5, minimised.
        struct SmallModel
        {
            Model model;
            std::vector<Variable> x;
            std::vector<ConstraintId> c;

            explicit SmallModel(const ModelHistory history)
                : model(quiet_model(history))
            {
                for (const VariableSpec& spec : small_specs())
                {
                    x.push_back(model.add_variable(spec));
                }
                c.push_back(model.add_constraint(x[0] + 2.0 * x[2] <= 4.0));
                c.push_back(model.add_constraint(3.0 * x[1] - x[3] >= 1.0));
                c.push_back(model.add_constraint(x[0] + x[1] + x[2] + x[3] == 5.0));
                model.set_objective_offset(0.5);
            }
        };

        // The rows of the small model built on a model that lived through `history`, as compressed rows.
        CompressedRows small_rows(const ModelHistory history)
        {
            const std::size_t first = testing::variables_given_before(history);
            std::expected<CompressedRows, MatrixBreach> rows = CompressedRows::make(
                {0, 2, 4, 8},
                {VariableId{first}, VariableId{first + 2}, VariableId{first + 1}, VariableId{first + 3},
                 VariableId{first}, VariableId{first + 1}, VariableId{first + 2}, VariableId{first + 3}},
                {1.0, 2.0, 3.0, -1.0, 1.0, 1.0, 1.0, 1.0});
            EXPECT_TRUE(rows.has_value());
            return std::move(rows).value_or(CompressedRows{});
        }

        // The columns of the small model built on a model that lived through `history`, as compressed columns.
        CompressedColumns small_columns(const ModelHistory history)
        {
            const std::size_t first = testing::constraints_given_before(history);
            std::expected<CompressedColumns, MatrixBreach> columns = CompressedColumns::make(
                {0, 2, 4, 6, 8},
                {ConstraintId{first}, ConstraintId{first + 2}, ConstraintId{first + 1}, ConstraintId{first + 2},
                 ConstraintId{first}, ConstraintId{first + 2}, ConstraintId{first + 1}, ConstraintId{first + 2}},
                {1.0, 1.0, 3.0, 1.0, 2.0, 1.0, -1.0, 1.0});
            EXPECT_TRUE(columns.has_value());
            return std::move(columns).value_or(CompressedColumns{});
        }

        // One entry of a matrix, with both its ids.
        using Triple = std::tuple<std::size_t, std::size_t, double>;

        // Every entry of the matrix, read row-wise.
        std::vector<Triple> triples_by_row(Model& model)
        {
            const RowwiseMatrix rows = model.rowwise();
            std::vector<Triple> triples;
            for (const ConstraintId constraint : model.constraints())
            {
                for (const Entry<VariableId> entry : rows[constraint])
                {
                    triples.emplace_back(constraint.value(), entry.id.value(), entry.value);
                }
            }
            return triples;
        }

        // Every entry of the matrix, read column-wise.
        std::vector<Triple> triples_by_column(Model& model)
        {
            const ColumnwiseMatrix columns = model.columnwise();
            std::vector<Triple> triples;
            for (const Variable variable : model.variables())
            {
                for (const Entry<ConstraintId> entry : columns[variable])
                {
                    triples.emplace_back(entry.id.value(), variable.id().value(), entry.value);
                }
            }
            return triples;
        }

        // Makes the program of the probes of HiGHS, maximise 3 x0 + 2 x1 + 4 x2 - x3 over four rows, with the
        // presolve off and a time limit.
        struct Program
        {
            Model model;
            std::vector<Variable> x;
            std::vector<ConstraintId> c;

            explicit Program(const ModelHistory history)
                : model(quiet_model(history))
            {
                model.set(RunSettings::kPresolve, OnOffChoose::kOff);
                model.set(RunSettings::kThreads, ThreadCount::of(2));
                model.set(RunSettings::kTimeLimit, Limit<Seconds>::at(Seconds{10.0}));
                for (const double cost : {3.0, 2.0, 4.0, -1.0})
                {
                    x.push_back(model.add_variable(VariableSpec{
                        .objective = cost,
                    }));
                }
                c.push_back(model.add_constraint(x[0] + x[1] + 2.0 * x[2] <= 4.0));
                c.push_back(model.add_constraint(2.0 * x[0] + x[2] <= 5.0));
                c.push_back(model.add_constraint(x[0] + 3.0 * x[1] <= 6.0));
                c.push_back(model.add_constraint(x[0] + x[1] + x[2] <= 100.0));
                model.set_objective_sense(ObjectiveSense::kMaximize);
            }
        };

        // The objective and the simplex iterations of a solve, which must be optimal.
        struct Solved
        {
            double objective;
            std::int64_t iterations;
        };

        Solved solve_optimal(Model& model)
        {
            std::expected<SolveResult, SolveError> result = model.solve();
            EXPECT_TRUE(result.has_value());
            if (!result.has_value())
            {
                return Solved{
                    .objective = kNan,
                    .iterations = -1,
                };
            }
            const Optimal* const optimal = std::get_if<Optimal>(&result->outcome);
            EXPECT_NE(optimal, nullptr);
            return Solved{
                .objective = optimal == nullptr ? kNan : optimal->solution.objective(),
                .iterations = result->statistics.simplex_iterations,
            };
        }

        // The tests of the matrix of a model built through its members, run once per history.
        using ModelMatrixTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelMatrixTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        // Every add of a model is made for its effect and hands back what it added, which most callers never look at:
        // none is `[[nodiscard]]`, so each is a plain statement here, and the build, where a warning is an error, holds
        // that on both compilers. The one add that may be refused, `add_indicator`, answers an `std::expected` and is.
        TEST_P(ModelMatrixTest, EveryAddIsAPlainStatement)
        {
            Model model = new_model();
            model.add_variable();
            model.add_variable("x");
            model.add_variable(VariableSpec{.bounds = Bounds::between(0.0, 1.0)}, "y");
            model.add_binary();
            model.add_variables(Extents{2});
            model.add_variables(Extents{2}, "grid");
            model.add_binaries(Extents{2});
            model.add_variables(std::vector<int>{1, 2});
            model.add_variables(std::vector<int>{1, 2}, "map");
            model.add_variables(std::vector<int>{1, 2}, [](const int /*key*/)
            {
                return VariableSpec{};
            });
            model.add_binaries(std::vector<int>{1, 2});
            const Variable x = Variable(variable_id(0));
            const BinaryVariable b = BinaryVariable(variable_id(3));
            model.add_constraint(x <= 4);
            model.add_constraint(x >= 0, "floor");
            model.add_constraints(std::vector<int>{1, 2}, [x](const int bound)
            {
                return x <= bound;
            });
            model.add_constraints(Extents{2}, [x](const std::size_t place)
            {
                return x <= static_cast<double>(place);
            });
            model.add_constraints_by_key(std::vector<int>{1, 2}, [x](const int bound)
            {
                return x <= bound;
            });
            model.add_and(b, b);
            model.add_or(b, std::vector<Literal>{b});
            model.add_binary_and(b, !b);
            model.add_binary_and(std::vector<Literal>{b}, "both");
            model.add_binary_or(b);
            model.add_binary_or(std::vector<Literal>{b, !b});
            std::expected<CompressedRows, MatrixBreach> rows = CompressedRows::make({0, 1}, {x.id()}, {1.0});
            std::expected<CompressedColumns, MatrixBreach> columns =
                CompressedColumns::make({0, 1}, {constraint_id(0)}, {1.0});
            if (!rows.has_value() || !columns.has_value())
            {
                FAIL() << "`rows` and `columns` should be present";
            }
            model.add_constraints(*rows, std::array{Bounds::at_most(1.0)});
            model.add_variables(*columns, std::array{VariableSpec{}});
            model.add_variable(VariableSpec{}, std::array{Entry<ConstraintId>{.id = constraint_id(0), .value = 2.0}});

            EXPECT_EQ(model.variable_count(), std::size_t{24});
            EXPECT_EQ(model.constraint_count(), std::size_t{23});
        }

        TEST_P(ModelMatrixTest, ReadsEachRowByItsConstraint)
        {
            SmallModel small(GetParam());

            const RowwiseMatrix rows = small.model.rowwise();

            EXPECT_EQ(rows.row_count(), 3U);
            EXPECT_EQ(rows.nonzero_count(), 8U);
            EXPECT_THAT(rows[small.c[0]],
                        ElementsAre(Entry<VariableId>{variable_id(0), 1.0}, Entry<VariableId>{variable_id(2), 2.0}));
            EXPECT_THAT(rows[small.c[1]],
                        ElementsAre(Entry<VariableId>{variable_id(1), 3.0}, Entry<VariableId>{variable_id(3), -1.0}));
            EXPECT_EQ(rows[small.c[2]].size(), 4U);
        }

        TEST_P(ModelMatrixTest, ReadsEachColumnByItsVariable)
        {
            SmallModel small(GetParam());

            const ColumnwiseMatrix columns = small.model.columnwise();

            EXPECT_EQ(columns.column_count(), 4U);
            EXPECT_EQ(columns.nonzero_count(), 8U);
            EXPECT_THAT(
                columns[small.x[0]],
                ElementsAre(Entry<ConstraintId>{constraint_id(0), 1.0}, Entry<ConstraintId>{constraint_id(2), 1.0}));
            EXPECT_THAT(
                columns[small.x[3]],
                ElementsAre(Entry<ConstraintId>{constraint_id(1), -1.0}, Entry<ConstraintId>{constraint_id(2), 1.0}));
        }

        TEST_P(ModelMatrixTest, ReadsByPositionAsHighsHoldsIt)
        {
            SmallModel small(GetParam());
            const testing::HighsModel held = testing::highs_model_of(small.model);

            const RowwiseMatrix rows = small.model.rowwise();

            ASSERT_EQ(held.rows.size(), rows.row_count());
            for (const Row row : rows.rows())
            {
                std::vector<testing::HighsEntry> entries;
                for (const Entry<Column> entry : rows.vector(row))
                {
                    entries.push_back(testing::HighsEntry{
                        .column = entry.id.value(),
                        .value = entry.value,
                    });
                }
                EXPECT_THAT(entries, UnorderedElementsAreArray(held.rows.at(row.value()).entries));
            }
            EXPECT_THAT(rows.vector(Row{1}).positions(), ElementsAre(Column{1}, Column{3}));
            EXPECT_EQ(rows.starts().size(), 4U);
            EXPECT_EQ(rows.columns().size(), 8U);
        }

        TEST_P(ModelMatrixTest, BothOrientationsHoldOneSetOfEntries)
        {
            SmallModel small(GetParam());

            const std::vector<Triple> first_rows = triples_by_row(small.model);
            const std::vector<Triple> columns = triples_by_column(small.model);
            const std::vector<Triple> second_rows = triples_by_row(small.model);
            const std::vector<Triple> second_columns = triples_by_column(small.model);

            EXPECT_EQ(first_rows.size(), 8U);
            EXPECT_THAT(columns, UnorderedElementsAreArray(first_rows));
            EXPECT_THAT(second_rows, UnorderedElementsAreArray(first_rows));
            EXPECT_THAT(second_columns, UnorderedElementsAreArray(first_rows));
        }

        TEST_P(ModelMatrixTest, ReadingTheMatrixChangesNothingTheModelHolds)
        {
            SmallModel small(GetParam());
            const testing::HighsModel before = testing::highs_model_of(small.model);

            static_cast<void>(small.model.columnwise());
            static_cast<void>(small.model.rowwise());

            EXPECT_EQ(testing::highs_model_of(small.model), before);
        }

        TEST_P(ModelMatrixTest, TranslatesBetweenIdsAndPositions)
        {
            SmallModel small(GetParam());

            EXPECT_EQ(small.model.column_of(small.x[2]), Column{2});
            EXPECT_EQ(small.model.column_of(variable_id(3)), Column{3});
            EXPECT_EQ(small.model.variable_at(Column{1}).id(), small.x[1].id());
            EXPECT_EQ(small.model.row_of(small.c[2]), Row{2});
            EXPECT_EQ(small.model.constraint_at(Row{0}), small.c[0]);
        }

        TEST_P(ModelMatrixTest, ReadsACoefficientAndZeroWhereThereIsNone)
        {
            SmallModel small(GetParam());

            EXPECT_EQ(small.model.coefficient(small.c[1], small.x[3]), -1.0);
            EXPECT_EQ(small.model.coefficient(small.c[0], small.x[1]), 0.0);
        }

        TEST_P(ModelMatrixTest, AddingRowsFromArraysEqualsAddingThemOneByOne)
        {
            const SmallModel small(GetParam());
            Model bulk = quiet_model(GetParam());
            for (const VariableSpec& spec : small_specs())
            {
                bulk.add_variable(spec);
            }
            const std::array<Bounds, 3> bounds = small_bounds();

            const IdBlock<ConstraintId> block = bulk.add_constraints(small_rows(GetParam()), bounds);
            bulk.set_objective_offset(0.5);

            EXPECT_THAT(block, ElementsAre(constraint_id(0), constraint_id(1), constraint_id(2)));
            EXPECT_EQ(testing::highs_model_of(bulk), testing::highs_model_of(small.model));
        }

        TEST_P(ModelMatrixTest, AddingRowsFromArraysInsideAProjectionKeepsBothBlocks)
        {
            Model model = quiet_model(GetParam());
            const Variable x = model.add_variable();
            std::expected<CompressedRows, MatrixBreach> one_row = CompressedRows::make({0, 1}, {x.id()}, {1.0});
            ASSERT_TRUE(one_row.has_value());
            const std::array<Bounds, 1> inner_bounds = {Bounds::at_most(1.0)};
            std::vector<IdBlock<ConstraintId>> inner_blocks;

            const IdBlock<ConstraintId> outer = model.add_constraints(std::array<int, 2>{1, 2}, [&](const int scale)
            {
                inner_blocks.push_back(model.add_constraints(*one_row, inner_bounds));
                return static_cast<double>(scale) * x <= 10.0;
            });

            ASSERT_EQ(inner_blocks.size(), 2U);
            EXPECT_THAT(inner_blocks[0], ElementsAre(constraint_id(0)));
            EXPECT_THAT(inner_blocks[1], ElementsAre(constraint_id(1)));
            EXPECT_THAT(outer, ElementsAre(constraint_id(2), constraint_id(3)));
            EXPECT_EQ(model.coefficient(constraint_id(3), x), 2.0);
        }

        TEST_P(ModelMatrixTest, AddingColumnsFromArraysEqualsAddingThemOneByOne)
        {
            const SmallModel small(GetParam());
            Model bulk = quiet_model(GetParam());
            const std::array<Bounds, 3> bounds = small_bounds();
            for (const Bounds row : bounds)
            {
                const ConstraintId added = bulk.add_constraint(LinExpr() <= 0.0);
                bulk.set_bounds(added, row);
            }
            const std::array<VariableSpec, 4> specs = small_specs();

            const VariableArray<1> added = bulk.add_variables(small_columns(GetParam()), specs);
            bulk.set_objective_offset(0.5);

            EXPECT_THAT(added | std::views::transform(&Variable::id),
                        ElementsAre(variable_id(0), variable_id(1), variable_id(2), variable_id(3)));
            EXPECT_EQ(testing::highs_model_of(bulk), testing::highs_model_of(small.model));
        }

        TEST_P(ModelMatrixTest, AddingColumnsOfAnIntegerSpecMakesThemInteger)
        {
            SmallModel small(GetParam());
            std::expected<CompressedColumns, MatrixBreach> columns =
                CompressedColumns::make({0, 1, 1}, {small.c[0]}, {7.0});
            ASSERT_TRUE(columns.has_value());
            const std::array<VariableSpec, 2> specs = {
                VariableSpec{
                    .bounds = Bounds::between(0.0, 3.0),
                    .type = VariableType::kInteger,
                },
                VariableSpec{},
            };

            const VariableArray<1> added = small.model.add_variables(*columns, specs);

            EXPECT_EQ(small.model.type(added[0]), VariableType::kInteger);
            EXPECT_EQ(small.model.type(added[1]), VariableType::kContinuous);
            EXPECT_EQ(small.model.coefficient(small.c[0], added[0]), 7.0);
            EXPECT_TRUE(small.model.columnwise()[added[1].id()].empty());
        }

        TEST_P(ModelMatrixTest, AddsAVariableWithItsColumnAndItsName)
        {
            SmallModel small(GetParam());
            const std::vector<Entry<ConstraintId>> entries = {{small.c[2], 1.5}, {small.c[0], -2.0}};

            const Variable y = small.model.add_variable(VariableSpec{.objective = 9.0}, entries, "y");

            EXPECT_EQ(y.id(), variable_id(4));
            EXPECT_EQ(small.model.name(y), "y");
            EXPECT_EQ(small.model.objective_coefficient(y), 9.0);
            EXPECT_THAT(
                small.model.columnwise()[y],
                ElementsAre(Entry<ConstraintId>{constraint_id(0), -2.0}, Entry<ConstraintId>{constraint_id(2), 1.5}));
        }

        TEST_P(ModelMatrixTest, AddsAVariableWithAColumnFromAnyRangeOfEntries)
        {
            SmallModel small(GetParam());
            const CompressedColumns columns = small_columns(GetParam());
            const auto doubled = columns[3] |
                std::views::transform([](const Entry<ConstraintId> entry)
            {
                return Entry<ConstraintId>{
                    .id = entry.id,
                    .value = 2.0 * entry.value,
                };
            });

            const Variable y = small.model.add_variable(VariableSpec{}, doubled);
            const Variable z = small.model.add_variable(VariableSpec{}, std::vector<Entry<ConstraintId>>{});

            EXPECT_THAT(
                small.model.columnwise()[y],
                ElementsAre(Entry<ConstraintId>{constraint_id(1), -2.0}, Entry<ConstraintId>{constraint_id(2), 2.0}));
            EXPECT_TRUE(small.model.columnwise()[z].empty());
            EXPECT_EQ(small.model.name(y), std::nullopt);
        }

        // The column priced out: it costs more than it gains, so the optimum is kept, and a solve from the kept basis
        // takes no iteration, where a cold solve of the same model takes as many as the first.
        TEST_P(ModelMatrixTest, AVariableAddedWithItsColumnToASolvedProgramKeepsTheBasis)
        {
            Program warm(GetParam());
            const Solved first = solve_optimal(warm.model);
            ASSERT_GT(first.iterations, 0);
            const std::array<Entry<ConstraintId>, 2> column = {
                Entry<ConstraintId>{warm.c[0], 1.0},
                Entry<ConstraintId>{warm.c[1], 1.0},
            };
            warm.model.add_variable(VariableSpec{.objective = -5.0}, column);
            Program cold(GetParam());
            cold.model.add_variable(VariableSpec{.objective = -5.0}, column);

            const Solved warm_solve = solve_optimal(warm.model);
            const Solved cold_solve = solve_optimal(cold.model);

            EXPECT_NEAR(warm_solve.objective, cold_solve.objective, 1e-9);
            EXPECT_EQ(warm_solve.iterations, 0);
            EXPECT_LT(warm_solve.iterations, cold_solve.iterations);
        }

        TEST_P(ModelMatrixTest, SettingACoefficientAddsChangesAndRemovesAnEntry)
        {
            SmallModel small(GetParam());

            small.model.set_coefficient(small.c[0], small.x[1], 4.0);
            small.model.set_coefficient(small.c[0], small.x[2], -2.5);
            small.model.set_coefficient(small.c[0], small.x[0], 0.0);

            EXPECT_EQ(small.model.nonzero_count(), 8U);
            EXPECT_THAT(small.model.rowwise()[small.c[0]],
                        UnorderedElementsAreArray(
                            {Entry<VariableId>{variable_id(1), 4.0}, Entry<VariableId>{variable_id(2), -2.5}}));
            EXPECT_EQ(small.model.coefficient(small.c[0], small.x[0]), 0.0);
        }

        TEST_P(ModelMatrixTest, AFreshViewAfterEachEditIsRight)
        {
            SmallModel small(GetParam());
            const RowwiseMatrix before = small.model.rowwise();
            EXPECT_EQ(before[small.c[1]].size(), 2U);

            small.model.set_coefficient(small.c[1], small.x[0], 6.0);
            EXPECT_EQ(small.model.rowwise()[small.c[1]].size(), 3U);

            small.model.scale_row(small.c[1], 2.0);
            EXPECT_THAT(small.model.columnwise()[small.x[0]],
                        UnorderedElementsAreArray({Entry<ConstraintId>{constraint_id(0), 1.0},
                                                   Entry<ConstraintId>{constraint_id(1), 12.0},
                                                   Entry<ConstraintId>{constraint_id(2), 1.0}}));

            small.model.scale_column(small.x[0], 0.5);
            EXPECT_THAT(small.model.rowwise()[small.c[1]],
                        UnorderedElementsAreArray({Entry<VariableId>{variable_id(0), 6.0},
                                                   Entry<VariableId>{variable_id(1), 6.0},
                                                   Entry<VariableId>{variable_id(3), -2.0}}));
        }

        TEST_P(ModelMatrixTest, ScalingARowMultipliesItsEntriesAndItsBounds)
        {
            SmallModel small(GetParam());
            small.model.set_bounds(small.c[0], Bounds::between(1.0, 4.0));

            small.model.scale_row(small.c[0], 3.0);

            EXPECT_EQ(small.model.coefficient(small.c[0], small.x[0]), 3.0);
            EXPECT_EQ(small.model.coefficient(small.c[0], small.x[2]), 6.0);
            EXPECT_EQ(small.model.bounds(small.c[0]), Bounds::between(3.0, 12.0));
        }

        TEST_P(ModelMatrixTest, ScalingARowByANegativeFactorSwapsItsBounds)
        {
            SmallModel small(GetParam());

            small.model.scale_row(small.c[0], -2.0);
            small.model.scale_row(small.c[1], -1.0);

            EXPECT_EQ(small.model.coefficient(small.c[0], small.x[2]), -4.0);
            EXPECT_EQ(small.model.bounds(small.c[0]), Bounds::at_least(-8.0));
            EXPECT_EQ(small.model.bounds(small.c[1]), Bounds::at_most(-1.0));
        }

        TEST_P(ModelMatrixTest, ScalingAColumnMultipliesItsEntriesAndCostAndDividesItsBounds)
        {
            SmallModel small(GetParam());

            small.model.scale_column(small.x[2], 2.0);

            EXPECT_EQ(small.model.coefficient(small.c[0], small.x[2]), 4.0);
            EXPECT_EQ(small.model.coefficient(small.c[2], small.x[2]), 2.0);
            EXPECT_EQ(small.model.objective_coefficient(small.x[2]), 6.0);
            EXPECT_EQ(small.model.bounds(small.x[2]), Bounds::between(0.0, 5.0));
        }

        TEST_P(ModelMatrixTest, ScalingAColumnByANegativeFactorSwapsItsBounds)
        {
            SmallModel small(GetParam());
            small.model.set_bounds(small.x[2], Bounds::between(1.0, 4.0));

            small.model.scale_column(small.x[2], -2.0);

            EXPECT_EQ(small.model.bounds(small.x[2]), Bounds::between(-2.0, -0.5));
            EXPECT_EQ(small.model.objective_coefficient(small.x[2]), -6.0);
            EXPECT_EQ(small.model.coefficient(small.c[0], small.x[2]), -4.0);
        }

        TEST_P(ModelMatrixTest, ReplacingARowLeavesTheExpressionAndKeepsTheBounds)
        {
            SmallModel small(GetParam());
            const testing::HighsModel before = testing::highs_model_of(small.model);

            small.model.replace_row(small.c[0], 3.0 * small.x[1] + small.x[2] + small.x[1] - small.x[3] + small.x[3]);

            EXPECT_THAT(small.model.rowwise()[small.c[0]],
                        UnorderedElementsAreArray(
                            {Entry<VariableId>{variable_id(1), 4.0}, Entry<VariableId>{variable_id(2), 1.0}}));
            EXPECT_EQ(small.model.bounds(small.c[0]), Bounds::at_most(4.0));
            const testing::HighsModel after = testing::highs_model_of(small.model);
            EXPECT_EQ(after.rows.at(1), before.rows.at(1));
            EXPECT_EQ(after.rows.at(2), before.rows.at(2));
        }

        TEST_P(ModelMatrixTest, ReplacingARowWithAnExpressionOfAConstantMovesItIntoTheBounds)
        {
            SmallModel small(GetParam());

            small.model.replace_row(small.c[1], small.x[0] + 2.0);

            EXPECT_THAT(small.model.rowwise()[small.c[1]], ElementsAre(Entry<VariableId>{variable_id(0), 1.0}));
            EXPECT_EQ(small.model.bounds(small.c[1]), Bounds::at_least(-1.0));
        }

        TEST_P(ModelMatrixTest, ReplacingARowByItselfChangesNothing)
        {
            SmallModel small(GetParam());
            const testing::HighsModel before = testing::highs_model_of(small.model);

            small.model.replace_row(small.c[2], small.x[3] + small.x[2] + small.x[1] + small.x[0]);

            EXPECT_EQ(testing::highs_model_of(small.model), before);
        }

        TEST(ModelFromArraysTest, AModelFromRowsAndAModelFromColumnsAreTheModelBuiltOneByOne)
        {
            const SmallModel small(ModelHistory::kFresh);
            const std::array<Bounds, 3> bounds = small_bounds();
            const std::array<VariableSpec, 4> specs = small_specs();

            const Model by_rows =
                Model::from_rows(small_rows(ModelHistory::kFresh), bounds, specs, ObjectiveSense::kMinimize, 0.5);
            const Model by_columns =
                Model::from_columns(small_columns(ModelHistory::kFresh), specs, bounds, ObjectiveSense::kMinimize, 0.5);

            EXPECT_EQ(testing::highs_model_of(by_rows), testing::highs_model_of(small.model));
            EXPECT_EQ(testing::highs_model_of(by_columns), testing::highs_model_of(small.model));
            EXPECT_THAT(by_rows.variables() | std::views::transform(&Variable::id),
                        ElementsAre(VariableId{0}, VariableId{1}, VariableId{2}, VariableId{3}));
            EXPECT_THAT(by_columns.constraints(), ElementsAre(ConstraintId{0}, ConstraintId{1}, ConstraintId{2}));
        }

        TEST(ModelFromArraysTest, AModelFromArraysHoldsItsKindsAndSenseAndAcceptsMore)
        {
            std::expected<CompressedRows, MatrixBreach> rows =
                CompressedRows::make({0, 2}, {VariableId{1}, VariableId{0}}, {1.0, 1.0});
            ASSERT_TRUE(rows.has_value());
            const std::array<Bounds, 1> bounds = {Bounds::at_most(3.0)};
            const std::array<VariableSpec, 2> specs = {
                VariableSpec{
                    .bounds = Bounds::between(0.0, 2.0),
                    .type = VariableType::kInteger,
                    .objective = 1.0,
                },
                VariableSpec{
                    .objective = 1.0,
                },
            };

            Model model = Model::from_rows(*rows, bounds, specs, ObjectiveSense::kMaximize);
            model.set(LogSettings::kOutput, false);
            const Variable z =
                model.add_variable(VariableSpec{}, std::array<Entry<ConstraintId>, 1>{{{ConstraintId{0}, 2.0}}});

            EXPECT_EQ(model.objective_sense(), ObjectiveSense::kMaximize);
            EXPECT_EQ(model.objective_offset(), 0.0);
            EXPECT_EQ(model.type(Variable(VariableId{0})), VariableType::kInteger);
            EXPECT_EQ(model.type(Variable(VariableId{1})), VariableType::kContinuous);
            EXPECT_EQ(z.id(), VariableId{2});
            EXPECT_EQ(model.coefficient(ConstraintId{0}, z), 2.0);
            EXPECT_EQ(model.coefficient(ConstraintId{0}, Variable(VariableId{1})), 1.0);
        }

        // A model set up first, quiet and with settings of its own, is made from arrays and keeps what it was set.
        TEST(ModelFromArraysTest, AModelFromArraysIntoASetUpModelKeepsItsSettings)
        {
            const SmallModel small(ModelHistory::kFresh);
            const std::array<Bounds, 3> bounds = small_bounds();
            const std::array<VariableSpec, 4> specs = small_specs();
            Model rows_into;
            rows_into.set(LogSettings::kOutput, false);
            rows_into.set(RunSettings::kRandomSeed, 7);
            Model columns_into;
            columns_into.set(LogSettings::kOutput, false);
            columns_into.set(RunSettings::kRandomSeed, 11);

            const Model by_rows = Model::from_rows(small_rows(ModelHistory::kFresh), bounds, specs,
                                                   ObjectiveSense::kMinimize, 0.5, std::move(rows_into));
            const Model by_columns = Model::from_columns(small_columns(ModelHistory::kFresh), specs, bounds,
                                                         ObjectiveSense::kMinimize, 0.5, std::move(columns_into));

            EXPECT_EQ(testing::highs_model_of(by_rows), testing::highs_model_of(small.model));
            EXPECT_EQ(testing::highs_model_of(by_columns), testing::highs_model_of(small.model));
            EXPECT_FALSE(by_rows.get(LogSettings::kOutput));
            EXPECT_EQ(by_rows.get(RunSettings::kRandomSeed), 7);
            EXPECT_FALSE(by_columns.get(LogSettings::kOutput));
            EXPECT_EQ(by_columns.get(RunSettings::kRandomSeed), 11);
        }

        TEST(ModelFromArraysTest, AModelFromNoRowsHasItsVariables)
        {
            const std::array<VariableSpec, 2> specs{};

            const Model model = Model::from_rows(CompressedRows{}, {}, specs, ObjectiveSense::kMinimize);

            EXPECT_EQ(model.variable_count(), 2U);
            EXPECT_EQ(model.constraint_count(), 0U);
            EXPECT_EQ(model.nonzero_count(), 0U);
        }

#if HYLIX_ASSERTIONS_ON

        // The death tests of the matrix of a model built through its members, run once per history.
        using ModelMatrixDeathTest = testing::HistoryTest;

        INSTANTIATE_TEST_SUITE_P(Histories, ModelMatrixDeathTest, ::testing::ValuesIn(testing::kHistories),
                                 testing::history_name);

        constexpr double kInfinity = std::numeric_limits<double>::infinity();

        TEST_P(ModelMatrixDeathTest, AddingRowsWithBoundsOfAnotherCountDies)
        {
            SmallModel small(GetParam());
            const std::array<Bounds, 2> bounds = {Bounds::free(), Bounds::free()};

            EXPECT_DEATH(small.model.add_constraints(small_rows(GetParam()), bounds),
                         "called `Model::add_constraints` with 3 rows and 2 bounds");
        }

        TEST_P(ModelMatrixDeathTest, AddingRowsOfAVariableNeverGivenDies)
        {
            Model model = quiet_model(GetParam());
            model.add_variable();
            const std::array<Bounds, 3> bounds = small_bounds();

            EXPECT_DEATH(model.add_constraints(small_rows(GetParam()), bounds),
                         absl::StrCat("called `Model::add_constraints` with ", variable_id(2),
                                      " at entry 1, which was never given; ", variables_before() + 1, " have been"));
        }

        TEST_P(ModelMatrixDeathTest, AddingRowsOfABoundAtTheInfiniteBoundDies)
        {
            SmallModel small(GetParam());
            const std::array<Bounds, 3> lower = {Bounds::free(), Bounds::at_least(1e20), Bounds::free()};
            const std::array<Bounds, 3> upper = {Bounds::free(), Bounds::free(), Bounds::at_most(-1e20)};

            EXPECT_DEATH(small.model.add_constraints(small_rows(GetParam()), lower),
                         "called `Model::add_constraints` with the lower bound 1e\\+20 for the row at place 1, not "
                         "below the infinite bound 1e\\+20 of the model");
            EXPECT_DEATH(small.model.add_constraints(small_rows(GetParam()), upper),
                         "called `Model::add_constraints` with the upper bound -1e\\+20 for the row at place 2, not "
                         "above the negative of the infinite bound 1e\\+20 of the model");
        }

        TEST_P(ModelMatrixDeathTest, AddingRowsOfACoefficientAtTheLargeMatrixValueDies)
        {
            SmallModel small(GetParam());
            std::expected<CompressedRows, MatrixBreach> rows =
                CompressedRows::make({0, 2}, {variable_id(0), variable_id(1)}, {1.0, -1e15});
            ASSERT_TRUE(rows.has_value());
            const std::array<Bounds, 1> bounds = {Bounds::free()};

            EXPECT_DEATH(small.model.add_constraints(*rows, bounds),
                         "called `Model::add_constraints` with the value -1e\\+15 at entry 1, not below the large "
                         "matrix value 1e\\+15 of the model");
        }

        TEST_P(ModelMatrixDeathTest, AddingColumnsWithSpecsOfAnotherCountDies)
        {
            SmallModel small(GetParam());
            const std::array<VariableSpec, 1> specs{};

            EXPECT_DEATH(small.model.add_variables(small_columns(GetParam()), specs),
                         "called `Model::add_variables` with 4 columns and 1 specs");
        }

        TEST_P(ModelMatrixDeathTest, AddingColumnsOfASpecTheModelDoesNotTakeDies)
        {
            SmallModel small(GetParam());
            std::array<VariableSpec, 4> nan_cost = small_specs();
            nan_cost[2].objective = kNan;
            std::array<VariableSpec, 4> lower = small_specs();
            lower[1].bounds = Bounds::at_least(1e20);
            std::array<VariableSpec, 4> upper = small_specs();
            upper[3].bounds = Bounds::at_most(-1e20);

            EXPECT_DEATH(small.model.add_variables(small_columns(GetParam()), nan_cost),
                         "called `Model::add_variables` with the objective coefficient nan for the column at place 2");
            EXPECT_DEATH(small.model.add_variables(small_columns(GetParam()), lower),
                         "called `Model::add_variables` with the lower bound 1e\\+20 for the column at place 1, not "
                         "below the infinite bound 1e\\+20 of the model");
            EXPECT_DEATH(small.model.add_variables(small_columns(GetParam()), upper),
                         "called `Model::add_variables` with the upper bound -1e\\+20 for the column at place 3, not "
                         "above the negative of the infinite bound 1e\\+20 of the model");
        }

        TEST_P(ModelMatrixDeathTest, AddingColumnsOfALargeValueOrOfAConstraintNeverGivenDies)
        {
            SmallModel small(GetParam());
            std::expected<CompressedColumns, MatrixBreach> large =
                CompressedColumns::make({0, 1}, {constraint_id(0)}, {2e15});
            std::expected<CompressedColumns, MatrixBreach> alien =
                CompressedColumns::make({0, 1}, {constraint_id(5)}, {1.0});
            ASSERT_TRUE(large.has_value() && alien.has_value());
            const std::array<VariableSpec, 1> specs{};

            EXPECT_DEATH(small.model.add_variables(*large, specs),
                         "called `Model::add_variables` with the value 2e\\+15 at entry 0, not below the large matrix "
                         "value 1e\\+15 of the model");
            EXPECT_DEATH(small.model.add_variables(*alien, specs),
                         absl::StrCat("called `Model::add_variables` with ", constraint_id(5),
                                      " at entry 0, which was never given; ", constraints_before() + 3, " have been"));
        }

        TEST_P(ModelMatrixDeathTest, AddingAVariableOfASpecTheModelDoesNotTakeDies)
        {
            SmallModel small(GetParam());
            const std::vector<Entry<ConstraintId>> entries = {{small.c[0], 1.0}};

            EXPECT_DEATH(small.model.add_variable(VariableSpec{.objective = kNan}, entries),
                         "called `Model::add_variable` with the objective coefficient nan");
            EXPECT_DEATH(
                small.model.add_variable(VariableSpec{.bounds = Bounds::at_least(1e20)}, entries),
                "called `Model::add_variable` with the lower bound 1e\\+20, not below the infinite bound 1e\\+20 of "
                "the model");
            EXPECT_DEATH(
                small.model.add_variable(VariableSpec{.bounds = Bounds::at_most(-1e20)}, entries),
                "called `Model::add_variable` with the upper bound -1e\\+20, not above the negative of the infinite "
                "bound 1e\\+20 of the model");
        }

        TEST_P(ModelMatrixDeathTest, AddingAVariableWhoseColumnNamesAConstraintTwiceDies)
        {
            SmallModel small(GetParam());
            const std::vector<Entry<ConstraintId>> entries = {{small.c[1], 1.0}, {small.c[1], 2.0}};

            EXPECT_DEATH(
                small.model.add_variable(VariableSpec{}, entries),
                absl::StrCat("called `Model::add_variable` with a column that holds ", constraint_id(1), " twice"));
        }

        TEST_P(ModelMatrixDeathTest, AddingAVariableWhoseColumnHoldsANanOrALargeValueDies)
        {
            SmallModel small(GetParam());
            const std::vector<Entry<ConstraintId>> nan = {{small.c[0], 1.0}, {small.c[1], kNan}};
            const std::vector<Entry<ConstraintId>> large = {{small.c[2], -1e15}};

            EXPECT_DEATH(small.model.add_variable(VariableSpec{}, nan),
                         absl::StrCat("called `Model::add_variable` with the value nan for ", constraint_id(1),
                                      " in its column"));
            EXPECT_DEATH(small.model.add_variable(VariableSpec{}, large),
                         absl::StrCat("called `Model::add_variable` with the value -1e\\+15 for ", constraint_id(2),
                                      " in its column, not below the large matrix value 1e\\+15 of the model"));
        }

        TEST_P(ModelMatrixDeathTest, AddingAVariableWhoseColumnNamesAConstraintNeverGivenDies)
        {
            SmallModel small(GetParam());
            const std::vector<Entry<ConstraintId>> entries = {{constraint_id(7), 1.0}};

            EXPECT_DEATH(small.model.add_variable(VariableSpec{}, entries),
                         absl::StrCat("called `Model::add_variable` with ", constraint_id(7),
                                      " in its column, which was never given"));
        }

        TEST_P(ModelMatrixDeathTest, SettingACoefficientThatIsNotFiniteOrTooLargeDies)
        {
            SmallModel small(GetParam());

            EXPECT_DEATH(small.model.set_coefficient(small.c[0], small.x[1], kNan),
                         absl::StrCat("called `Model::set_coefficient` with the value nan for ", variable_id(1), " in ",
                                      constraint_id(0)));
            EXPECT_DEATH(small.model.set_coefficient(small.c[0], small.x[1], 2e15),
                         absl::StrCat("called `Model::set_coefficient` with the value 2e\\+15 for ", variable_id(1),
                                      " in ", constraint_id(0),
                                      ", not below the large matrix value 1e\\+15 of the model"));
        }

        TEST_P(ModelMatrixDeathTest, ScalingByZeroOrByAFactorThatIsNotFiniteDies)
        {
            SmallModel small(GetParam());

            EXPECT_DEATH(small.model.scale_row(small.c[0], 0.0),
                         absl::StrCat("called `Model::scale_row` with the factor 0 for ", constraint_id(0)));
            EXPECT_DEATH(small.model.scale_column(small.x[0], kInfinity),
                         absl::StrCat("called `Model::scale_column` with the factor inf for ", variable_id(0)));
        }

        TEST_P(ModelMatrixDeathTest, ScalingARowPastTheLimitsDies)
        {
            SmallModel small(GetParam());
            small.model.set_bounds(small.c[0], Bounds::between(1.0, 4.0));

            EXPECT_DEATH(small.model.scale_row(small.c[0], 1e20),
                         absl::StrCat("called `Model::scale_row` with the factor 1e\\+20 for ", constraint_id(0),
                                      ", which takes its lower bound to 1e\\+20, not below the infinite bound 1e\\+20 "
                                      "of the model in size"));
            EXPECT_DEATH(small.model.scale_row(small.c[0], -1e20),
                         absl::StrCat("called `Model::scale_row` with the factor -1e\\+20 for ", constraint_id(0),
                                      ", which takes its lower bound to -4e\\+20, not below the infinite bound 1e\\+20 "
                                      "of the model in size"));
            EXPECT_DEATH(small.model.scale_row(small.c[2], 1e20),
                         absl::StrCat("called `Model::scale_row` with the factor 1e\\+20 for ", constraint_id(2),
                                      ", which takes its lower bound to 5e\\+20"));
            EXPECT_DEATH(
                small.model.scale_row(small.c[1], 1e15),
                absl::StrCat(
                    "called `Model::scale_row` with the factor 1e\\+15 for ", constraint_id(1),
                    ", which takes a coefficient to 3e\\+15, not below the large matrix value 1e\\+15 of the model"));
        }

        // A finite upper bound scaled past the infinite bound would be taken by HiGHS as no bound: the row
        // `x0 + 2 x2 <= 4` scaled by 1e20 would hold every point.
        TEST_P(ModelMatrixDeathTest, ScalingARowsUpperBoundPastTheInfiniteBoundDies)
        {
            SmallModel small(GetParam());

            EXPECT_DEATH(small.model.scale_row(small.c[0], 1e20),
                         absl::StrCat("called `Model::scale_row` with the factor 1e\\+20 for ", constraint_id(0),
                                      ", which takes its upper bound to 4e\\+20, not below the infinite bound 1e\\+20 "
                                      "of the model in size"));
        }

        TEST_P(ModelMatrixDeathTest, ScalingAnIntegerColumnDies)
        {
            SmallModel small(GetParam());
            small.model.set_type(small.x[1], VariableType::kInteger);

            EXPECT_DEATH(small.model.scale_column(small.x[1], 2.0),
                         absl::StrCat("called `Model::scale_column` with ", variable_id(1), ", which is integer"));
        }

        TEST_P(ModelMatrixDeathTest, ScalingAColumnPastTheLimitsDies)
        {
            SmallModel small(GetParam());
            small.model.set_bounds(small.x[1], Bounds::between(1.0, 10.0));

            EXPECT_DEATH(small.model.scale_column(small.x[1], 1e-20),
                         absl::StrCat("called `Model::scale_column` with the factor 1e-20 for ", variable_id(1),
                                      ", which takes its lower bound to 1e\\+20, not below the infinite bound 1e\\+20 "
                                      "of the model in size"));
            EXPECT_DEATH(small.model.scale_column(small.x[2], 1e-20),
                         absl::StrCat("called `Model::scale_column` with the factor 1e-20 for ", variable_id(2),
                                      ", which takes its upper bound to 1e\\+21, not below the infinite bound 1e\\+20 "
                                      "of the model in size"));
            EXPECT_DEATH(small.model.scale_column(small.x[3], 1e20),
                         absl::StrCat("called `Model::scale_column` with the factor 1e\\+20 for ", variable_id(3),
                                      ", which takes its objective coefficient to 4e\\+20, not below the infinite cost "
                                      "1e\\+20 of the model in size"));
            EXPECT_DEATH(
                small.model.scale_column(small.x[1], 1e15),
                absl::StrCat(
                    "called `Model::scale_column` with the factor 1e\\+15 for ", variable_id(1),
                    ", which takes a coefficient to 3e\\+15, not below the large matrix value 1e\\+15 of the model"));
        }

        TEST_P(ModelMatrixDeathTest, ReplacingARowWithAConstantOrBoundsTheModelDoesNotTakeDies)
        {
            SmallModel small(GetParam());

            LinExpr big;
            big += 1e308;

            EXPECT_DEATH(small.model.replace_row(small.c[0], small.x[0] + big + big),
                         "called `Model::replace_row` with an expression whose constant is inf");
            EXPECT_DEATH(small.model.replace_row(small.c[1], small.x[0] - 1e20),
                         "called `Model::replace_row` with the lower bound 1e\\+20 once the constant is moved into it, "
                         "not below the infinite bound 1e\\+20 of the model");
            EXPECT_DEATH(small.model.replace_row(small.c[0], small.x[0] + 1e20),
                         "called `Model::replace_row` with the upper bound -1e\\+20 once the constant is moved into "
                         "it, not above the negative of the infinite bound 1e\\+20 of the model");
        }

        TEST_P(ModelMatrixDeathTest, ReplacingARowWithACoefficientThatIsNotFiniteOrTooLargeDies)
        {
            SmallModel small(GetParam());

            EXPECT_DEATH(small.model.replace_row(small.c[0], 1e308 * small.x[0] + 1e308 * small.x[0]),
                         absl::StrCat("called `Model::replace_row` with an expression whose merged coefficient of ",
                                      variable_id(0), " is inf"));
            EXPECT_DEATH(small.model.replace_row(small.c[0], 2e15 * small.x[1]),
                         absl::StrCat("called `Model::replace_row` with an expression whose merged coefficient of ",
                                      variable_id(1),
                                      " is 2e\\+15, not below the large matrix value 1e\\+15 of the model"));
        }

        TEST(ModelFromArraysDeathTest, AModelFromRowsWithAVariablePastItsSpecsDies)
        {
            const std::array<Bounds, 3> bounds = small_bounds();
            const std::array<VariableSpec, 3> specs{};

            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), bounds, specs,
                                                            ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with variable 3 at entry 3, past the 3 variables");
        }

        TEST(ModelFromArraysDeathTest, AModelFromArraysIntoAModelThatGaveAnIdDies)
        {
            const std::array<Bounds, 3> bounds = small_bounds();
            const std::array<VariableSpec, 4> specs = small_specs();

            EXPECT_DEATH(
                {
                    Model into;
                    into.add_variable();
                    static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), bounds, specs,
                                                       ObjectiveSense::kMinimize, 0.0, std::move(into)));
                },
                "called `Model::from_rows` with a model that has given 1 variables and 0 constraints");
            EXPECT_DEATH(
                {
                    Model into;
                    into.add_constraint(Bounds::free());
                    static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), specs, bounds,
                                                          ObjectiveSense::kMinimize, 0.0, std::move(into)));
                },
                "called `Model::from_columns` with a model that has given 0 variables and 1 constraints");
        }

        TEST(ModelFromArraysDeathTest, AModelFromRowsWithBoundsOfAnotherCountDies)
        {
            const std::array<Bounds, 2> bounds = {Bounds::free(), Bounds::free()};
            const std::array<VariableSpec, 4> specs = small_specs();

            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), bounds, specs,
                                                            ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with 3 rows and 2 bounds");
        }

        TEST(ModelFromArraysDeathTest, AModelFromRowsOfDataANewModelDoesNotTakeDies)
        {
            std::expected<CompressedRows, MatrixBreach> large = CompressedRows::make({0, 1}, {VariableId{0}}, {1e15});
            ASSERT_TRUE(large.has_value());
            const std::array<Bounds, 1> one_bound = {Bounds::free()};
            const std::array<VariableSpec, 1> one_spec{};
            const std::array<Bounds, 3> bounds = small_bounds();
            const std::array<VariableSpec, 4> specs = small_specs();
            std::array<Bounds, 3> row_lower = bounds;
            row_lower[1] = Bounds::at_least(1e20);
            std::array<Bounds, 3> row_upper = bounds;
            row_upper[0] = Bounds::at_most(-1e20);
            std::array<VariableSpec, 4> lower = specs;
            lower[0].bounds = Bounds::at_least(1e20);
            std::array<VariableSpec, 4> upper = specs;
            upper[1].bounds = Bounds::at_most(-1e20);
            std::array<VariableSpec, 4> cost = specs;
            cost[3].objective = kNan;

            EXPECT_DEATH(static_cast<void>(Model::from_rows(*large, one_bound, one_spec, ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with the value 1e\\+15 at entry 0, not below the large matrix "
                         "value 1e\\+15 of the model");
            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), row_lower, specs,
                                                            ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with the lower bound 1e\\+20 for the row at place 1");
            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), row_upper, specs,
                                                            ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with the upper bound -1e\\+20 for the row at place 0");
            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), bounds, lower,
                                                            ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with the lower bound 1e\\+20 for the variable at place 0");
            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), bounds, upper,
                                                            ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with the upper bound -1e\\+20 for the variable at place 1");
            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), bounds, cost,
                                                            ObjectiveSense::kMinimize)),
                         "called `Model::from_rows` with the objective coefficient nan for the variable at place 3");
            EXPECT_DEATH(static_cast<void>(Model::from_rows(small_rows(ModelHistory::kFresh), bounds, specs,
                                                            ObjectiveSense::kMinimize, kNan)),
                         "called `Model::from_rows` with the offset nan");
        }

        TEST(ModelFromArraysDeathTest, AModelFromColumnsWithAConstraintPastItsBoundsDies)
        {
            const std::array<Bounds, 2> bounds = {Bounds::free(), Bounds::free()};
            const std::array<VariableSpec, 4> specs = small_specs();

            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), specs, bounds,
                                                               ObjectiveSense::kMinimize)),
                         "called `Model::from_columns` with constraint 2 at entry 1, past the 2 constraints");
        }

        TEST(ModelFromArraysDeathTest, AModelFromColumnsWithSpecsOfAnotherCountDies)
        {
            const std::array<Bounds, 3> bounds = small_bounds();
            const std::array<VariableSpec, 3> specs{};

            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), specs, bounds,
                                                               ObjectiveSense::kMinimize)),
                         "called `Model::from_columns` with 4 columns and 3 specs");
        }

        TEST(ModelFromArraysDeathTest, AModelFromColumnsOfDataANewModelDoesNotTakeDies)
        {
            std::expected<CompressedColumns, MatrixBreach> large =
                CompressedColumns::make({0, 1}, {ConstraintId{0}}, {-1e15});
            ASSERT_TRUE(large.has_value());
            const std::array<Bounds, 1> one_bound = {Bounds::free()};
            const std::array<VariableSpec, 1> one_spec{};
            const std::array<Bounds, 3> bounds = small_bounds();
            const std::array<VariableSpec, 4> specs = small_specs();
            std::array<Bounds, 3> row_lower = bounds;
            row_lower[2] = Bounds::at_least(1e20);
            std::array<Bounds, 3> row_upper = bounds;
            row_upper[1] = Bounds::at_most(-1e20);
            std::array<VariableSpec, 4> lower = specs;
            lower[2].bounds = Bounds::at_least(1e20);
            std::array<VariableSpec, 4> upper = specs;
            upper[0].bounds = Bounds::at_most(-1e20);
            std::array<VariableSpec, 4> cost = specs;
            cost[1].objective = kInfinity;

            EXPECT_DEATH(
                static_cast<void>(Model::from_columns(*large, one_spec, one_bound, ObjectiveSense::kMinimize)),
                "called `Model::from_columns` with the value -1e\\+15 at entry 0, not below the large matrix value "
                "1e\\+15 of the model");
            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), specs, row_lower,
                                                               ObjectiveSense::kMinimize)),
                         "called `Model::from_columns` with the lower bound 1e\\+20 for the row at place 2");
            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), specs, row_upper,
                                                               ObjectiveSense::kMinimize)),
                         "called `Model::from_columns` with the upper bound -1e\\+20 for the row at place 1");
            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), lower, bounds,
                                                               ObjectiveSense::kMinimize)),
                         "called `Model::from_columns` with the lower bound 1e\\+20 for the variable at place 2");
            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), upper, bounds,
                                                               ObjectiveSense::kMinimize)),
                         "called `Model::from_columns` with the upper bound -1e\\+20 for the variable at place 0");
            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), cost, bounds,
                                                               ObjectiveSense::kMinimize)),
                         "called `Model::from_columns` with the objective coefficient inf for the variable at place 1");
            EXPECT_DEATH(static_cast<void>(Model::from_columns(small_columns(ModelHistory::kFresh), specs, bounds,
                                                               ObjectiveSense::kMinimize, kInfinity)),
                         "called `Model::from_columns` with the offset inf");
        }

        TEST_P(ModelMatrixDeathTest, ReadingTheMatrixOfAModelMovedFromDies)
        {
            Model model = quiet_model(GetParam());
            const Model moved = std::move(model);

            // NOLINTBEGIN(bugprone-use-after-move): what a moved-from model does is what is tested.
            EXPECT_DEATH(static_cast<void>(model.rowwise()), "called a member of a `Model` that was moved from");
            EXPECT_DEATH(static_cast<void>(model.columnwise()), "called a member of a `Model` that was moved from");
            // NOLINTEND(bugprone-use-after-move)
        }

        // Every member of the matrix that takes an id or a position checks it first, in its own name.
        TEST_P(ModelMatrixDeathTest, EveryMemberThatTakesAnIdOrAPositionNamesItself)
        {
            SmallModel small(GetParam());
            const Variable foreign(variable_id(9));
            const ConstraintId alien = constraint_id(3);

            EXPECT_DEATH(static_cast<void>(small.model.coefficient(alien, small.x[0])),
                         absl::StrCat("called `Model::coefficient` with ", constraint_id(3),
                                      ", which was never given; ", constraints_before() + 3, " have been"));
            EXPECT_DEATH(static_cast<void>(small.model.coefficient(small.c[0], foreign)),
                         absl::StrCat("called `Model::coefficient` with ", variable_id(9), ", which was never given; ",
                                      variables_before() + 4, " have been"));
            EXPECT_DEATH(static_cast<void>(small.model.column_of(foreign)),
                         absl::StrCat("called `Model::column_of` with ", variable_id(9), ", which was never given"));
            EXPECT_DEATH(static_cast<void>(small.model.column_of(variable_id(9))),
                         absl::StrCat("called `Model::column_of` with ", variable_id(9), ", which was never given"));
            EXPECT_DEATH(static_cast<void>(small.model.row_of(alien)),
                         absl::StrCat("called `Model::row_of` with ", constraint_id(3), ", which was never given"));
            EXPECT_DEATH(static_cast<void>(small.model.variable_at(Column{4})),
                         "called `Model::variable_at` with column 4, past the 4 live columns");
            EXPECT_DEATH(static_cast<void>(small.model.constraint_at(Row{3})),
                         "called `Model::constraint_at` with row 3, past the 3 live rows");
            EXPECT_DEATH(
                small.model.set_coefficient(alien, small.x[0], 1.0),
                absl::StrCat("called `Model::set_coefficient` with ", constraint_id(3), ", which was never given"));
            EXPECT_DEATH(
                small.model.set_coefficient(small.c[0], foreign, 1.0),
                absl::StrCat("called `Model::set_coefficient` with ", variable_id(9), ", which was never given"));
            EXPECT_DEATH(small.model.scale_row(alien, 2.0),
                         absl::StrCat("called `Model::scale_row` with ", constraint_id(3), ", which was never given"));
            EXPECT_DEATH(small.model.scale_column(foreign, 2.0),
                         absl::StrCat("called `Model::scale_column` with ", variable_id(9), ", which was never given"));
            EXPECT_DEATH(
                small.model.replace_row(alien, small.x[0]),
                absl::StrCat("called `Model::replace_row` with ", constraint_id(3), ", which was never given"));
            EXPECT_DEATH(small.model.replace_row(small.c[0], small.x[0] + foreign),
                         absl::StrCat("called `Model::replace_row` with an expression of ", variable_id(9),
                                      ", which was never given"));
        }

        TEST_P(ModelMatrixDeathTest, AViewOfTheMatrixNamesItselfWhereAnIdOrAPositionIsNotTheModels)
        {
            SmallModel small(GetParam());
            const RowwiseMatrix rows = small.model.rowwise();

            EXPECT_DEATH(static_cast<void>(rows[constraint_id(3)]),
                         absl::StrCat("called `RowwiseMatrix::operator\\[\\]` with ", constraint_id(3),
                                      ", which was never given; ", constraints_before() + 3, " have been"));
            EXPECT_DEATH(static_cast<void>(rows.vector(Row{3})),
                         "called `RowwiseMatrix::vector` with row 3, past the 3 rows");

            const ColumnwiseMatrix columns = small.model.columnwise();

            EXPECT_DEATH(static_cast<void>(columns[variable_id(4)]),
                         absl::StrCat("called `ColumnwiseMatrix::operator\\[\\]` with ", variable_id(4),
                                      ", which was never given; ", variables_before() + 4, " have been"));
            EXPECT_DEATH(static_cast<void>(columns.vector(Column{4})),
                         "called `ColumnwiseMatrix::vector` with column 4, past the 4 columns");
        }

#endif
    } // namespace
} // namespace hylix

int main(int argc, char** argv)
{
    return hylix::testing::run_with_threadsafe_death_tests(argc, argv);
}
