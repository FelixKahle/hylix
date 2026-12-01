// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A value per element of one kind that a model had live when it was asked, owned and looked up by id:
/// `IdTable<I, V>`, the storage of a basis, a ranging and a ray.
///
/// Each of those holds, beside its values, the ids of the elements live when it was taken, in the order they stood,
/// which is the order of their ids: a removal keeps the order of the rest and an id is given in increasing order. A
/// lookup is a binary search of the ids. A column by id would make taking one cost every id ever given, the removed
/// ones among them, to save a logarithm on each read; and an element removed before it was taken would then read a
/// value it never had.
///
/// The file uses `typed_index.h` of the library and Abseil's checks. `basis.h`, `ranging.h` and `ray.h` use it.

#ifndef HYLIX_SOLVE_ID_TABLE_H_CB89CBB1_7EF5_4A77_A9E8_DE2F753DE056
#define HYLIX_SOLVE_ID_TABLE_H_CB89CBB1_7EF5_4A77_A9E8_DE2F753DE056

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <functional>
#include <span>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// A value per id of a set of ids that increase, owned: what a basis, a ranging and a ray hold per element of a
    /// kind. A lookup by id is `O(log n)` for its `n` ids. Copyable and movable.
    ///
    /// @tparam I The type of the ids.
    /// @tparam V The type of the values.
    /// @invariant It holds as many values as ids, and its ids increase.
    template<typename I, typename V>
        requires(Index<I> && std::copyable<V>)
    class IdTable
    {
    public:
        /// The table of `values`, one per id of `ids`, at the same place.
        ///
        /// @param ids The ids, increasing.
        /// @param values The value of each id.
        /// @pre `ids` and `values` are of one length.
        /// @pre The ids increase.
        IdTable(std::vector<I> ids, std::vector<V> values)
            : ids_(std::move(ids))
            , values_(std::move(values))
        {
            DCHECK(ids_.size() == values_.size())
                << "called `IdTable::IdTable` with " << ids_.size() << " ids and " << values_.size() << " values";
            DCHECK(first_out_of_order() == ids_.size())
                << "called `IdTable::IdTable` with ids that do not increase: " << ids_[first_out_of_order()]
                << " stands after " << ids_[first_out_of_order() - 1];
        }

        /// The number of ids.
        ///
        /// @return The count.
        [[nodiscard]] std::size_t size() const
        {
            return ids_.size();
        }

        /// Whether it holds a value for `id`. Total; `O(log n)`.
        ///
        /// @param id The id.
        /// @return `true` where `id` is among its ids.
        [[nodiscard]] bool holds(const I id) const
        {
            return std::ranges::binary_search(ids_, id);
        }

        /// The value of `id`. `O(log n)`.
        ///
        /// @param id The id.
        /// @return Its value, valid while the table is alive and unchanged in its size.
        /// @pre It holds a value for `id`.
        [[nodiscard]] const V& operator[](const I id) const
        {
            return values_[place_of(id)];
        }

        /// The value of `id`, to write. `O(log n)`.
        ///
        /// @param id The id.
        /// @return Its value, valid while the table is alive and unchanged in its size.
        /// @pre It holds a value for `id`.
        [[nodiscard]] V& operator[](const I id)
        {
            return values_[place_of(id)];
        }

        /// The ids, increasing.
        ///
        /// @return A view, valid while the table is alive.
        [[nodiscard]] std::span<const I> ids() const
        {
            return ids_;
        }

        /// The values, at the places of their ids.
        ///
        /// @return A view, valid while the table is alive.
        [[nodiscard]] std::span<const V> values() const
        {
            return values_;
        }

    private:
        /// The place of `id`. `O(log n)`.
        ///
        /// @param id The id.
        /// @return Its place, a place of the values.
        /// @pre It holds a value for `id`.
        [[nodiscard]] std::size_t place_of(const I id) const
        {
            const auto found = std::ranges::lower_bound(ids_, id);
            // Exact: an iterator found in a range lies at or after its start.
            const auto place = static_cast<std::size_t>(found - ids_.begin());
            DCHECK(place < ids_.size() && place < values_.size() && ids_[place] == id)
                << "called `IdTable::operator[]` with " << id << ", which the table holds no value for";
            return place;
        }

        /// The place of the first id that does not exceed the one before it; the count of ids where each does.
        ///
        /// @return The place.
        [[nodiscard]] std::size_t first_out_of_order() const
        {
            const auto found = std::ranges::adjacent_find(ids_, std::ranges::greater_equal{});
            // Exact: an iterator found in a range lies at or after its start.
            const auto place = static_cast<std::size_t>(found - ids_.begin());
            return place == ids_.size() ? place : place + 1;
        }

        /// The ids, increasing.
        std::vector<I> ids_;
        /// The value of each id, at its place.
        std::vector<V> values_;
    };
} // namespace hylix

#endif // HYLIX_SOLVE_ID_TABLE_H_CB89CBB1_7EF5_4A77_A9E8_DE2F753DE056
