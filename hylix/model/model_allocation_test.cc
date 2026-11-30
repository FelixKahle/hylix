// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// That a row added through the model costs no allocation beyond what HiGHS itself makes for the same row. HiGHS
// copies a row it is handed into vectors of its own, so `addRow` allocates on every call; what is held here is that
// the library adds nothing to that once its own buffers have grown. A twin `Highs`, given the same calls with the
// same data in the same order, is the measure, so that its vectors have grown as the model's have.

#include <array>
#include <cstddef>
#include <ranges>
#include <vector>

#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/literal.h"
#include "hylix/model/model.h"
#include "hylix/model/variable_spec.h"
#include "hylix/testing/counting_new.h"

namespace hylix
{
    namespace
    {

        using testing::Allocations;
        using testing::allocations_on_this_thread;

        constexpr std::size_t kColumns = 40;

        // The row `x[i] + 2 x[i+1] - x[i+2] <= i + 5`, its columns wrapped within the model's.
        struct RowData
        {
            std::array<HighsInt, 3> columns;
            std::array<double, 3> values;
            double upper;
        };

        RowData row_data(const std::size_t row)
        {
            // Exact: each column is below `kColumns`.
            const auto first = static_cast<HighsInt>(row % (kColumns - 2));
            return RowData{
                .columns = {first, first + 1, first + 2},
                .values = {1.0, 2.0, -1.0},
                .upper = static_cast<double>(row + 5),
            };
        }

        // Adds the row `row` to the model, and the same row to the twin.
        void add_to_both(Model& model, const VariableArray<1>& x, Highs& twin, const std::size_t row)
        {
            const std::size_t first = row % (kColumns - 2);

            model.add_constraint(x[first] + 2 * x[first + 1] - x[first + 2] <= static_cast<double>(row + 5));
            const RowData data = row_data(row);
            ASSERT_EQ(twin.addRow(-kHighsInf, data.upper, 3, data.columns.data(), data.values.data()),
                      HighsStatus::kOk);
        }

        TEST(ModelAllocationTest, AddingARowAllocatesNothingBeyondWhatHighsAllocatesForIt)
        {
            Model model;
            const VariableArray<1> x = model.add_variables(Extents{kColumns});
            Highs twin;
            const std::vector<double> costs(kColumns, 0.0);
            const std::vector<double> lower(kColumns, 0.0);
            const std::vector<double> upper(kColumns, kHighsInf);
            ASSERT_EQ(twin.addCols(static_cast<HighsInt>(kColumns), costs.data(), lower.data(), upper.data(), 0,
                                   nullptr, nullptr, nullptr),
                      HighsStatus::kOk);
            // The library's own tables grow geometrically, as HiGHS's vectors do. After 100 rows they hold room for
            // 128, so the row measured grows none of them, and what is measured is the cost of a row alone.
            constexpr std::size_t kWarmRows = 100;
            for (std::size_t row = 0; row < kWarmRows; ++row)
            {
                add_to_both(model, x, twin, row);
            }

            const std::size_t first = kWarmRows % (kColumns - 2);
            const Allocations before_model = allocations_on_this_thread();

            model.add_constraint(x[first] + 2 * x[first + 1] - x[first + 2] <= static_cast<double>(kWarmRows + 5));
            const Allocations by_model = allocations_on_this_thread() - before_model;
            const RowData data = row_data(kWarmRows);
            const Allocations before_twin = allocations_on_this_thread();
            ASSERT_EQ(twin.addRow(-kHighsInf, data.upper, 3, data.columns.data(), data.values.data()),
                      HighsStatus::kOk);
            const Allocations by_highs = allocations_on_this_thread() - before_twin;

            EXPECT_EQ(by_model, by_highs);
            EXPECT_EQ(model.constraint_count(), twin.getNumRow());
        }

        // The rows `first` to `first + count - 1` of `row_data`, as one compressed block for `addRows`.
        struct RowBlock
        {
            std::vector<double> lower;
            std::vector<double> upper;
            std::vector<HighsInt> starts;
            std::vector<HighsInt> columns;
            std::vector<double> values;
        };

