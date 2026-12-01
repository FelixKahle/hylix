// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Which index stands twice in one vector: `first_repeated_index`, with what it gives, `RepeatedIndex<I>`, and the
/// scratch it sorts, `IndexPlace<I>`.
///
/// HiGHS refuses a row or a column that names one index twice. The library asks that question of three things: the
/// arrays `CompressedMatrix::make` takes from outside, a vector `CompressedMatrix::append` is promised, and the column
/// a model's `add_variable` is handed. It is written once, here.
///
/// The file uses `typed_index.h` of the library and Abseil's checks. The compressed matrix and the model's compiled
/// half use it.

#ifndef HYLIX_MATRIX_REPEATED_INDEX_H_7E071E98_5258_4B9A_9432_5273869DA0AC
#define HYLIX_MATRIX_REPEATED_INDEX_H_7E071E98_5258_4B9A_9432_5273869DA0AC

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <type_traits>
#include <vector>

#include "absl/log/check.h"

#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// An index that stands twice in a vector, and the two places it stands at first. Plain data.
    ///
    /// @tparam I The type of the index.
    template<typename I>
        requires(Index<I>)
    struct RepeatedIndex
    {
        /// The index.
        I index;
        /// The place it stands at first, from the start of the vector.
        std::size_t first;
        /// The place it stands at a second time.
        std::size_t second;
    };

    /// An index and the place it stands at: what `first_repeated_index` sorts. Plain data.
    ///
    /// @tparam I The type of the index.
    template<typename I>
        requires(Index<I>)
    struct IndexPlace
    {
        /// The index.
        I index;
        /// The place it stands at.
        std::size_t place;
    };

    /// The index of `indices` that stands a second time first, the earliest second standing of any index, with the
    /// two places it stands at first. `O(n log n)` for `n` indices: it sorts a copy in `scratch`, which allocates only
    /// where `scratch` has held fewer than ever.
    ///
    /// @tparam Indices The type of the range of indices.
    /// @tparam I The type of an index.
    /// @param indices The indices of one vector.
    /// @param scratch What the indices are sorted in; what it held is dropped.
    /// @return The index and its places; absent where every index stands once.
    template<typename Indices, typename I>
        requires(std::ranges::input_range<const Indices> && Index<I> &&
                 std::convertible_to<std::ranges::range_reference_t<const Indices>, I>)
    [[nodiscard]] std::optional<RepeatedIndex<I>> first_repeated_index(const Indices& indices,
                                                                       std::vector<IndexPlace<I>>& scratch)
    {
        scratch.clear();
        std::size_t place = 0;
        for (const I index : indices)
        {
            scratch.push_back(IndexPlace<I>{
                .index = index,
                .place = place,
            });
            ++place;
        }
        std::ranges::sort(scratch, [](const IndexPlace<I>& first, const IndexPlace<I>& second)
        {
            return first.index < second.index || (first.index == second.index && first.place < second.place);
        });

        // In each run of one index, its first two standings are the run's first two elements; of all such pairs the
        // one whose second standing comes first is the answer.
        std::optional<RepeatedIndex<I>> earliest;
        for (std::size_t entry = 1; entry < scratch.size(); ++entry)
        {
            DCHECK(entry < scratch.size())
                << "an entry, " << entry << ", should lie within the " << scratch.size() << " sorted";
            const IndexPlace<I>& before = scratch[entry - 1];
            const IndexPlace<I>& here = scratch[entry];
            DCHECK(entry < 2 || entry - 2 < scratch.size())
                << "the entry before " << entry - 1 << " should lie within the " << scratch.size() << " sorted";
            const bool opens_run = entry == 1 || scratch[entry - 2].index != before.index;
            if (here.index != before.index || !opens_run)
            {
                continue;
            }
            if (!earliest.has_value() || here.place < earliest->second)
            {
                earliest = RepeatedIndex<I>{
                    .index = here.index,
                    .first = before.place,
                    .second = here.place,
                };
            }
        }
        return earliest;
    }

    static_assert(std::is_trivially_copyable_v<RepeatedIndex<VariableId>>);
    static_assert(std::is_trivially_copyable_v<IndexPlace<VariableId>>);
} // namespace hylix

#endif // HYLIX_MATRIX_REPEATED_INDEX_H_7E071E98_5258_4B9A_9432_5273869DA0AC
