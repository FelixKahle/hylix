// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The accumulator a row is merged in: `RowAssembly`, terms by column in, one canonical row by column out.
///
/// An expression may name a variable in several terms, and HiGHS refuses a row that names a column twice. The
/// assembly sums the coefficients of each column as the terms arrive and emits each column once, with its sum, and
/// leaves out a column whose sum is exactly zero. It costs `O(terms)`: no sort and no pass over the columns. The row
/// leaves in the order its columns were first named, which is the same on every run.
///
/// It needs nothing of HiGHS, so it has no compiled file; it stands under `hylix/backend/` because only the backend
/// uses it. It uses `positions.h` and `attributes.h` of the library, and Abseil's checks.

#ifndef HYLIX_BACKEND_ROW_ASSEMBLY_H_A050B365_8465_474A_B655_33EB722BFB65
#define HYLIX_BACKEND_ROW_ASSEMBLY_H_A050B365_8465_474A_B655_33EB722BFB65

#include <cstddef>
#include <cstdint>
#include <vector>

#include "absl/log/check.h"

#include "hylix/foundation/attributes.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    /// A sparse accumulator over the columns of a model: a sum and a mark per column, and the list of the columns a
    /// row has named, in the order first named.
    ///
    /// `add` is `O(1)`; `emit` is `O(columns named)` and leaves the accumulator as it was before the row, so a row
    /// costs no pass over all columns. Within its capacity it allocates nothing. Movable, not copyable: it is the
    /// scratch of one backend.
    ///
    /// @invariant Between rows every sum is zero and every mark clear, and the list is empty.
    /// @invariant The sums, the marks and the list are three allocations of this object that never overlap.
    class RowAssembly
    {
    public:
        /// The accumulator of no column.
        RowAssembly() = default;

        /// Not copyable: it is the scratch of one backend.
        RowAssembly(const RowAssembly&) = delete;
        /// Not copyable: it is the scratch of one backend.
        ///
        /// @return This accumulator.
        RowAssembly& operator=(const RowAssembly&) = delete;
        /// Moves the columns.
        RowAssembly(RowAssembly&&) noexcept = default;
        /// Moves the columns.
        ///
        /// @return This accumulator.
        RowAssembly& operator=(RowAssembly&&) noexcept = default;
        /// Frees the columns.
        ~RowAssembly() = default;

        /// The number of columns it holds a sum for.
        ///
        /// @return The number of columns.
        [[nodiscard]] std::size_t column_count() const
        {
            return sums_.size();
        }

        /// Makes it hold a sum for `column_count` columns: the model's count of columns, after an add or a removal.
        /// A new column's sum is zero and its mark clear.
        ///
        /// @param column_count The number of columns.
        /// @pre No row is pending: every column named since the last `emit` was emitted.
        void resize(const std::size_t column_count)
        {
            DCHECK(named_.empty()) << "called `RowAssembly::resize` with " << named_.size()
                                   << " columns of a row not yet emitted";

            sums_.resize(column_count, 0.0);
            marks_.resize(column_count, 0);
        }

        /// Adds `coefficient` to the sum of `column`, and lists the column where the row names it first.
        ///
        /// @param column The column.
        /// @param coefficient The coefficient, which may be any number.
        /// @pre `column` is below `column_count()`.
        void add(const Column column, const double coefficient)
        {
            const std::size_t index = column.value();
            DCHECK(index < sums_.size()) << "called `RowAssembly::add` with " << column << ", past the " << sums_.size()
                                         << " it holds";

            if (marks_[index] == 0)
            {
                marks_[index] = 1;
                named_.push_back(index);
            }
            sums_[index] += coefficient;
        }

        /// Appends the merged row to `columns` and `values`, a column and its sum per entry, in the order the
        /// columns were first named, leaving out each whose sum is exactly zero; then readies the accumulator for the
        /// next row. A sum that is not finite is emitted as it is.
        ///
        /// @param columns The columns of the merged row are appended here, each a 32-bit index of HiGHS.
        /// @param values The sums are appended here, one per column appended.
        void emit(std::vector<std::int32_t>& columns, std::vector<double>& values)
        {
            // The sums, the marks and the list are three allocations of this object that never overlap, which is
            // the invariant of the class, so each is reached through its own pointer alone in this loop.
            double* HYLIX_RESTRICT sums = sums_.data();
            std::uint8_t* HYLIX_RESTRICT marks = marks_.data();
            const std::size_t* HYLIX_RESTRICT named = named_.data();
            for (std::size_t entry = 0; entry < named_.size(); ++entry)
            {
                DCHECK(entry < named_.size())
                    << "an entry, " << entry << ", should lie within the " << named_.size() << " named columns";
                const std::size_t column = named[entry];
                DCHECK(column < sums_.size())
                    << "a named column, " << column << ", should lie within the " << sums_.size() << " columns";
                const double sum = sums[column];
                if (sum != 0.0)
                {
                    // Exact: a column is below the model's count of columns, which the model keeps below `2^31 - 1`.
                    columns.push_back(static_cast<std::int32_t>(column));
                    values.push_back(sum);
                }
                sums[column] = 0.0;
                marks[column] = 0;
            }
            named_.clear();
        }

    private:
        /// By column: the sum of the coefficients the pending row named it with; zero between rows.
        std::vector<double> sums_;
        /// By column: 1 where the pending row named it, 0 otherwise.
        std::vector<std::uint8_t> marks_;
        /// The columns the pending row named, in the order first named.
        std::vector<std::size_t> named_;
    };
} // namespace hylix

#endif // HYLIX_BACKEND_ROW_ASSEMBLY_H_A050B365_8465_474A_B655_33EB722BFB65
