// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// One vector of HiGHS's matrix, a row or a column, as a range of its entries: by position, `PositionEntries<P>`,
/// and by id, `VectorEntries<I, P>`; each with its reader and its iterator.
///
/// HiGHS holds a vector as two parallel arrays, the 32-bit index of each entry and its value. `PositionEntries` lends
/// them as they are, as `Entry<Column>` or `Entry<Row>`, with the two arrays beside. `VectorEntries` lends the same
/// entries by id, `Entry<VariableId>` or `Entry<ConstraintId>`: each index is a position, and the id there is read
/// from the model's table of the id at each position, one load per entry. Neither copies an array.
///
/// `RowEntries` and `ColumnEntries` are the two forms of `VectorEntries` a model lends, named in `rowwise_matrix.h`
/// and `columnwise_matrix.h`.
///
/// The file uses `entry.h`, `positions.h`, `typed_index.h` of the library, `position_iterator.h` of the collections,
/// and Abseil's checks. The views of the model's matrix use it.

#ifndef HYLIX_MATRIX_VECTOR_ENTRIES_H_C404B451_2851_415A_9BD7_D4C24A18E9DE
#define HYLIX_MATRIX_VECTOR_ENTRIES_H_C404B451_2851_415A_9BD7_D4C24A18E9DE

#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>

#include "absl/log/check.h"

