// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsCallback.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsOptions.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/model/HighsModel.h"
#include "highs/util/HighsInt.h"
#include "highs/util/HighsSparseMatrix.h"

#include "hylix/backend/backend.h"
#include "hylix/backend/conversions.h"
#include "hylix/backend/highs_status.h"
#include "hylix/backend/position_table.h"
#include "hylix/backend/thread_scheduler.h"
#include "hylix/backend/thread_stage.h"
#include "hylix/constraint/bounds.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/columnwise_matrix.h"
#include "hylix/matrix/compressed_matrix.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/matrix_arrays.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/rowwise_matrix.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/row_buffer.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/events.h"
#include "hylix/solve/incumbent.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/run_positions.h"
#include "hylix/solve/statistics.h"
#include "hylix/solve/stop_conditions.h"

// The backend hands HiGHS arrays of `std::int32_t` where it asks for `HighsInt`, which the build makes the same type.
static_assert(std::is_same_v<HighsInt, std::int32_t>, "hylix is written for a HiGHS whose HighsInt is std::int32_t");

namespace hylix
{
    namespace
    {
        // The interrupt types of HiGHS, one per method that asks whether to go on.
        constexpr std::array<int, 4> kInterruptTypes = {
            kCallbackSimplexInterrupt,
            kCallbackIpmInterrupt,
            kCallbackMipInterrupt,
            kCallbackQpInterrupt,
        };

        // A count HiGHS told, which it marks unknown with a negative number.
        template<typename N>
            requires(std::is_integral_v<N> && std::is_signed_v<N>)
        std::optional<std::int64_t> told_count(const N count)
        {
            if (count < 0)
            {
                return std::nullopt;
            }
            return std::int64_t{count};
        }

        // A number HiGHS told, which it marks unknown with an infinity.
        std::optional<double> told_number(const double value)
        {
            if (!std::isfinite(value))
            {
                return std::nullopt;
            }
            return value;
        }

        // What HiGHS tells through the interrupt type `type`, `elapsed` after the solve started, of a run whose model
        // `scaling` scaled: the objective and the dual bound of the model as given.
        Progress progress_of(const int type, const HighsCallbackOutput& output, const Seconds elapsed,
                             const UserScaling scaling)
        {
            Progress progress{
                .phase = Phase::kSimplex,
                .elapsed = elapsed,
                .simplex_iterations = std::nullopt,
                .barrier_iterations = std::nullopt,
                .quadratic_iterations = std::nullopt,
                .objective = std::nullopt,
                .lp_iterations = std::nullopt,
                .mip = std::nullopt,
            };
            switch (type)
            {
            case kCallbackSimplexInterrupt:
                progress.simplex_iterations = told_count(output.simplex_iteration_count);
                break;
            case kCallbackIpmInterrupt:
                progress.phase = Phase::kBarrier;
                progress.barrier_iterations = told_count(output.ipm_iteration_count);
                break;
            case kCallbackMipInterrupt:
                progress.phase = Phase::kTreeSearch;
                progress.objective = told_number(scaling.unscaled_objective(output.objective_function_value));
                progress.lp_iterations = told_count(output.mip_total_lp_iterations);
                progress.mip = MipProgress{
                    .nodes = output.mip_node_count,
                    .dual_bound = scaling.unscaled_objective(output.mip_dual_bound),
                    .gap = output.mip_gap,
                };
                break;
            case kCallbackQpInterrupt:
                progress.phase = Phase::kQuadratic;
                progress.quadratic_iterations = told_count(output.qpasm_iteration_count);
                progress.objective = told_number(scaling.unscaled_objective(output.objective_function_value));
                break;
            default:
                DCHECK(false) << "highs should ask whether to go on only through an interrupt type; it asked through "
                              << type;
                break;
            }
            return progress;
        }

        // HiGHS's three arrays of its matrix, each cut to the entries it holds, with `vector_count` vectors in the
        // orientation it holds.
        struct HeldArrays
        {
            // The start of each vector and the end of the last.
            std::span<const std::int32_t> starts;
            // The index of each entry.
            std::span<const std::int32_t> indices;
            // The value of each entry.
            std::span<const double> values;
        };

        // The arrays of `matrix`, which holds `vector_count` vectors in its orientation.
        HeldArrays arrays_of(const HighsSparseMatrix& matrix, const std::size_t vector_count)
        {
            DCHECK(matrix.start_.size() == vector_count + 1)
                << "highs should hold one start more than its " << vector_count << " vectors; it holds "
                << matrix.start_.size();
            // In range, by the check above.
            const std::int32_t end = matrix.start_[vector_count];
            // Exact: not negative, by the check.
            const auto nonzeros = static_cast<std::size_t>(end);
            DCHECK(end >= 0 && nonzeros <= matrix.index_.size() && nonzeros <= matrix.value_.size())
                << "highs should hold an index and a value for each of its " << end << " entries; it holds "
                << matrix.index_.size() << " and " << matrix.value_.size();

            return HeldArrays{
                .starts = std::span<const std::int32_t>(matrix.start_).first(vector_count + 1),
                .indices = std::span<const std::int32_t>(matrix.index_).first(nonzeros),
                .values = std::span<const double>(matrix.value_).first(nonzeros),
            };
        }

