// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The model's constraint matrix as HiGHS holds it row-wise, lent with no copy: `RowwiseMatrix`; and one row of it
/// by id, `RowEntries`, with its iterator, `RowEntriesIterator`.
///
/// A row-wise matrix is what `Model::rowwise()` gives: the view of HiGHS's three arrays at the moment HiGHS holds
/// them row-wise, beside the model's two tables that join ids and positions. A row is read by its constraint, as
/// entries by variable, `Entry<VariableId>`, or by its position, as entries by column, `Entry<Column>`; and the arrays
/// are lent whole for a kernel of the caller's own.
///
/// The file uses `matrix_arrays.h`, `id_positions.h`, `vector_entries.h`, `positions.h`, `id_block.h` and
/// `typed_index.h` of the library, and Abseil's checks. The model lends it, and `hylix.h` names it.

#ifndef HYLIX_MATRIX_ROWWISE_MATRIX_H_6E97240B_75DE_4D2C_8736_70E001CBE801
#define HYLIX_MATRIX_ROWWISE_MATRIX_H_6E97240B_75DE_4D2C_8736_70E001CBE801

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "absl/log/check.h"

#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/id_positions.h"
#include "hylix/matrix/matrix_arrays.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/vector_entries.h"

namespace hylix
{
    /// One row of the model's matrix, as its entries by variable, in the order HiGHS holds them.
    using RowEntries = VectorEntries<VariableId, Column>;

    /// The iterator of a walk of one row of the model's matrix, by variable.
    using RowEntriesIterator = VectorEntriesIterator<VariableId, Column>;

    /// The model's constraint matrix as HiGHS holds it row-wise: a view of HiGHS's own arrays, with no copy.
    ///
    /// A row is read by its constraint, `matrix[constraint]`, as `RowEntries`, each entry's variable read through the
    /// model's table of the variable at each column, one load per entry; or by its position, `vector(row)`, as entries
    /// by column, with the two arrays of the row beside. `starts()`, `columns()` and `values()` lend the three arrays
    /// whole. Within a row the entries stand in the order HiGHS holds them: the order they were added in, until HiGHS
    /// converts its matrix, and then by column. Every read is `O(1)` but a walk of a row, which is `O(entries)`.
    ///
    /// Copyable, a few words: it reads and writes nothing it holds.
    ///
    /// @invariant It views the model's storage as it was when lent: HiGHS's three arrays of the row-wise matrix, and
    ///     the model's table of the variable at each column and its table of the row of each constraint. None of it
    ///     is the view's. It holds until the model is edited, an element removed among the edits, solved, asked for
    ///     its column-wise matrix, given a start or a basis (`set_start`, `set_basis`, which turn HiGHS's matrix
    ///     column-wise), asked for what a run leaves besides its point or to assess a point (`primal_ray`,
    ///     `ranging`, `compute_iis`, `assess`, which turn it too), moved or ended; read after that, it
    ///     is stale, which is undefined behaviour.
    class RowwiseMatrix
    {
    public:
        /// What a row-wise matrix views. Plain data, of spans the caller keeps alive.
        struct Parts
        {
            /// The start of each row in `columns` and `values`, and the end of the last: one more than the rows.
            std::span<const std::int32_t> starts;
            /// The column of each entry.
            std::span<const std::int32_t> columns;
            /// The value of each entry.
            std::span<const double> values;
            /// The variable at each column, one per column.
            std::span<const VariableId> variables;
            /// The row of each constraint, by id; -1 for a removed one.
            std::span<const std::int32_t> row_positions;
        };

        /// The view of `parts`. `O(1)`.
        ///
        /// @param parts What it views.
        /// @pre `parts.starts` is not empty, and its last element is the count of `parts.columns` and of
        ///     `parts.values`.
        constexpr explicit RowwiseMatrix(const Parts& parts)
            : arrays_(parts.starts, parts.columns, parts.values)
            , variables_(parts.variables)
            , rows_(parts.row_positions)
        {
        }

        /// The row of `constraint`, as its entries by variable. `O(1)`.
        ///
        /// @param constraint The constraint.
        /// @return The view of the row, as long as this view is valid.
        /// @pre `constraint` is one of the model's.
        [[nodiscard]] constexpr RowEntries operator[](const ConstraintId constraint) const
        {
            DCHECK(rows_.is_live(constraint))
                << "called `RowwiseMatrix::operator[]` with " << constraint << ", " << rows_.why_not_live(constraint);

            return RowEntries(arrays_.vector(rows_.position_of(constraint)), variables_);
        }

        /// The row at `row`, as its entries by column, with its arrays: `positions()` and `values()`. `O(1)`.
        ///
        /// @param row The position of the row.
        /// @return The view of the row, as long as this view is valid.
        /// @pre `row` is below `row_count()`.
        [[nodiscard]] constexpr PositionEntries<Column> vector(const Row row) const
        {
            DCHECK(row.value() < row_count())
                << "called `RowwiseMatrix::vector` with " << row << ", past the " << row_count() << " rows";

            return arrays_.vector(row);
        }

        /// The position of every row, in order: what `vector` takes.
        ///
        /// @return The block of rows from 0 to `row_count()`.
        [[nodiscard]] constexpr IdBlock<Row> rows() const
        {
            return IdBlock<Row>(Row{0}, row_count());
        }

        /// The start of each row in `columns()` and `values()`, and the end of the last, as HiGHS holds them.
        ///
        /// @return The view of the array, one more than the rows, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const std::int32_t> starts() const
        {
            return arrays_.starts();
        }

        /// The column of each entry, row after row, as HiGHS holds them.
        ///
        /// @return The view of the array as columns, as long as this view is valid.
        [[nodiscard]] constexpr PositionColumn<Column> columns() const
        {
            return arrays_.indices();
        }

        /// The value of each entry, row after row, as HiGHS holds them.
        ///
        /// @return The view of the array, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const double> values() const
        {
            return arrays_.values();
        }

        /// The number of rows.
        ///
        /// @return The count of the model's live constraints.
        [[nodiscard]] constexpr std::size_t row_count() const
        {
            return arrays_.vector_count();
        }

        /// The number of entries.
        ///
        /// @return The count of nonzeros HiGHS holds.
        [[nodiscard]] constexpr std::size_t nonzero_count() const
        {
            return arrays_.nonzero_count();
        }

    private:
        /// HiGHS's three arrays, row-wise.
        MatrixArrays<Row, Column> arrays_;
        /// The variable at each column.
        std::span<const VariableId> variables_;
        /// The row of each constraint, by id.
        IdPositions<ConstraintId, Row> rows_;
    };

    static_assert(std::is_trivially_copyable_v<RowwiseMatrix>);
} // namespace hylix

#endif // HYLIX_MATRIX_ROWWISE_MATRIX_H_6E97240B_75DE_4D2C_8736_70E001CBE801
