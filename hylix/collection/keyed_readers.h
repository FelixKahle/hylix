// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The readers a map of handles walks its handles and its entries with: `KeyedHandleReader` and
/// `KeyedEntryReader`, each a `PositionReader` of `PositionIterator`.
///
/// A map's handles are those of consecutive ids, so the handle at a place is that of the id `first + place`, and its
/// entry is the key at that place beside it. `KeyedIterator` and `KeyedEntriesIterator` of `keyed.h` are
/// `PositionIterator` over these.
///
/// The file uses `handle.h` of the collections, and Abseil's checks. `keyed.h` uses it and
/// defines `KeyedEntry`, which it declares.

#ifndef HYLIX_COLLECTION_KEYED_READERS_H_D2951FFB_8720_4101_889D_33BBDC8C4E43
#define HYLIX_COLLECTION_KEYED_READERS_H_D2951FFB_8720_4101_889D_33BBDC8C4E43

#include <concepts>
#include <cstddef>
#include <span>

#include "absl/log/check.h"

#include "hylix/collection/handle.h"

namespace hylix
{
    template<typename H, typename Key>
        requires(Handle<H> && std::copyable<Key>)
    struct KeyedEntry;

    /// The reader of a walk of a map's handles: the handle of the id at each place of a block.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(Handle<H>)
    class KeyedHandleReader
    {
    public:
        /// The reader of an empty map.
        constexpr KeyedHandleReader() = default;

        /// The reader of the `count` ids from `first` on.
        ///
        /// @param first The id of the first place.
        /// @param count The number of places.
        constexpr KeyedHandleReader(const IdOf<H> first, const std::size_t count)
            : first_(first)
            , count_(count)
        {
        }

        /// The handle at `place`.
        ///
        /// @param place The place, from 0.
        /// @return The handle of the id `first + place`.
        /// @pre `place` is below the number of places.
        [[nodiscard]] constexpr H read(const std::size_t place) const
        {
            DCHECK(place < count_) << "called `KeyedHandleReader::read` at place " << place << ", past a map of "
                                   << count_ << " keys";

            return H(IdOf<H>{first_.value() + place});
        }

    private:
        /// The id of the first place; the default id for a default reader.
        IdOf<H> first_;
        /// The number of places.
        std::size_t count_ = 0;
    };

    /// The reader of a walk of a map's keys and handles: the key and the handle at each place.
    ///
    /// @tparam H The type of the handle.
    /// @tparam Key The type of the key.
    template<typename H, typename Key>
        requires(Handle<H> && std::copyable<Key>)
    class KeyedEntryReader
    {
    public:
        /// The reader of an empty map.
        constexpr KeyedEntryReader() = default;

        /// The reader of the keys `keys`, whose first has the id `first`.
        ///
        /// @param keys The keys, in the order of their places, which the reader views.
        /// @param first The id of the first place.
        constexpr KeyedEntryReader(const std::span<const Key> keys, const IdOf<H> first)
            : keys_(keys)
            , first_(first)
        {
        }

        /// The key and the handle at `place`.
        ///
        /// @param place The place, from 0.
        /// @return The key there, by reference, and the handle of the id `first + place`.
        /// @pre `place` is below the number of keys.
        [[nodiscard]] constexpr KeyedEntry<H, Key> read(const std::size_t place) const
        {
            DCHECK(place < keys_.size()) << "called `KeyedEntryReader::read` at place " << place << ", past a map of "
                                         << keys_.size() << " keys";

            return KeyedEntry<H, Key>{
                .key = keys_[place],
                .handle = H(IdOf<H>{first_.value() + place}),
            };
        }

    private:
        /// The keys, in the order of their places.
        std::span<const Key> keys_;
        /// The id of the first place; the default id for a default reader.
        IdOf<H> first_;
    };
} // namespace hylix

#endif // HYLIX_COLLECTION_KEYED_READERS_H_D2951FFB_8720_4101_889D_33BBDC8C4E43