        // Reads the entries of the vector `vector` of the orientation of `V`, by the positions of the other, from
        // `matrix`: the vector alone where `matrix` holds that orientation, `held_as_vectors`; every vector of the
        // other orientation where it holds that one.
        template<typename V, typename P>
            requires(Index<V> && Index<P>)
        void read_vector(const HighsSparseMatrix& matrix, const bool held_as_vectors, const std::size_t vector_count,
                         const std::size_t other_count, const V vector, std::vector<Entry<P>>& entries)
        {
            entries.clear();
            if (held_as_vectors)
            {
                const HeldArrays held = arrays_of(matrix, vector_count);
                for (const Entry<P> entry : MatrixArrays<V, P>(held.starts, held.indices, held.values).vector(vector))
                {
                    entries.push_back(entry);
                }
                return;
            }

            const HeldArrays held = arrays_of(matrix, other_count);
            const MatrixArrays<P, V> arrays(held.starts, held.indices, held.values);
            for (std::size_t other = 0; other < other_count; ++other)
            {
                for (const Entry<V> entry : arrays.vector(P{other}))
                {
                    if (entry.id == vector)
                    {
                        entries.push_back(Entry<P>{
                            .id = P{other},
                            .value = entry.value,
                        });
                    }
                }
            }
        }

        // The largest absolute value of `entries`; 0 where there are none.
        template<typename P>
            requires(Index<P>)
        double largest_of(const std::vector<Entry<P>>& entries)
        {
            double largest = 0.0;
            for (const Entry<P> entry : entries)
            {
                largest = std::max(largest, std::abs(entry.value));
            }
            return largest;
        }

        // The ids of `ids` as indices of HiGHS.
        template<typename I>
            requires(Index<I>)
        std::vector<HighsInt> highs_indices_of(const std::span<const I> ids)
        {
            std::vector<HighsInt> indices;
            indices.reserve(ids.size());
            for (const I id : ids)
            {
                indices.push_back(as_highs_index(id.value()));
            }
            return indices;
        }

        // The starts of `matrix` as HiGHS's `passModel` takes them: one per vector, as indices of HiGHS.
        template<typename I>
            requires(Index<I>)
        std::vector<HighsInt> highs_starts_of(const CompressedMatrix<I>& matrix)
        {
            const std::span<const std::size_t> starts = matrix.starts();
            std::vector<HighsInt> held;
            held.reserve(matrix.vector_count());
            for (std::size_t vector = 0; vector < matrix.vector_count(); ++vector)
            {
                DCHECK(vector < starts.size())
                    << "a vector, " << vector << ", should have a start among the " << starts.size() << " held";
                held.push_back(as_highs_index(starts[vector]));
            }
            return held;
        }

        // A count HiGHS holds, as a `std::size_t`.
        std::size_t as_count(const HighsInt count)
        {
            DCHECK(count >= 0) << "a count highs holds should not be negative; it is " << count;

            // Exact: not negative, by the check above.
            return static_cast<std::size_t>(count);
        }

        // The user scaling `options` ask of a run.
        UserScaling user_scaling_of(const HighsOptions& options)
        {
            return UserScaling{
                .bound_exponent = options.user_bound_scale,
                .objective_exponent = options.user_objective_scale,
            };
        }

        // Writes into `unscaled` the point `scaled` of the model scaled by `scaling`, as a point of the model as
        // given: each value of a continuous column of `integrality`, empty where every column is, divided by
        // `2^b`.
        void unscale_point(const std::span<const double> scaled, const std::vector<HighsVarType>& integrality,
                           const UserScaling scaling, std::vector<double>& unscaled)
        {
            DCHECK(integrality.empty() || integrality.size() == scaled.size())
                << "highs should hold a kind for each of the " << scaled.size() << " columns or none; it holds "
                << integrality.size();

            unscaled.assign(scaled.begin(), scaled.end());
            for (std::size_t column = 0; column < unscaled.size(); ++column)
            {
                DCHECK(integrality.empty() || column < integrality.size())
                    << "the column " << column << " should have a kind among the " << integrality.size() << " held";
                if (integrality.empty() || integrality[column] == HighsVarType::kContinuous)
                {
                    unscaled[column] = std::ldexp(unscaled[column], -scaling.bound_exponent);
                }
            }
        }

        // Whether a run under `conditions` has a condition that can hold: a token that can be stopped, a deadline or
        // a function.
        bool can_hold(const StopConditions& conditions)
        {
            return conditions.token.stop_possible() || conditions.deadline.has_value() || conditions.poll != nullptr;
        }
    } // namespace

    Backend::Backend() = default;

    Backend::~Backend() = default;

    double Backend::large_matrix_value() const
    {
        return highs_.getOptions().large_matrix_value;
    }

    double Backend::infinite_bound() const
    {
        return highs_.getOptions().infinite_bound;
    }

