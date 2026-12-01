// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The table from an id to where its element stands in HiGHS, and back: `PositionTable<I, P>`.
///
/// A model gives its ids once and never renumbers them, while HiGHS knows its rows and columns by their place among
/// those it holds, a place that moves where an element before it is removed. The table is what joins the two: one
/// column by id, the position or the mark of removal, and one by position, the id. It is the whole price of stable
/// ids. Until an element is removed, an id and its position are the same number.
///
/// The positions are kept as 32-bit numbers, as HiGHS keeps its indices; the conversion to and from `std::size_t`
/// is made in this class alone, with its bound beside it.
///
/// The file uses `typed_index.h`, `id_block.h` and `id_positions.h` of the library, whose lookup it reads through,
/// `attributes.h`, and Abseil's checks. The backend of the model holds one table for its variables and one for its
/// constraints.

#ifndef HYLIX_BACKEND_POSITION_TABLE_H_D5DF3E49_0ABB_4F76_8A6A_AB9DE0D683C4
#define HYLIX_BACKEND_POSITION_TABLE_H_D5DF3E49_0ABB_4F76_8A6A_AB9DE0D683C4

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "absl/log/check.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/id_positions.h"

namespace hylix
{
    /// The table from each id a model has given to the position its element stands at in HiGHS, and from each
    /// position to the id of the element there.
    ///
    /// Adding appends: the new id is the count of ids ever given, the new position the count of live ones. Removing
    /// takes HiGHS's answer to a removal, the new position of every survivor, and rewrites both columns in one pass
    /// over the positions; a removed id keeps its slot, marked removed, for good, so it is never given again and
    /// never live again. Every read is `O(1)`. Copyable and movable.
    ///
    /// @tparam I The type of the ids: `VariableId` or `ConstraintId`.
    /// @tparam P The type of the positions: `Column` or `Row`.
    /// @invariant The count of ids given is below `kIdLimit`, so every position is a 32-bit number.
    /// @invariant The ids at the positions are the live ids, each once, in the order of their positions, and the
    ///     position of each of them is where it stands among them.
    template<typename I, typename P>
        requires(Index<I> && Index<P>)
    class PositionTable
    {
    public:
        /// The bound the count of ids ever given stays below: `2^31 - 1`, the count of positions a 32-bit index of
        /// HiGHS has, so that the largest position is below the largest 32-bit number.
        static constexpr std::size_t kIdLimit = (std::size_t{1} << 31U) - 1;

        /// The table that has given nothing.
        PositionTable() = default;

        /// The number of ids the table has given, the removed ones among them.
        ///
        /// @return The count of ids given; the next id has this value.
        [[nodiscard]] std::size_t given_count() const
        {
            return position_of_.size();
        }

        /// The number of ids that are live: given and not removed.
        ///
        /// @return The count of live ids, which is the count of positions.
        [[nodiscard]] std::size_t live_count() const
        {
            return id_at_.size();
        }

        /// Gives the next `count` ids, at the next `count` positions. `O(count)`, amortised.
        ///
        /// @param count The number of ids to give.
        /// @return The block of the ids given, which starts at the count of ids given before; empty where `count` is
        ///     0.
        /// @pre `given_count() + count` is below `kIdLimit`.
        IdBlock<I> add(const std::size_t count)
        {
            DCHECK(count < kIdLimit - given_count())
                << "called `PositionTable::add` with " << count << " ids, which take the count of ids given from "
                << given_count() << " past " << kIdLimit - 1;

            // No `reserve` of the exact count: it would grow the columns by one row at a time and allocate on every
            // add, where appending grows them geometrically.
            const I first{given_count()};
            for (std::size_t offset = 0; offset < count; ++offset)
            {
                // Exact: the live count is below the count given, which the precondition keeps below `kIdLimit`.
                position_of_.push_back(static_cast<std::int32_t>(live_count()));
                id_at_.push_back(I{first.value() + offset});
            }
            return IdBlock<I>(first, count);
        }

        /// Whether `id` is live: given by this table and not removed. Total: any id may be asked about.
        ///
        /// @param id The id.
        /// @return `true` where the table gave `id` and it was not removed.
        [[nodiscard]] bool is_live(const I id) const
        {
            return IdPositions<I, P>(position_of_).is_live(id);
        }

