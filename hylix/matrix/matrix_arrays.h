// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The three arrays of HiGHS's matrix in one orientation, the starts, the indices and the values, as one view:
/// `MatrixArrays<V, P>`.
///
/// HiGHS holds its matrix as compressed vectors, row after row or column after column: the start of each vector and
/// the end of the last, and an index and a value per entry. This view holds the three arrays with their lengths and
/// lends one vector by its position, each start it reads behind its check. The row-wise and the column-wise view of
/// the model's matrix are each built on one, so that what they share is written once.
///
/// The file uses `vector_entries.h` and `positions.h` of the library, `typed_index.h`, and Abseil's checks. The views
/// of the model's matrix use it.

#ifndef HYLIX_MATRIX_MATRIX_ARRAYS_H_694C17BA_2554_4345_B01F_0D056D2B4DF3
#define HYLIX_MATRIX_MATRIX_ARRAYS_H_694C17BA_2554_4345_B01F_0D056D2B4DF3

#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "absl/log/check.h"

#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/vector_entries.h"

namespace hylix
{
    /// The three arrays of a matrix of HiGHS's in one orientation: the start of each vector and the end of the last,
    /// and the index and the value of each entry. A view; copyable, six words.
    ///
    /// @tparam V The type of the position of a vector: `Row` for a row-wise matrix, `Column` for a column-wise one.
    /// @tparam P The type of the position of an index: the other.
    /// @invariant It views three arrays it does not own. The starts are one more than the vectors, the first is 0 and
    ///     the last the count of entries, and the indices and the values hold one per entry. The arrays must stay
    ///     alive and unchanged while the view is read.
    template<typename V, typename P>
        requires(Index<V> && Index<P>)
    class MatrixArrays
    {
    public:
        /// The view of `starts`, `indices` and `values`. `O(1)`.
        ///
        /// @param starts The start of each vector and the end of the last.
        /// @param indices The index of each entry.
        /// @param values The value of each entry.
        /// @pre `starts` is not empty.
        /// @pre The last start is the count of indices, and of values.
        constexpr MatrixArrays(const std::span<const std::int32_t> starts, const std::span<const std::int32_t> indices,
                               const std::span<const double> values)
            : starts_(starts)
            , indices_(indices)
            , values_(values)
        {
            DCHECK(!starts.empty()) << "called `MatrixArrays::MatrixArrays` with no start";
            DCHECK(starts.back() >= 0 && static_cast<std::size_t>(starts.back()) == indices.size() &&
                   indices.size() == values.size())
                << "called `MatrixArrays::MatrixArrays` with starts that end at " << starts.back() << ", "
                << indices.size() << " indices and " << values.size() << " values";
        }

        /// The number of vectors: rows of a row-wise matrix, columns of a column-wise one.
        ///
        /// @return The count of starts less one.
        [[nodiscard]] constexpr std::size_t vector_count() const
        {
            return starts_.size() - 1;
        }

        /// The number of entries.
        ///
        /// @return The count of indices.
        [[nodiscard]] constexpr std::size_t nonzero_count() const
        {
            return indices_.size();
        }

        /// The vector at `vector`, as its entries by position.
        ///
        /// @param vector The position of the vector.
        /// @return The view of its entries, as long as this view is valid.
        /// @pre `vector` is below `vector_count()`.
        [[nodiscard]] constexpr PositionEntries<P> vector(const V vector) const
        {
            const std::size_t place = vector.value();
            DCHECK(place < vector_count())
                << "called `MatrixArrays::vector` with " << vector << ", past the " << vector_count() << " vectors";
            const std::int32_t start = starts_[place];
            const std::int32_t end = starts_[place + 1];
            DCHECK(0 <= start && start <= end && static_cast<std::size_t>(end) <= indices_.size())
                << vector << " of a matrix of highs should start at " << start << " and end at " << end
                << ", within its " << indices_.size() << " entries";

            // Exact: not negative, by the check above.
            const auto first = static_cast<std::size_t>(start);
            const auto length = static_cast<std::size_t>(end - start);
            return PositionEntries<P>(indices_.subspan(first, length), values_.subspan(first, length));
        }

        /// The start of each vector and the end of the last, as HiGHS holds them.
        ///
        /// @return The view of the array, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const std::int32_t> starts() const
        {
            return starts_;
        }

        /// The index of each entry, as positions.
        ///
        /// @return The view of the array, as long as this view is valid.
        [[nodiscard]] constexpr PositionColumn<P> indices() const
        {
            return PositionColumn<P>(indices_);
        }

        /// The value of each entry.
        ///
        /// @return The view of the array, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const double> values() const
        {
            return values_;
        }

    private:
        /// The start of each vector and the end of the last.
        std::span<const std::int32_t> starts_;
        /// The index of each entry.
        std::span<const std::int32_t> indices_;
        /// The value of each entry.
        std::span<const double> values_;
    };

    static_assert(std::is_trivially_copyable_v<MatrixArrays<Row, Column>>);
} // namespace hylix

#endif // HYLIX_MATRIX_MATRIX_ARRAYS_H_694C17BA_2554_4345_B01F_0D056D2B4DF3