    double Backend::infinite_cost() const
    {
        return highs_.getOptions().infinite_cost;
    }

    bool Backend::takes_lower_bound(const double lower) const
    {
        return lower < infinite_bound();
    }

    bool Backend::takes_upper_bound(const double upper) const
    {
        return upper > -infinite_bound();
    }

    std::size_t Backend::constraints_given() const
    {
        std::size_t count = rows_.given_count();
        for (std::size_t depth = 0; depth < batch_depth_; ++depth)
        {
            DCHECK(depth < batches_.size())
                << "an open batch, " << depth << ", should be one of the " << batches_.size() << " kept";
            count += batches_[depth].lower.size();
        }
        return count;
    }

    std::size_t Backend::nonzeros_given() const
    {
        const HighsInt held = highs_.getNumNz();
        DCHECK(held >= 0) << "highs should hold a count of nonzeros that is not negative; it holds " << held;
        // Exact: not negative, by the check above.
        auto count = static_cast<std::size_t>(held);
        for (std::size_t depth = 0; depth < batch_depth_; ++depth)
        {
            DCHECK(depth < batches_.size())
                << "an open batch, " << depth << ", should be one of the " << batches_.size() << " kept";
            count += batches_[depth].values.size();
        }
        return count;
    }

    IdBlock<VariableId> Backend::add_columns(const std::size_t count, const VariableSpec& spec)
    {
        column_costs_.assign(count, spec.objective);
        column_lower_.assign(count, spec.bounds.lower());
        column_upper_.assign(count, spec.bounds.upper());
        column_kinds_.assign(count, highs_variable_type(spec.type));
        return send_columns(count, spec.type == VariableType::kInteger, 0);
    }

    IdBlock<VariableId> Backend::add_columns(const std::span<const VariableSpec> specs)
    {
        return send_columns(specs.size(), fill_column_specs(specs), 0);
    }

    IdBlock<VariableId> Backend::add_columns(const CompressedColumns& columns,
                                             const std::span<const VariableSpec> specs)
    {
        DCHECK(specs.size() == columns.vector_count())
            << "called `Backend::add_columns` with " << columns.vector_count() << " columns and " << specs.size()
            << " specs";

        const bool any_integer = fill_column_specs(specs);
        column_starts_.clear();
        column_rows_.clear();
        column_values_.clear();
        for (const CompressedVector<ConstraintId> column : columns)
        {
            column_starts_.push_back(as_highs_index(column_rows_.size()));
            for (const Entry<ConstraintId> entry : column)
            {
                column_rows_.push_back(as_highs_index(rows_.position_of(entry.id).value()));
                column_values_.push_back(entry.value);
            }
        }
        return send_columns(specs.size(), any_integer, column_values_.size());
    }

    VariableId Backend::add_column(const VariableSpec& spec, const std::span<const Entry<ConstraintId>> entries)
    {
        const bool any_integer = fill_column_specs(std::span<const VariableSpec>(&spec, 1));
        column_starts_.assign(1, 0);
        column_rows_.clear();
        column_values_.clear();
        for (const Entry<ConstraintId> entry : entries)
        {
            column_rows_.push_back(as_highs_index(rows_.position_of(entry.id).value()));
            column_values_.push_back(entry.value);
        }
        return send_columns(1, any_integer, column_values_.size()).front();
    }

    bool Backend::fill_column_specs(const std::span<const VariableSpec> specs)
    {
        column_costs_.clear();
        column_lower_.clear();
        column_upper_.clear();
        column_kinds_.clear();
        bool any_integer = false;
        for (const VariableSpec& spec : specs)
        {
            column_costs_.push_back(spec.objective);
            column_lower_.push_back(spec.bounds.lower());
            column_upper_.push_back(spec.bounds.upper());
            column_kinds_.push_back(highs_variable_type(spec.type));
            any_integer = any_integer || spec.type == VariableType::kInteger;
        }
        return any_integer;
    }

    IdBlock<VariableId> Backend::send_columns(const std::size_t count, const bool any_integer,
                                              const std::size_t entry_count)
    {
        if (count == 0)
        {
            return IdBlock<VariableId>(VariableId{columns_.given_count()}, 0);
        }

        const HighsInt first = as_highs_index(columns_.live_count());
        if (entry_count == 0)
        {
            check_edit_accepted(highs_.addCols(as_highs_index(count), column_costs_.data(), column_lower_.data(),
                                               column_upper_.data(), 0, nullptr, nullptr, nullptr));
        }
        else
        {
            DCHECK(column_starts_.size() == count && column_rows_.size() == entry_count &&
                   column_values_.size() == entry_count)
                << "the scratch of " << count << " columns of " << entry_count << " entries should hold "
                << column_starts_.size() << " starts, " << column_rows_.size() << " rows and " << column_values_.size()
                << " values";
            check_edit_accepted(highs_.addCols(as_highs_index(count), column_costs_.data(), column_lower_.data(),
                                               column_upper_.data(), as_highs_index(entry_count), column_starts_.data(),
                                               column_rows_.data(), column_values_.data()));
        }
        if (any_integer)
        {
            check_edit_accepted(highs_.changeColsIntegrality(first, as_highs_index(columns_.live_count() + count - 1),
                                                             column_kinds_.data()));
        }

        const IdBlock<VariableId> block = columns_.add(count);
        assembly_.resize(columns_.live_count());
        return block;
    }

