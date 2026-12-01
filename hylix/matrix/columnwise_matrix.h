// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The model's constraint matrix as HiGHS holds it column-wise, lent with no copy: `ColumnwiseMatrix`; and one column
/// of it by id, `ColumnEntries`, with its iterator, `ColumnEntriesIterator`.
///
/// The mirror of `rowwise_matrix.h`: what `Model::columnwise()` gives, the view of HiGHS's three arrays at the moment
/// HiGHS holds them column-wise. A column is read by its variable, as entries by constraint, `Entry<ConstraintId>`,
/// or by its position, as entries by row, `Entry<Row>`.
///
/// The file uses `matrix_arrays.h`, `id_positions.h`, `vector_entries.h`, `positions.h`, `variable.h`, `id_block.h`
/// and `typed_index.h` of the library. The model lends it, and `hylix.h` names it.

#ifndef HYLIX_MATRIX_COLUMNWISE_MATRIX_H_CB9B236A_9C54_449C_AFE2_BFEB6442C512
#define HYLIX_MATRIX_COLUMNWISE_MATRIX_H_CB9B236A_9C54_449C_AFE2_BFEB6442C512

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "absl/log/check.h"

#include "hylix/expression/variable.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/id_positions.h"
#include "hylix/matrix/matrix_arrays.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/vector_entries.h"

namespace hylix
{
    /// One column of the model's matrix, as its entries by constraint, in the order HiGHS holds them.
    using ColumnEntries = VectorEntries<ConstraintId, Row>;

    /// The iterator of a walk of one column of the model's matrix, by constraint.
    using ColumnEntriesIterator = VectorEntriesIterator<ConstraintId, Row>;

    /// The model's constraint matrix as HiGHS holds it column-wise: a view of HiGHS's own arrays, with no copy.
    ///
    /// A column is read by its variable, `matrix[variable]`, as `ColumnEntries`, each entry's constraint read through
    /// the model's table of the constraint at each row, one load per entry; or by its position, `vector(column)`, as
    /// entries by row, with the two arrays of the column beside. `starts()`, `rows()` and `values()` lend the three
    /// arrays whole. Within a column the entries stand in the order HiGHS holds them. Every read is `O(1)` but a walk
    /// of a column, which is `O(entries)`.
    ///
    /// Copyable, a few words: it reads and writes nothing it holds.
    ///
    /// @invariant It views the model's storage as it was when lent: HiGHS's three arrays of the column-wise matrix,
    ///     and the model's table of the constraint at each row and its table of the column of each variable. None of
    ///     it is the view's. It holds until the model is edited, an element removed among the edits, solved, asked
    ///     for its row-wise matrix, moved or ended; read after that, it is stale, which is undefined behaviour.
    class ColumnwiseMatrix
    {
    public:
        /// What a column-wise matrix views. Plain data, of spans the caller keeps alive.
        struct Parts
        {
            /// The start of each column in `rows` and `values`, and the end of the last: one more than the columns.
            std::span<const std::int32_t> starts;
            /// The row of each entry.
            std::span<const std::int32_t> rows;
            /// The value of each entry.
            std::span<const double> values;
            /// The constraint at each row, one per row.
            std::span<const ConstraintId> constraints;
            /// The column of each variable, by id; -1 for a removed one.
            std::span<const std::int32_t> column_positions;
        };

        /// The view of `parts`. `O(1)`.
        ///
        /// @param parts What it views.
        /// @pre `parts.starts` is not empty, and its last element is the count of `parts.rows` and of
        ///     `parts.values`.
        constexpr explicit ColumnwiseMatrix(const Parts& parts)
            : arrays_(parts.starts, parts.rows, parts.values)
            , constraints_(parts.constraints)
            , columns_(parts.column_positions)
        {
        }

        /// The column of `variable`, as its entries by constraint. `O(1)`.
        ///
        /// @param variable The variable.
        /// @return The view of the column, as long as this view is valid.
        /// @pre `variable` is one of the model's.
        [[nodiscard]] constexpr ColumnEntries operator[](const Variable variable) const
        {
            return (*this)[variable.id()];
        }

        /// The column of the variable of `variable`, as its entries by constraint. `O(1)`.
        ///
        /// @param variable The id of the variable.
        /// @return The view of the column, as long as this view is valid.
        /// @pre `variable` is one of the model's.
        [[nodiscard]] constexpr ColumnEntries operator[](const VariableId variable) const
        {
            DCHECK(columns_.is_live(variable))
                << "called `ColumnwiseMatrix::operator[]` with " << variable << ", " << columns_.why_not_live(variable);

            return ColumnEntries(arrays_.vector(columns_.position_of(variable)), constraints_);
        }

        /// The column at `column`, as its entries by row, with its arrays: `positions()` and `values()`. `O(1)`.
        ///
        /// @param column The position of the column.
        /// @return The view of the column, as long as this view is valid.
        /// @pre `column` is below `column_count()`.
        [[nodiscard]] constexpr PositionEntries<Row> vector(const Column column) const
        {
            DCHECK(column.value() < column_count())
                << "called `ColumnwiseMatrix::vector` with " << column << ", past the " << column_count() << " columns";

            return arrays_.vector(column);
        }

        /// The position of every column, in order: what `vector` takes.
        ///
        /// @return The block of columns from 0 to `column_count()`.
        [[nodiscard]] constexpr IdBlock<Column> columns() const
        {
            return IdBlock<Column>(Column{0}, column_count());
        }

        /// The start of each column in `rows()` and `values()`, and the end of the last, as HiGHS holds them.
        ///
        /// @return The view of the array, one more than the columns, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const std::int32_t> starts() const
        {
            return arrays_.starts();
        }

        /// The row of each entry, column after column, as HiGHS holds them.
        ///
        /// @return The view of the array as rows, as long as this view is valid.
        [[nodiscard]] constexpr PositionColumn<Row> rows() const
        {
            return arrays_.indices();
        }

        /// The value of each entry, column after column, as HiGHS holds them.
        ///
        /// @return The view of the array, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const double> values() const
        {
            return arrays_.values();
        }

        /// The number of columns.
        ///
        /// @return The count of the model's live variables.
        [[nodiscard]] constexpr std::size_t column_count() const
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
        /// HiGHS's three arrays, column-wise.
        MatrixArrays<Column, Row> arrays_;
        /// The constraint at each row.
        std::span<const ConstraintId> constraints_;
        /// The column of each variable, by id.
        IdPositions<VariableId, Column> columns_;
    };

    static_assert(std::is_trivially_copyable_v<ColumnwiseMatrix>);
} // namespace hylix

#endif // HYLIX_MATRIX_COLUMNWISE_MATRIX_H_CB9B236A_9C54_449C_AFE2_BFEB6442C512
