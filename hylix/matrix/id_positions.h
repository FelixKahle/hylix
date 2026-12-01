// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Where the element of each id stands in HiGHS, as a view of the model's own column: `IdPositions<I, P>`.
///
/// A model keeps, per id it has given, the position of its element or the mark that it was removed. Every lookup of
/// an id's position reads that column through this: the model's table, the views of its matrix and a solution's
/// views. So the condition such a lookup has, that the id was given and was not removed, is written once, as
/// `is_live`, and so is the text of why an id breaks it, `why_not_live`, which a function that takes an id streams
/// into the message of its own check.
///
/// The file uses `positions.h`, `typed_index.h` and `attributes.h` of the library, and Abseil's checks and printing.
/// The backend's table of positions, the views of the model's matrix and the solutions use it; `hylix.h` names it.

#ifndef HYLIX_MATRIX_ID_POSITIONS_H_931EB1E7_7F05_4110_93B1_E67E08750A4B
#define HYLIX_MATRIX_ID_POSITIONS_H_931EB1E7_7F05_4110_93B1_E67E08750A4B

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/positions.h"

namespace hylix
{
    /// The position of the element of each id a model has given, by id: a view of the model's column, read in
    /// `O(1)`. Copyable, two words.
    ///
    /// @tparam I The type of the ids: `VariableId` or `ConstraintId`.
    /// @tparam P The type of the positions: `Column` or `Row`.
    /// @invariant It views a column it does not own, the model's: element `i` is the position of the element of the
    ///     id `i`, or -1 where it was removed. The column must stay alive and unchanged while the view is read: an
    ///     element of its kind added or removed, or the model ended, ends the view.
    template<typename I, typename P>
        requires(Index<I> && Index<P>)
    class IdPositions
    {
    public:
        /// The view of no id.
        constexpr IdPositions() = default;

        /// The view of `positions`.
        ///
        /// @param positions The position of each id, by id; -1 for a removed one.
        constexpr explicit IdPositions(const std::span<const std::int32_t> positions)
            : positions_(positions)
        {
        }

        /// The number of ids the model has given, the removed ones among them.
        ///
        /// @return The length of the column.
        [[nodiscard]] constexpr std::size_t given_count() const
        {
            return positions_.size();
        }

        /// Whether `id` is live: given and not removed. Total: any id may be asked about, a default-made one among
        /// them.
        ///
        /// @param id The id.
        /// @return `true` where the model gave `id` and did not remove it.
        [[nodiscard]] constexpr bool is_live(const I id) const
        {
            return !is_none(id) && id.value() < positions_.size() && positions_[id.value()] >= 0;
        }

        /// Why `id` is not live, as the end of the message of a failed check: `which was never given; 4 have been`
        /// or `which was removed`; `which is live` for a live one. Total. Cold: it builds the text of a failed check.
        ///
        /// @param id The id.
        /// @return The text.
        [[nodiscard]] HYLIX_COLD HYLIX_NOINLINE std::string why_not_live(const I id) const
        {
            if (is_none(id) || id.value() >= positions_.size())
            {
                return absl::StrCat("which was never given; ", positions_.size(), " have been");
            }
            if (positions_[id.value()] < 0)
            {
                return "which was removed";
            }
            return "which is live";
        }

        /// The position of the element of `id`.
        ///
        /// @param id The id.
        /// @return Where its element stands.
        /// @pre `id` is live.
        [[nodiscard]] constexpr P position_of(const I id) const
        {
            DCHECK(is_live(id)) << "called `IdPositions::position_of` with " << id << ", " << why_not_live(id);

            // In range and not the mark of removal, by the check above.
            const std::int32_t position = positions_[id.value()];
            // Exact: not negative, by the check above.
            return P{static_cast<std::size_t>(position)};
        }

    private:
        /// The position of each id, by id; -1 for a removed one.
        std::span<const std::int32_t> positions_;
    };

    static_assert(std::is_trivially_copyable_v<IdPositions<VariableId, Column>>);
} // namespace hylix

#endif // HYLIX_MATRIX_ID_POSITIONS_H_931EB1E7_7F05_4110_93B1_E67E08750A4B