    AssembledRow Backend::assemble(const std::span<const BufferedTerm> terms) const
    {
        for (const BufferedTerm& term : terms)
        {
            assembly_.add(columns_.position_of(term.variable), term.coefficient);
        }

        merged_columns_.clear();
        merged_values_.clear();
        assembly_.emit(merged_columns_, merged_values_);
        return AssembledRow{
            .columns = merged_columns_,
            .values = merged_values_,
        };
    }

    VariableId Backend::variable_of_entry(const std::size_t entry) const
    {
        DCHECK(entry < merged_columns_.size()) << "called `Backend::variable_of_entry` with the entry " << entry
                                               << ", past the " << merged_columns_.size() << " of the merged row";
        const std::int32_t column = merged_columns_[entry];
        DCHECK(column >= 0) << "a column of a merged row, " << column << ", should not be negative";

        // Exact: not negative, by the check above.
        return columns_.id_at(Column{static_cast<std::size_t>(column)});
    }

    ConstraintId Backend::add_assembled_row(const Bounds bounds)
    {
        check_edit_accepted(highs_.addRow(bounds.lower(), bounds.upper(), as_highs_index(merged_columns_.size()),
                                          merged_columns_.data(), merged_values_.data()));
        return rows_.add(1).front();
    }

    std::size_t Backend::batch_row_count() const
    {
        DCHECK(batch_depth_ > 0 && batch_depth_ <= batches_.size())
            << "called `Backend::batch_row_count` with " << batch_depth_ << " batches open of " << batches_.size();

        return batches_[batch_depth_ - 1].lower.size();
    }

    void Backend::open_batch()
    {
        if (batch_depth_ == batches_.size())
        {
            batches_.emplace_back();
        }
        DCHECK(batch_depth_ < batches_.size())
            << "the batch opened, " << batch_depth_ << ", should be one of the " << batches_.size() << " kept";

        RowBatch& batch = batches_[batch_depth_];
        batch.starts.clear();
        batch.columns.clear();
        batch.values.clear();
        batch.lower.clear();
        batch.upper.clear();
        ++batch_depth_;
    }

    void Backend::gather_assembled_row(const Bounds bounds)
    {
        DCHECK(batch_depth_ > 0 && batch_depth_ <= batches_.size())
            << "called `Backend::gather_assembled_row` with " << batch_depth_ << " batches open of " << batches_.size();

        RowBatch& batch = batches_[batch_depth_ - 1];
        batch.starts.push_back(as_highs_index(batch.columns.size()));
        batch.columns.insert(batch.columns.end(), merged_columns_.begin(), merged_columns_.end());
        batch.values.insert(batch.values.end(), merged_values_.begin(), merged_values_.end());
        batch.lower.push_back(bounds.lower());
        batch.upper.push_back(bounds.upper());
    }

    void Backend::gather_rows(const CompressedRows& rows, const std::span<const Bounds> bounds)
    {
        DCHECK(batch_depth_ > 0 && batch_depth_ <= batches_.size())
            << "called `Backend::gather_rows` with " << batch_depth_ << " batches open of " << batches_.size();
        DCHECK(bounds.size() == rows.vector_count()) << "called `Backend::gather_rows` with " << rows.vector_count()
                                                     << " rows and " << bounds.size() << " bounds";

        RowBatch& batch = batches_[batch_depth_ - 1];
        batch.starts.reserve(batch.starts.size() + rows.vector_count());
        batch.columns.reserve(batch.columns.size() + rows.entry_count());
        batch.values.reserve(batch.values.size() + rows.entry_count());
        batch.lower.reserve(batch.lower.size() + rows.vector_count());
        batch.upper.reserve(batch.upper.size() + rows.vector_count());
        for (std::size_t place = 0; place < rows.vector_count(); ++place)
        {
            DCHECK(place < bounds.size())
                << "a row, " << place << ", should have bounds among the " << bounds.size() << " given";
            batch.starts.push_back(as_highs_index(batch.columns.size()));
            for (const Entry<VariableId> entry : rows[place])
            {
                batch.columns.push_back(as_highs_index(columns_.position_of(entry.id).value()));
                batch.values.push_back(entry.value);
            }
            batch.lower.push_back(bounds[place].lower());
            batch.upper.push_back(bounds[place].upper());
        }
    }

    IdBlock<ConstraintId> Backend::close_batch()
    {
        DCHECK(batch_depth_ > 0 && batch_depth_ <= batches_.size())
            << "called `Backend::close_batch` with " << batch_depth_ << " batches open of " << batches_.size();

        --batch_depth_;
        const RowBatch& batch = batches_[batch_depth_];
        const std::size_t count = batch.lower.size();
        if (count == 0)
        {
            return IdBlock<ConstraintId>(ConstraintId{rows_.given_count()}, 0);
        }

        check_edit_accepted(highs_.addRows(as_highs_index(count), batch.lower.data(), batch.upper.data(),
                                           as_highs_index(batch.columns.size()), batch.starts.data(),
                                           batch.columns.data(), batch.values.data()));
        return rows_.add(count);
    }