#include "hylix/collection/position_iterator.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    /// The reader of a walk of one vector by position: the position and the value at each entry. Copyable, four
    /// words.
    ///
    /// @tparam P The type of the positions: `Column` or `Row`.
    /// @invariant It views two arrays it does not own, of one length; they must stay alive and unchanged while it is
    ///     read.
    template<typename P>
        requires(Index<P>)
    class PositionEntryReader
    {
    public:
        /// The reader of no entry.
        constexpr PositionEntryReader() = default;

        /// The reader of `positions` and `values`.
        ///
        /// @param positions The index of each entry.
        /// @param values The value of each entry.
        constexpr PositionEntryReader(const std::span<const std::int32_t> positions,
                                      const std::span<const double> values)
            : positions_(positions)
            , values_(values)
        {
        }

        /// The entry at `entry`.
        ///
        /// @param entry The place of the entry in the vector.
        /// @return Its position and its value.
        /// @pre `entry` is below the length of the vector.
        [[nodiscard]] constexpr Entry<P> read(const std::size_t entry) const
        {
            DCHECK(entry < values_.size()) << "called `PositionEntryReader::read` at entry " << entry << ", past the "
                                           << values_.size() << " of the vector";

            return Entry<P>{
                .id = PositionColumnReader<P>(positions_).read(entry),
                .value = values_[entry],
            };
        }

    private:
        /// The index of each entry.
        std::span<const std::int32_t> positions_;
        /// The value of each entry.
        std::span<const double> values_;
    };

    /// The iterator of a walk of one vector by position.
    ///
    /// @tparam P The type of the positions.
    template<typename P>
        requires(Index<P>)
    using PositionEntriesIterator = PositionIterator<PositionEntryReader<P>>;

    /// One vector of a matrix of HiGHS's, a row or a column, as its entries by position: `Entry<Column>` for a row,
    /// `Entry<Row>` for a column, in the order HiGHS holds them.
    ///
    /// A random-access, sized and borrowed view of two parallel arrays, which `positions()` and `values()` lend as
    /// they are. A default one is empty. Copyable, four words.
    ///
    /// @tparam P The type of the positions: `Column` or `Row`.
    /// @invariant It views two arrays it does not own, of one length, each index of which is not negative; they must
    ///     stay alive and unchanged while it or an iterator of it is read. For HiGHS's arrays, that is until the model
    ///     is edited, solved, moved or ended, or its matrix is turned to the other orientation: by `rowwise()` or
    ///     `columnwise()`, and for a row-wise array by every call that turns HiGHS's matrix column-wise (`set_start`,
    ///     `set_basis`, `primal_ray`, `ranging`, `compute_iis`, `assess`).
    template<typename P>
        requires(Index<P>)
    class PositionEntries : public std::ranges::view_interface<PositionEntries<P>>
    {
    public:
        /// The view of no entry.
        constexpr PositionEntries() = default;

        /// The view of `positions` and `values`.
        ///
        /// @param positions The index of each entry.
        /// @param values The value of each entry.
        /// @pre `positions` and `values` have one length.
        constexpr PositionEntries(const std::span<const std::int32_t> positions, const std::span<const double> values)
            : positions_(positions)
            , values_(values)
        {
            DCHECK(positions.size() == values.size())
                << "called `PositionEntries::PositionEntries` with " << positions.size() << " positions and "
                << values.size() << " values";
        }

        /// The number of entries.
        ///
        /// @return The length of the vector.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return values_.size();
        }

        /// The entry at `entry`.
        ///
        /// @param entry The place of the entry in the vector.
        /// @return Its position and its value.
        /// @pre `entry` is below `size()`.
        [[nodiscard]] constexpr Entry<P> operator[](const std::size_t entry) const
        {
            DCHECK(entry < size()) << "called `PositionEntries::operator[]` with the entry " << entry << ", past the "
                                   << size() << " of the vector";

            return PositionEntryReader<P>(positions_, values_).read(entry);
        }

        /// The iterator at the first entry.
        ///
        /// @return The iterator at entry 0.
        [[nodiscard]] constexpr PositionEntriesIterator<P> begin() const
        {
            return PositionEntriesIterator<P>(PositionEntryReader<P>(positions_, values_), 0);
        }

        /// The iterator past the last entry.
        ///
        /// @return The iterator at the entry of the count of entries.
        [[nodiscard]] constexpr PositionEntriesIterator<P> end() const
        {
            return PositionEntriesIterator<P>(PositionEntryReader<P>(positions_, values_), values_.size());
        }

        /// The position of each entry, as HiGHS holds it.
        ///
        /// @return The view of the array of indices, as long as this view is valid.
        [[nodiscard]] constexpr PositionColumn<P> positions() const
        {
            return PositionColumn<P>(positions_);
        }

        /// The value of each entry, as HiGHS holds it.
        ///
        /// @return The view of the array of values, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const double> values() const
        {
            return values_;
        }

    private:
        /// The index of each entry.
        std::span<const std::int32_t> positions_;
        /// The value of each entry.
        std::span<const double> values_;
    };

    /// The reader of a walk of one vector by id: the id at the position of each entry, and its value. Copyable, six
    /// words.
    ///
    /// @tparam I The type of the ids: `VariableId` or `ConstraintId`.
    /// @tparam P The type of the positions: `Column` or `Row`.
    /// @invariant It views the vector's two arrays and the model's table of the live id at each position, none of
    ///     which it owns; they must stay alive and unchanged while it is read.
    template<typename I, typename P>
        requires(Index<I> && Index<P>)
    class VectorEntryReader
    {
    public:
        /// The reader of no entry.
        constexpr VectorEntryReader() = default;

        /// The reader of `entries`, by the ids of `ids`.
        ///
        /// @param entries The entries by position.
        /// @param ids The live id at each position.
        constexpr VectorEntryReader(const PositionEntries<P> entries, const std::span<const I> ids)
            : entries_(entries)
            , ids_(ids)
        {
        }

        /// The entry at `entry`, by id.
        ///
        /// @param entry The place of the entry in the vector.
        /// @return The id at its position, and its value.
        /// @pre `entry` is below the length of the vector.
        [[nodiscard]] constexpr Entry<I> read(const std::size_t entry) const
        {
            const Entry<P> held = entries_[entry];
            DCHECK(held.id.value() < ids_.size())
                << held.id << " of an entry should be one of the " << ids_.size() << " live positions of the model";

            return Entry<I>{
                .id = ids_[held.id.value()],
                .value = held.value,
            };
        }

    private:
        /// The entries by position.
        PositionEntries<P> entries_;
        /// The live id at each position.
        std::span<const I> ids_;
    };

    /// The iterator of a walk of one vector by id.
    ///
    /// @tparam I The type of the ids.
    /// @tparam P The type of the positions.
    template<typename I, typename P>
        requires(Index<I> && Index<P>)
    using VectorEntriesIterator = PositionIterator<VectorEntryReader<I, P>>;

    /// One vector of the model's matrix as its entries by id: `Entry<VariableId>` for a row, `Entry<ConstraintId>`
    /// for a column, in the order HiGHS holds them. Each read makes one load more than a read by position: the id at
    /// the entry's position.
    ///
    /// A random-access, sized and borrowed view. A default one is empty. Copyable, six words.
    ///
    /// @tparam I The type of the ids: `VariableId` or `ConstraintId`.
    /// @tparam P The type of the positions: `Column` or `Row`.
    /// @invariant It views the vector's two arrays, HiGHS's, and the model's table of the live id at each position,
    ///     none of which it owns; they must stay alive and unchanged while it or an iterator of it is read: until the
    ///     model is edited, solved, moved or ended, or its matrix is turned to the other orientation: by `rowwise()` or
    ///     `columnwise()`, and for a row-wise array by every call that turns HiGHS's matrix column-wise (`set_start`,
    ///     `set_basis`, `primal_ray`, `ranging`, `compute_iis`, `assess`).
    template<typename I, typename P>
        requires(Index<I> && Index<P>)
    class VectorEntries : public std::ranges::view_interface<VectorEntries<I, P>>
    {
    public:
        /// The view of no entry.
        constexpr VectorEntries() = default;

        /// The view of `entries`, by the ids of `ids`.
        ///
        /// @param entries The entries by position.
        /// @param ids The live id at each position.
        constexpr VectorEntries(const PositionEntries<P> entries, const std::span<const I> ids)
            : entries_(entries)
            , ids_(ids)
        {
        }

        /// The number of entries.
        ///
        /// @return The length of the vector.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return entries_.size();
        }

        /// The entry at `entry`, by id.
        ///
        /// @param entry The place of the entry in the vector.
        /// @return The id at its position, and its value.
        /// @pre `entry` is below `size()`.
        [[nodiscard]] constexpr Entry<I> operator[](const std::size_t entry) const
        {
            DCHECK(entry < size()) << "called `VectorEntries::operator[]` with the entry " << entry << ", past the "
                                   << size() << " of the vector";

            return VectorEntryReader<I, P>(entries_, ids_).read(entry);
        }

        /// The iterator at the first entry.
        ///
        /// @return The iterator at entry 0.
        [[nodiscard]] constexpr VectorEntriesIterator<I, P> begin() const
        {
            return VectorEntriesIterator<I, P>(VectorEntryReader<I, P>(entries_, ids_), 0);
        }

        /// The iterator past the last entry.
        ///
        /// @return The iterator at the entry of the count of entries.
        [[nodiscard]] constexpr VectorEntriesIterator<I, P> end() const
        {
            return VectorEntriesIterator<I, P>(VectorEntryReader<I, P>(entries_, ids_), entries_.size());
        }

    private:
        /// The entries by position.
        PositionEntries<P> entries_;
        /// The live id at each position.
        std::span<const I> ids_;
    };
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// The entries of a vector by position are a borrowed range: their iterators hold the arrays they read.
    template<typename P>
        requires(hylix::Index<P>)
    inline constexpr bool enable_borrowed_range<hylix::PositionEntries<P>> = true;

    /// The entries of a vector by id are a borrowed range: their iterators hold the arrays they read.
    template<typename I, typename P>
        requires(hylix::Index<I> && hylix::Index<P>)
    inline constexpr bool enable_borrowed_range<hylix::VectorEntries<I, P>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<PositionEntries<Column>>);
    static_assert(std::ranges::sized_range<PositionEntries<Column>>);
    static_assert(std::ranges::borrowed_range<PositionEntries<Column>>);
    static_assert(std::ranges::random_access_range<VectorEntries<VariableId, Column>>);
    static_assert(std::ranges::sized_range<VectorEntries<VariableId, Column>>);
    static_assert(std::ranges::borrowed_range<VectorEntries<VariableId, Column>>);
} // namespace hylix

#endif // HYLIX_MATRIX_VECTOR_ENTRIES_H_C404B451_2851_415A_9BD7_D4C24A18E9DE