        RowBlock row_block(const std::size_t first, const std::size_t count)
        {
            RowBlock block;
            for (std::size_t row = first; row < first + count; ++row)
            {
                const RowData data = row_data(row);
                block.lower.push_back(-kHighsInf);
                block.upper.push_back(data.upper);
                // Exact: the entries are three per row, far below `2^31`.
                block.starts.push_back(static_cast<HighsInt>(block.columns.size()));
                block.columns.insert(block.columns.end(), data.columns.begin(), data.columns.end());
                block.values.insert(block.values.end(), data.values.begin(), data.values.end());
            }
            return block;
        }

        // Adds the rows `first` to `first + count - 1` to the model in one plural add.
        void add_batch(Model& model, const VariableArray<1>& x, const std::size_t first, const std::size_t count)
        {
            model.add_constraints(std::views::iota(first, first + count), [&](const std::size_t row)
            {
                const std::size_t column = row % (kColumns - 2);
                return x[column] + 2 * x[column + 1] - x[column + 2] <= static_cast<double>(row + 5);
            });
        }

        // Hands `block` to the twin in one `addRows`.
        void add_block(Highs& twin, const RowBlock& block)
        {
            // Exact: the counts are far below `2^31`.
            ASSERT_EQ(twin.addRows(static_cast<HighsInt>(block.lower.size()), block.lower.data(), block.upper.data(),
                                   static_cast<HighsInt>(block.columns.size()), block.starts.data(),
                                   block.columns.data(), block.values.data()),
                      HighsStatus::kOk);
        }

        TEST(ModelAllocationTest, AddingABatchOfRowsAllocatesNothingBeyondWhatHighsAllocatesForIt)
        {
            Model model;
            const VariableArray<1> x = model.add_variables(Extents{kColumns});
            Highs twin;
            const std::vector<double> costs(kColumns, 0.0);
            const std::vector<double> lower(kColumns, 0.0);
            const std::vector<double> upper(kColumns, kHighsInf);
            ASSERT_EQ(twin.addCols(static_cast<HighsInt>(kColumns), costs.data(), lower.data(), upper.data(), 0,
                                   nullptr, nullptr, nullptr),
                      HighsStatus::kOk);
            // Twenty batches of ten rows leave the library's own tables room for 256 rows, so the batch measured
            // grows none of them.
            constexpr std::size_t kBatch = 10;
            constexpr std::size_t kWarmBatches = 20;
            for (std::size_t batch = 0; batch < kWarmBatches; ++batch)
            {
                add_batch(model, x, batch * kBatch, kBatch);
                add_block(twin, row_block(batch * kBatch, kBatch));
            }
            const RowBlock measured = row_block(kWarmBatches * kBatch, kBatch);

            const Allocations before_model = allocations_on_this_thread();
            add_batch(model, x, kWarmBatches * kBatch, kBatch);
            const Allocations by_model = allocations_on_this_thread() - before_model;
            const Allocations before_twin = allocations_on_this_thread();
            add_block(twin, measured);
            const Allocations by_highs = allocations_on_this_thread() - before_twin;

            EXPECT_EQ(by_model, by_highs);
            EXPECT_EQ(model.constraint_count(), twin.getNumRow());
        }

        // A model of `kColumns` variables within `[0, 10]` and a binary after them, and its twin of the same columns.
        struct IndicatedModels
        {
            Model model;
            VariableArray<1> x;
            BinaryVariable b;
            Highs twin;
        };

        // Makes the models of `IndicatedModels`.
        void make_indicated(IndicatedModels& made)
        {
            const std::vector<double> costs(kColumns + 1, 0.0);
            const std::vector<double> lower(kColumns + 1, 0.0);
            std::vector<double> upper(kColumns + 1, 10.0);
            upper.back() = 1.0;
            ASSERT_EQ(made.twin.addCols(static_cast<HighsInt>(kColumns + 1), costs.data(), lower.data(), upper.data(),
                                        0, nullptr, nullptr, nullptr),
                      HighsStatus::kOk);
            ASSERT_EQ(made.twin.changeColIntegrality(static_cast<HighsInt>(kColumns), HighsVarType::kInteger),
                      HighsStatus::kOk);
        }