    void Backend::remove_columns(const std::span<const VariableId> variables)
    {
        DCHECK(batch_depth_ == 0) << "called `Backend::remove_columns` with " << batch_depth_ << " batches open";

        if (variables.empty())
        {
            return;
        }
        fill_removal_mask(columns_, variables);
        check_edit_accepted(highs_.deleteCols(removal_mask_.data()));
        columns_.remove(removal_mask_);
        assembly_.resize(columns_.live_count());
        DCHECK(as_highs_index(columns_.live_count()) == highs_.getNumCol())
            << "highs should hold a column per live variable after a removal; it holds " << highs_.getNumCol()
            << " for " << columns_.live_count();
        rebuild_where_names_were_emptied();
    }

    void Backend::remove_rows(const std::span<const ConstraintId> constraints)
    {
        if (constraints.empty())
        {
            return;
        }
        fill_removal_mask(rows_, constraints);
        check_edit_accepted(highs_.deleteRows(removal_mask_.data()));
        rows_.remove(removal_mask_);
        DCHECK(as_highs_index(rows_.live_count()) == highs_.getNumRow())
            << "highs should hold a row per live constraint after a removal; it holds " << highs_.getNumRow() << " for "
            << rows_.live_count();
        rebuild_where_names_were_emptied();
    }

    void Backend::rebuild_where_names_were_emptied()
    {
        // HiGHS's check of a model's bounds, at every run, reads the name of an element whose bounds cross through the
        // data of its names (`assessLp`, `assessBounds`), whether or not the vector holds a name per element. A
        // removal of every element of a kind empties that vector and keeps its buffer, and an add extends it only
        // where it is not empty: so the data is not null and holds no name, and the read goes past its end. A copy
        // of the model holds no buffer for an empty vector.
        const auto emptied = [](const std::vector<std::string>& names)
        {
            return names.empty() && names.data() != nullptr;
        };
        const HighsLp& lp = highs_.getLp();
        if (!emptied(lp.col_names_) && !emptied(lp.row_names_))
        {
            return;
        }

        // `passModel` clears the solution, the start and the basis besides what it replaces, and keeps the settings
        // and the callback; a removal ends the solution and the start too, and keeps the basis where no basic column
        // and no nonbasic row went, so the basis is handed back.
        const HighsBasis basis = highs_.getBasis();
        check_edit_accepted(highs_.passModel(HighsModel(highs_.getModel())));
        if (basis.valid)
        {
            check_edit_accepted(highs_.setBasis(basis));
        }
    }

    template<typename I, typename P>
        requires(Index<I> && Index<P>)
    void Backend::fill_removal_mask(const PositionTable<I, P>& table, const std::span<const I> ids)
    {
        removal_mask_.assign(table.live_count(), 0);
        for (const I id : ids)
        {
            const std::size_t position = table.position_of(id).value();
            DCHECK(position < removal_mask_.size() && removal_mask_[position] == 0)
                << "a removed " << id << " should stand at a position of the " << removal_mask_.size()
                << " live ones, named once";
            removal_mask_[position] = 1;
        }
    }

    void Backend::replace_costs_with_assembled()
    {
        const std::size_t count = columns_.live_count();
        if (count == 0)
        {
            return;
        }

        column_costs_.assign(count, 0.0);
        for (std::size_t entry = 0; entry < merged_columns_.size(); ++entry)
        {
            DCHECK(entry < merged_values_.size())
                << "a merged row should hold a value for each of its " << merged_columns_.size() << " columns";
            const std::int32_t column = merged_columns_[entry];
            // Exact: a column of a merged row is not negative.
            const auto index = static_cast<std::size_t>(column);
            DCHECK(column >= 0 && index < count)
                << "a column of a merged row, " << column << ", should lie within the " << count << " columns";
            column_costs_[index] = merged_values_[entry];
        }
        check_edit_accepted(highs_.changeColsCost(0, as_highs_index(count - 1), column_costs_.data()));
    }