        /// Why `id` is not live, as the end of the message of a failed check: the text `IdPositions::why_not_live`
        /// gives. Total. Cold: it builds the text of a failed check.
        ///
        /// @param id The id.
        /// @return The text.
        [[nodiscard]] HYLIX_COLD HYLIX_NOINLINE std::string why_not_live(const I id) const
        {
            return IdPositions<I, P>(position_of_).why_not_live(id);
        }

        /// The position of the element of `id`.
        ///
        /// @param id The id.
        /// @return Where the element stands now, below `live_count()`.
        /// @pre `id` is live: given by this table and not removed.
        [[nodiscard]] P position_of(const I id) const
        {
            DCHECK(is_live(id)) << "called `PositionTable::position_of` with " << id << ", " << why_not_live(id);

            return IdPositions<I, P>(position_of_).position_of(id);
        }

        /// The id of the element at `position`.
        ///
        /// @param position The position.
        /// @return The live id whose element stands there.
        /// @pre `position` is below `live_count()`.
        [[nodiscard]] I id_at(const P position) const
        {
            DCHECK(position.value() < id_at_.size()) << "called `PositionTable::id_at` with " << position
                                                     << ", past the " << id_at_.size() << " live positions";

            return id_at_[position.value()];
        }

        /// The live ids, in the order of their positions: element `p` is the id at the position `p`.
        ///
        /// @return A view of the ids, valid until the table is next changed.
        [[nodiscard]] std::span<const I> ids() const HYLIX_LIFETIME_BOUND
        {
            return id_at_;
        }

        /// The position of every id given, by id: element `i` is the position of the element of the id `i`, or -1
        /// where it was removed. What a solution reads a position through, inline.
        ///
        /// @return A view of the column, valid until the table is next changed.
        [[nodiscard]] std::span<const std::int32_t> positions() const HYLIX_LIFETIME_BOUND
        {
            return position_of_;
        }

        /// Takes HiGHS's answer to a removal and rewrites both columns: each survivor moves to its new position, and
        /// each removed id is marked removed. One pass over the positions; no allocation.
        ///
        /// The answer is what HiGHS leaves in the mask of `deleteCols` or `deleteRows`: per position before the
        /// removal, the new position of the element there, or -1 where it was removed. HiGHS writes it only where
        /// something was removed; a mask that removed nothing is left as it was given and is no answer.
        ///
        /// @param answer The new position of each position before the removal, or -1.
        /// @pre `answer.size() == live_count()`.
        /// @pre Each entry is -1 or the number of entries before it that are not -1.
        void remove(const std::span<const std::int32_t> answer)
        {
            DCHECK(answer.size() == id_at_.size())
                << "called `PositionTable::remove` with an answer for " << answer.size() << " positions, where "
                << id_at_.size() << " are live";

            std::size_t survivors = 0;
            for (std::size_t position = 0; position < answer.size(); ++position)
            {
                DCHECK(position < id_at_.size() && position < answer.size())
                    << "the position " << position << " should lie within the " << id_at_.size()
                    << " live positions and the answer for " << answer.size();
                const I id = id_at_[position];
                DCHECK(id.value() < position_of_.size())
                    << "the live " << id << " should be one of the " << position_of_.size() << " ids given";
                const std::int32_t new_position = answer[position];
                if (new_position == kRemoved)
                {
                    position_of_[id.value()] = kRemoved;
                    continue;
                }

                // Exact: the survivors are at most the positions, which the invariant keeps below `kIdLimit`.
                DCHECK(new_position == static_cast<std::int32_t>(survivors))
                    << "called `PositionTable::remove` with the new position " << new_position << " for the position "
                    << position << ", where " << survivors << " survivors stand before it";
                position_of_[id.value()] = new_position;
                // The survivors before it are fewer than the positions read, so this writes a slot already read.
                id_at_[survivors] = id;
                ++survivors;
            }
            id_at_.resize(survivors);
        }

    private:
        /// The mark of a removed id in `position_of_`, and HiGHS's mark of a removed element in its answer.
        static constexpr std::int32_t kRemoved = -1;

        /// By id: the position of its element, or `kRemoved`.
        std::vector<std::int32_t> position_of_;
        /// By position: the id of the element there.
        std::vector<I> id_at_;
    };
} // namespace hylix

#endif // HYLIX_BACKEND_POSITION_TABLE_H_D5DF3E49_0ABB_4F76_8A6A_AB9DE0D683C4
