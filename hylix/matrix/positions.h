// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Where a constraint and a variable stand in HiGHS now: the positions `Row` and `Column`, each an id of an index
/// space of its own; and one of HiGHS's arrays of 32-bit indices read as positions, `PositionColumn<P>`, with its
/// reader and its iterator.
///
/// A `ConstraintId` and a `VariableId` name an element of a model for good. HiGHS knows the element only by where it
/// stands among the rows or the columns it holds, and that place moves when an element before it is removed. A
/// position is therefore a type of its own, so that a place is never taken for an id nor an id for a place. Each is
/// a `TypedIndex` over its own tag, so a position prints, `row 3`, `column 7`, hashes and orders as an id does.
///
/// HiGHS indexes its arrays by 32-bit numbers. A `PositionColumn` lends such an array as a range of positions without
/// copying it and without taking it for an array of positions: each element is made a position as it is read, which
/// costs nothing.
///
/// The file uses `typed_index.h` of the library, `position_iterator.h` of the collections, and Abseil's
/// checks. The model's table from id to position and the views of the matrix use it.

#ifndef HYLIX_MATRIX_POSITIONS_H_3DB63CDC_4FBC_4B8C_9A29_CE7EA84A3446
#define HYLIX_MATRIX_POSITIONS_H_3DB63CDC_4FBC_4B8C_9A29_CE7EA84A3446

#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>

#include "absl/log/check.h"

#include "hylix/collection/position_iterator.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    HYLIX_DEFINE_INDEX_SPACE(RowSpace, Row, "row", std::size_t, SentinelAtMax);
    HYLIX_DEFINE_INDEX_SPACE(ColumnSpace, Column, "column", std::size_t, SentinelAtMax);

    /// The reader of a walk of an array of HiGHS's indices: the position each index is. Copyable, two words.
    ///
    /// @tparam P The type of the positions: `Row` or `Column`.
    /// @invariant It views an array of indices it does not own, each of which is not negative; the array must stay
    ///     alive and unchanged while it is read.
    template<typename P>
        requires(Index<P>)
    class PositionColumnReader
    {
    public:
        /// The reader of no index.
        constexpr PositionColumnReader() = default;

        /// The reader of `indices`.
        ///
        /// @param indices The indices, which it views.
        constexpr explicit PositionColumnReader(const std::span<const std::int32_t> indices)
            : indices_(indices)
        {
        }

        /// The position the index at `entry` is.
        ///
        /// @param entry The place of the index in the array.
        /// @return The position.
        /// @pre `entry` is below the length of the array.
        [[nodiscard]] constexpr P read(const std::size_t entry) const
        {
            DCHECK(entry < indices_.size()) << "called `PositionColumnReader::read` at entry " << entry << ", past the "
                                            << indices_.size() << " of the column";
            const std::int32_t index = indices_[entry];
            DCHECK(index >= 0) << "the index " << index << " at entry " << entry
                               << " of a column of highs should be a position, not negative";

            // Exact: not negative, by the check above.
            return P{static_cast<std::size_t>(index)};
        }

    private:
        /// The indices.
        std::span<const std::int32_t> indices_;
    };

    /// The iterator of a walk of an array of HiGHS's indices, as positions.
    ///
    /// @tparam P The type of the positions.
    template<typename P>
        requires(Index<P>)
    using PositionColumnIterator = PositionIterator<PositionColumnReader<P>>;

    /// One of HiGHS's arrays of 32-bit indices, as a range of positions: the columns of the entries of a row-wise
    /// matrix, or the rows of a column-wise one.
    ///
    /// A random-access, sized and borrowed view: it holds a pointer to the array and its length, and its iterators
    /// hold the same, not the view. It does not take the array for an array of `P`; it makes a `P` of each index as
    /// it is read, which costs nothing. `raw()` lends the array itself. A default one is empty. Copyable, two words.
    ///
    /// @tparam P The type of the positions: `Row` or `Column`.
    /// @invariant It views an array it does not own, of HiGHS's or of the caller's, each index of which is not
    ///     negative; the array must stay alive and unchanged while the view or an iterator of it is read. For an
    ///     array of HiGHS's, that is until the model is edited, solved, moved or ended, or its matrix is turned to the
    ///     other orientation: by `rowwise()` or `columnwise()`, and for a row-wise array by every call that turns
    ///     HiGHS's matrix column-wise (`set_start`, `set_basis`, `primal_ray`, `ranging`, `compute_iis`, `assess`).
    template<typename P>
        requires(Index<P>)
    class PositionColumn : public std::ranges::view_interface<PositionColumn<P>>
    {
    public:
        /// The view of no index.
        constexpr PositionColumn() = default;

        /// The view of `indices`.
        ///
        /// @param indices The indices, which it views.
        constexpr explicit PositionColumn(const std::span<const std::int32_t> indices)
            : indices_(indices)
        {
        }

        /// The number of indices.
        ///
        /// @return The length of the array.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return indices_.size();
        }

        /// The position at `entry`.
        ///
        /// @param entry The place in the array.
        /// @return The position the index there is.
        /// @pre `entry` is below `size()`.
        [[nodiscard]] constexpr P operator[](const std::size_t entry) const
        {
            DCHECK(entry < size()) << "called `PositionColumn::operator[]` with the entry " << entry << ", past the "
                                   << size() << " of the column";

            return PositionColumnReader<P>(indices_).read(entry);
        }

        /// The iterator at the first position.
        ///
        /// @return The iterator at entry 0.
        [[nodiscard]] constexpr PositionColumnIterator<P> begin() const
        {
            return PositionColumnIterator<P>(PositionColumnReader<P>(indices_), 0);
        }

        /// The iterator past the last position.
        ///
        /// @return The iterator at the entry of the count of indices.
        [[nodiscard]] constexpr PositionColumnIterator<P> end() const
        {
            return PositionColumnIterator<P>(PositionColumnReader<P>(indices_), indices_.size());
        }

        /// The array itself, for a routine that wants HiGHS's indices as they are.
        ///
        /// @return The view of the 32-bit indices, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const std::int32_t> raw() const
        {
            return indices_;
        }

    private:
        /// The indices.
        std::span<const std::int32_t> indices_;
    };
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A view of an array of indices is a borrowed range: its iterators hold the array they read, not the view.
    template<typename P>
        requires(hylix::Index<P>)
    inline constexpr bool enable_borrowed_range<hylix::PositionColumn<P>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<PositionColumn<Row>> &&
                  std::ranges::sized_range<PositionColumn<Row>>);
    static_assert(std::ranges::borrowed_range<PositionColumn<Row>> &&
                  std::ranges::borrowed_range<PositionColumn<Column>>);
    static_assert(std::is_trivially_copyable_v<PositionColumn<Row>>);
} // namespace hylix

#endif // HYLIX_MATRIX_POSITIONS_H_3DB63CDC_4FBC_4B8C_9A29_CE7EA84A3446