    void Backend::replace_assembled_row(const Row row)
    {
        read_row(row, replaced_row_);
        replacing_row_.clear();
        for (std::size_t entry = 0; entry < merged_columns_.size(); ++entry)
        {
            DCHECK(entry < merged_values_.size() && merged_columns_[entry] >= 0)
                << "a merged row should hold a value for each of its " << merged_columns_.size()
                << " columns, each not negative";
            replacing_row_.push_back(Entry<Column>{
                // Exact: not negative, by the check above.
                .id = Column{static_cast<std::size_t>(merged_columns_[entry])},
                .value = merged_values_[entry],
            });
        }
        std::ranges::sort(replaced_row_, {}, &Entry<Column>::id);
        std::ranges::sort(replacing_row_, {}, &Entry<Column>::id);

        // The value at `column` of a row sorted by column; absent where it holds none.
        const auto value_at = [](const std::vector<Entry<Column>>& sorted, const Column column) -> std::optional<double>
        {
            const auto found = std::ranges::lower_bound(sorted, column, {}, &Entry<Column>::id);
            if (found == sorted.end() || found->id != column)
            {
                return std::nullopt;
            }
            return found->value;
        };
        const HighsInt highs_row = as_highs_index(row.value());
        for (const Entry<Column> held : replaced_row_)
        {
            if (!value_at(replacing_row_, held.id).has_value())
            {
                check_edit_accepted(highs_.changeCoeff(highs_row, as_highs_index(held.id.value()), 0.0));
            }
        }
        for (const Entry<Column> entry : replacing_row_)
        {
            if (value_at(replaced_row_, entry.id) != entry.value)
            {
                check_edit_accepted(highs_.changeCoeff(highs_row, as_highs_index(entry.id.value()), entry.value));
            }
        }
    }

    RowwiseMatrix Backend::rowwise()
    {
        // It cannot fail: `Highs::ensureRowwise` (`Highs.h`) converts and answers `kOk` whatever it holds.
        highs_.ensureRowwise();
        const HighsSparseMatrix& matrix = highs_.getLp().a_matrix_;
        DCHECK(matrix.isRowwise()) << "highs should hold its matrix row-wise once asked to";

        const HeldArrays held = arrays_of(matrix, rows_.live_count());
        return RowwiseMatrix(RowwiseMatrix::Parts{
            .starts = held.starts,
            .columns = held.indices,
            .values = held.values,
            .variables = columns_.ids(),
            .row_positions = rows_.positions(),
        });
    }

    ColumnwiseMatrix Backend::columnwise()
    {
        // It cannot fail: `Highs::ensureColwise` (`Highs.h`) converts and answers `kOk` whatever it holds.
        highs_.ensureColwise();
        const HighsSparseMatrix& matrix = highs_.getLp().a_matrix_;
        DCHECK(matrix.isColwise()) << "highs should hold its matrix column-wise once asked to";

        const HeldArrays held = arrays_of(matrix, columns_.live_count());
        return ColumnwiseMatrix(ColumnwiseMatrix::Parts{
            .starts = held.starts,
            .rows = held.indices,
            .values = held.values,
            .constraints = rows_.ids(),
            .column_positions = columns_.positions(),
        });
    }

    double Backend::largest_in_row(const Row row) const
    {
        std::vector<Entry<Column>> entries;
        read_row(row, entries);
        return largest_of(entries);
    }

    double Backend::largest_in_column(const Column column) const
    {
        std::vector<Entry<Row>> entries;
        read_column(column, entries);
        return largest_of(entries);
    }

    void Backend::read_row(const Row row, std::vector<Entry<Column>>& entries) const
    {
        const HighsSparseMatrix& matrix = highs_.getLp().a_matrix_;
        read_vector(matrix, matrix.isRowwise(), rows_.live_count(), columns_.live_count(), row, entries);
    }

    void Backend::read_column(const Column column, std::vector<Entry<Row>>& entries) const
    {
        const HighsSparseMatrix& matrix = highs_.getLp().a_matrix_;
        read_vector(matrix, matrix.isColwise(), columns_.live_count(), rows_.live_count(), column, entries);
    }

    void Backend::pass_rows(const CompressedRows& rows, const std::span<const Bounds> row_bounds,
                            const std::span<const VariableSpec> variables, const ObjectiveSense sense,
                            const double offset)
    {
        const std::vector<HighsInt> starts = highs_starts_of(rows);
        const std::vector<HighsInt> indices = highs_indices_of(rows.indices());
        pass_model(PassedModel{
            .format = MatrixFormat::kRowwise,
            .starts = starts,
            .indices = indices,
            .values = rows.values(),
            .variables = variables,
            .rows = row_bounds,
            .sense = sense,
            .offset = offset,
        });
    }

    void Backend::pass_columns(const CompressedColumns& columns, const std::span<const VariableSpec> variables,
                               const std::span<const Bounds> row_bounds, const ObjectiveSense sense,
                               const double offset)
    {
        const std::vector<HighsInt> starts = highs_starts_of(columns);
        const std::vector<HighsInt> indices = highs_indices_of(columns.indices());
        pass_model(PassedModel{
            .format = MatrixFormat::kColwise,
            .starts = starts,
            .indices = indices,
            .values = columns.values(),
            .variables = variables,
            .rows = row_bounds,
            .sense = sense,
            .offset = offset,
        });
    }