        // The indicator `b -> x[i] + 2 x[i+1] - x[i+2] <= 5`, its columns wrapped within the model's: the greatest
        // value of its expression is 30, so its row is the expression plus `25 b` at most 30.
        void add_indicator_to_both(IndicatedModels& made, const std::size_t row)
        {
            const std::size_t first = row % (kColumns - 2);
            const auto added =
                made.model.add_indicator(made.b, made.x[first] + 2 * made.x[first + 1] - made.x[first + 2] <= 5);
            ASSERT_TRUE(added.has_value());
            // Exact: each column is below `kColumns`.
            const auto column = static_cast<HighsInt>(first);
            const std::array<HighsInt, 4> columns = {column, column + 1, column + 2, static_cast<HighsInt>(kColumns)};
            const std::array<double, 4> values = {1.0, 2.0, -1.0, 25.0};
            const HighsInt start = 0;
            const double row_lower = -kHighsInf;
            const double row_upper = 30.0;
            ASSERT_EQ(made.twin.addRows(1, &row_lower, &row_upper, 4, &start, columns.data(), values.data()),
                      HighsStatus::kOk);
        }

        TEST(ModelAllocationTest, TheActivityBoundsOfAnExpressionAllocateNothingOnceTheBuffersHaveGrown)
        {
            Model model;
            const VariableArray<1> x =
                model.add_variables(Extents{kColumns}, VariableSpec{.bounds = Bounds::between(0.0, 10.0)});
            for (std::size_t warm = 0; warm < 4; ++warm)
            {
                static_cast<void>(model.activity_bounds(x[0] + 2 * x[1] - x[2] + x[0]));
            }

            const Allocations before = allocations_on_this_thread();
            const Bounds bounds = model.activity_bounds(x[0] + 2 * x[1] - x[2] + x[0]);
            const Allocations by_model = allocations_on_this_thread() - before;

            EXPECT_EQ(by_model, Allocations{});
            EXPECT_EQ(bounds, Bounds::between(-10.0, 40.0));
        }

        TEST(ModelAllocationTest, AnIndicatorAllocatesNothingBeyondWhatHighsAllocatesForItsRow)
        {
            IndicatedModels made;
            made.x = made.model.add_variables(Extents{kColumns}, VariableSpec{.bounds = Bounds::between(0.0, 10.0)});
            made.b = made.model.add_binary();
            ASSERT_NO_FATAL_FAILURE(make_indicated(made));
            // As for the rows above: after 100 the library's tables hold room for 128, and its row buffer and
            // accumulator have grown to the row.
            constexpr std::size_t kWarmRows = 100;
            for (std::size_t row = 0; row < kWarmRows; ++row)
            {
                ASSERT_NO_FATAL_FAILURE(add_indicator_to_both(made, row));
            }

            const std::size_t first = kWarmRows % (kColumns - 2);
            const Allocations before_model = allocations_on_this_thread();
            const auto added =
                made.model.add_indicator(made.b, made.x[first] + 2 * made.x[first + 1] - made.x[first + 2] <= 5);
            const Allocations by_model = allocations_on_this_thread() - before_model;
            const auto column = static_cast<HighsInt>(first);
            const std::array<HighsInt, 4> columns = {column, column + 1, column + 2, static_cast<HighsInt>(kColumns)};
            const std::array<double, 4> values = {1.0, 2.0, -1.0, 25.0};
            const HighsInt start = 0;
            const double row_lower = -kHighsInf;
            const double row_upper = 30.0;
            const Allocations before_twin = allocations_on_this_thread();
            ASSERT_EQ(made.twin.addRows(1, &row_lower, &row_upper, 4, &start, columns.data(), values.data()),
                      HighsStatus::kOk);
            const Allocations by_highs = allocations_on_this_thread() - before_twin;

            ASSERT_TRUE(added.has_value());
            EXPECT_EQ(by_model, by_highs);
            EXPECT_EQ(made.model.constraint_count(), made.twin.getNumRow());
        }

    } // namespace
} // namespace hylix