    void Backend::pass_model(const PassedModel& model)
    {
        DCHECK(columns_.given_count() == 0 && rows_.given_count() == 0)
            << "called `Backend::pass_model` with " << columns_.given_count() << " variables and "
            << rows_.given_count() << " constraints given";

        const bool any_integer = fill_column_specs(model.variables);
        std::vector<HighsInt> integrality;
        if (any_integer)
        {
            integrality.reserve(column_kinds_.size());
            for (const HighsVarType kind : column_kinds_)
            {
                integrality.push_back(static_cast<HighsInt>(kind));
            }
        }
        std::vector<double> row_lower;
        std::vector<double> row_upper;
        row_lower.reserve(model.rows.size());
        row_upper.reserve(model.rows.size());
        for (const Bounds bounds : model.rows)
        {
            row_lower.push_back(bounds.lower());
            row_upper.push_back(bounds.upper());
        }

        check_edit_accepted(highs_.passModel(
            as_highs_index(model.variables.size()), as_highs_index(model.rows.size()),
            as_highs_index(model.values.size()), static_cast<HighsInt>(model.format),
            static_cast<HighsInt>(highs_objective_sense(model.sense)), model.offset, column_costs_.data(),
            column_lower_.data(), column_upper_.data(), row_lower.data(), row_upper.data(), model.starts.data(),
            model.indices.data(), model.values.data(), any_integer ? integrality.data() : nullptr));

        columns_.add(model.variables.size());
        rows_.add(model.rows.size());
        assembly_.resize(columns_.live_count());
    }

    std::optional<Column> Backend::find_column(const std::string_view name) const
    {
        DCHECK(!name.empty()) << "called `Backend::find_column` with the empty name";

        HighsInt column = -1;
        if (!is_answered(highs_.getColByName(std::string(name), column)))
        {
            return std::nullopt;
        }

        DCHECK(column >= 0) << "highs should find a column at a position that is not negative; it found " << column;
        // Exact: not negative, by the check above.
        return Column{static_cast<std::size_t>(column)};
    }

    void Backend::set_log_handler(LogHandler handler)
    {
        log_handler_ = std::move(handler);
        register_callback(false);
    }

    void Backend::set_incumbent_handler(IncumbentHandler handler)
    {
        incumbent_handler_ = std::move(handler);
        register_callback(false);
    }

    void Backend::clear_handlers()
    {
        log_handler_ = LogHandler{};
        incumbent_handler_ = IncumbentHandler{};
        register_callback(false);
    }

    HighsStatus Backend::read_model(const std::string& path)
    {
        DCHECK(columns_.given_count() == 0 && rows_.given_count() == 0)
            << "called `Backend::read_model` with " << columns_.given_count() << " variables and "
            << rows_.given_count() << " constraints given";

        const HighsStatus status = highs_.readModel(path);
        if (status == HighsStatus::kError)
        {
            return status;
        }
        columns_.add(as_count(highs_.getNumCol()));
        rows_.add(as_count(highs_.getNumRow()));
        assembly_.resize(columns_.live_count());
        return status;
    }

    HighsStatus Backend::write_copy(HighsModel& copy, const std::string& path) const
    {
        return highs_.writeLocalModel(copy, path);
    }

    HighsStatus Backend::run(const StopConditions& conditions)
    {
        condition_held_ = ConditionHeld::kNone;
        // The scaling HiGHS applies to the model for this run, read once: what the callbacks of the run are told is of
        // the scaled model, and is undone with it.
        run_scaling_ = user_scaling_of(highs_.getOptions());
        const bool watching = can_hold(conditions);
        if (watching)
        {
            run_conditions_ = &conditions;
            // The one clock the library reads, and only where the caller asked for it.
            if (conditions.deadline.has_value() || conditions.poll != nullptr)
            {
                run_start_ = std::chrono::steady_clock::now();
            }
            register_callback(true);
        }

        // HiGHS fails a run whose count of threads differs from the size of the thread's scheduler.
        const std::int32_t threads = highs_.getOptions().threads;
        fit_thread_scheduler(threads);
        // A run refused for the scheduler's size returns before it unscales a model it scaled, so where the run
        // scales, HiGHS is asked first whether the scheduler fits, rather than after.
        if (run_scaling_.is_applied() && thread_scheduler_refuses(threads))
        {
            refit_thread_scheduler(threads);
        }
        stage_ = BackendStage::kRunning;
        HighsStatus status = run_once();
        // The thread's word is a hint: a program that drives HiGHS's scheduler itself can leave it stale. A run
        // refused for the scheduler's size, which is a refusal HiGHS repeats when asked, is fitted again and run
        // once more; a second refusal is the run's error.
        if (status == HighsStatus::kError && !run_scaling_.is_applied() && thread_scheduler_refuses(threads))
        {
            stage_ = BackendStage::kIdle;
            refit_thread_scheduler(threads);
            stage_ = BackendStage::kRunning;
            status = run_once();
        }
        stage_ = BackendStage::kIdle;

        if (watching)
        {
            run_conditions_ = nullptr;
            register_callback(false);
        }
        return status;
    }

    HighsStatus Backend::run_once()
    {
        // HiGHS's run clock counts every run since the solver was made, and the simplex method holds its time limit
        // to that clock; zeroed, both are of this run.
        highs_.zeroAllClocks();
        return highs_.run();
    }

    std::span<const double> Backend::zero_activities()
    {
        zero_activities_.assign(rows_.live_count(), 0.0);
        return zero_activities_;
    }

    void Backend::register_callback(const bool watching)
    {
        if (!watching && !log_handler_ && !incumbent_handler_)
        {
            check_edit_accepted(highs_.setCallback(HighsCallbackFunctionType{}));
            return;
        }

        check_edit_accepted(
            highs_.setCallback([this](const int type, const std::string& message, const HighsCallbackOutput* output,
                                      HighsCallbackInput* input, void* /*data*/)
        {
            DCHECK(output != nullptr) << "highs should tell what it knows with every callback";
            call_back(type, message, *output, input);
        }));
        if (log_handler_)
        {
            check_edit_accepted(highs_.startCallback(kCallbackLogging));
        }
        if (incumbent_handler_)
        {
            check_edit_accepted(highs_.startCallback(kCallbackMipImprovingSolution));
        }
        if (watching)
        {
            for (const int type : kInterruptTypes)
            {
                check_edit_accepted(highs_.startCallback(type));
            }
        }
    }

    void Backend::call_back(const int type, const std::string& message, const HighsCallbackOutput& output,
                            HighsCallbackInput* const input)
    {
        // Before the lock: a handler that called a model, and through it HiGHS's log, would take it twice. The
        // model's own check stops a handler that calls its model before it gets here.
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "a handler of a model should call no model; highs called back from inside a handler";
        const std::scoped_lock lock(handler_mutex_);
        // A handler runs on a thread of HiGHS's, which must make no scheduler and start no solve.
        const HandlingScope handling;

        const BackendStage before = stage_;
        stage_ = BackendStage::kHandling;
        handle(type, message, output, input);
        stage_ = before;
    }

    void Backend::handle(const int type, const std::string& message, const HighsCallbackOutput& output,
                         HighsCallbackInput* const input)
    {
        if (type == kCallbackLogging)
        {
            if (log_handler_)
            {
                log_handler_(LogLine{
                    .level = log_level_of(output.log_type),
                    .text = message,
                });
            }
            return;
        }
        if (type == kCallbackMipImprovingSolution)
        {
            report_incumbent(output, input);
            return;
        }

        DCHECK(input != nullptr) << "highs should hand an interrupt callback the place of its answer";
        input->user_interrupt = should_stop(type, output);
    }

    void Backend::report_incumbent(const HighsCallbackOutput& output, HighsCallbackInput* const input)
    {
        // HiGHS hands every callback one place for its answer and asserts that no callback but an interrupt asks to
        // stop; an interrupt of this run that asked to stop left its answer there, which HiGHS took where it was
        // given and reads here again.
        DCHECK(input != nullptr) << "highs should hand the improving-solution callback the place of an answer";
        input->user_interrupt = false;
        if (!incumbent_handler_)
        {
            return;
        }

        const UserScaling scaling = run_scaling_;
        std::span<const double> point = output.mip_solution;
        if (scaling.is_applied())
        {
            unscale_point(point, highs_.getLp().integrality_, scaling, unscaled_point_);
            point = unscaled_point_;
        }
        DCHECK(point.size() == columns_.live_count()) << "highs should tell a value for each of the "
                                                      << columns_.live_count() << " columns; it tells " << point.size();

        const Incumbent incumbent(Incumbent::Parts{
            .positions = RunPositions(columns_.positions(), rows_.positions()),
            .values = point,
            .objective = scaling.unscaled_objective(output.objective_function_value),
            .progress =
                MipProgress{
                    .nodes = output.mip_node_count,
                    .dual_bound = scaling.unscaled_objective(output.mip_dual_bound),
                    .gap = output.mip_gap,
                },
        });
        incumbent_handler_(incumbent);
    }

    bool Backend::should_stop(const int type, const HighsCallbackOutput& output)
    {
        DCHECK(run_conditions_ != nullptr) << "highs should ask whether to go on only during a run with conditions";

        if (condition_held_ != ConditionHeld::kNone)
        {
            return true;
        }
        const StopConditions& conditions = *run_conditions_;
        if (conditions.token.stop_requested())
        {
            condition_held_ = ConditionHeld::kStopToken;
            return true;
        }
        if (!conditions.deadline.has_value() && conditions.poll == nullptr)
        {
            return false;
        }

        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if (conditions.deadline.has_value() && conditions.deadline->has_passed(now))
        {
            condition_held_ = ConditionHeld::kDeadline;
            return true;
        }
        if (conditions.poll != nullptr &&
            conditions.poll(progress_of(type, output, Seconds(now - run_start_), run_scaling_)) == Poll::kStop)
        {
            condition_held_ = ConditionHeld::kPollFunction;
            return true;
        }
        return false;
    }

    std::optional<Row> Backend::find_row(const std::string_view name) const
    {
        DCHECK(!name.empty()) << "called `Backend::find_row` with the empty name";

        HighsInt row = -1;
        if (!is_answered(highs_.getRowByName(std::string(name), row)))
        {
            return std::nullopt;
        }

        DCHECK(row >= 0) << "highs should find a row at a position that is not negative; it found " << row;
        // Exact: not negative, by the check above.
        return Row{static_cast<std::size_t>(row)};
    }
} // namespace hylix
