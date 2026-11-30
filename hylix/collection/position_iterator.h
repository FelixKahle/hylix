// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The random-access iterator the collections walk with: `PositionIterator<Reader>`, which stands at a position and
/// asks a reader for the element there, and the concept of a reader, `PositionReader`.
///
/// Every random-access walk of a collection is a count of positions, `0` to its size, and differs from the others
/// only in what it reads at a position: the handle of a grid, the indices and handle of a grid, the handle of a map,
/// the key and handle of a map. That difference is the reader, a few words held by value, so the iterator is written
/// once. `GridIterator`, `GridEntriesIterator`, `KeyedIterator` and `KeyedEntriesIterator` are each this template
/// with its reader. An iterator holds its reader and a position and points into no view, so a view whose reader
/// points into nothing of the view is a borrowed range.
///
/// It holds too the functions every walk measures a distance and checks a jump with: `is_distance_representable`,
/// `signed_distance`, `is_step_within` and `is_step_back_within`.
///
/// The file uses Abseil's checks. `keyed.h`, `keyed_readers.h` and `product.h` use it.

#ifndef HYLIX_COLLECTION_POSITION_ITERATOR_H_6DD501CA_30DD_4FF0_9E92_7210AEEE019C
#define HYLIX_COLLECTION_POSITION_ITERATOR_H_6DD501CA_30DD_4FF0_9E92_7210AEEE019C

#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"

namespace hylix
{
    /// Whether the distance between two positions of a walk is a `std::ptrdiff_t`: they lie at most the largest
    /// `std::ptrdiff_t` apart.
    ///
    /// @param stop The one position.
    /// @param start The other position.
    /// @return `true` where `|stop - start|` is at most the largest `std::ptrdiff_t`.
    [[nodiscard]] constexpr bool is_distance_representable(const std::size_t stop, const std::size_t start)
    {
        const std::size_t apart = stop < start ? start - stop : stop - start;
        // Exact: the largest `std::ptrdiff_t` is positive and below the largest `std::size_t`.
        return apart <= static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
    }

    /// The signed distance from `start` to `stop`, two positions of a walk.
    ///
    /// @param stop The position the distance is measured to.
    /// @param start The position the distance is measured from.
    /// @return `stop - start`, negative where `stop` lies before.
    /// @pre The two positions lie at most the largest `std::ptrdiff_t` apart.
    [[nodiscard]] constexpr std::ptrdiff_t signed_distance(const std::size_t stop, const std::size_t start)
    {
        DCHECK(is_distance_representable(stop, start))
            << "called `signed_distance` with the positions " << stop << " and " << start
            << ", whose distance a std::ptrdiff_t does not hold";

        // The difference is taken modulo `2^N` and converted modulo `2^N`, which gives the signed distance exactly
        // where the precondition holds it within `std::ptrdiff_t`.
        return static_cast<std::ptrdiff_t>(stop - start);
    }

    /// Whether moving from `position` by `offset` stays within a walk of `size` positions: the position reached is
    /// at least 0 and at most `size`, the position past the last.
    ///
    /// @param position The position moved from, at most `size`.
    /// @param offset The distance moved, of either sign.
    /// @param size The number of positions of the walk.
    /// @return `true` where `0 <= position + offset <= size`.
    [[nodiscard]] constexpr bool is_step_within(const std::size_t position, const std::ptrdiff_t offset,
                                                const std::size_t size)
    {
        // The size of a negative offset, taken modulo `2^N`, is exact even for the smallest `std::ptrdiff_t`.
        const std::size_t magnitude =
            offset < 0 ? std::size_t{0} - static_cast<std::size_t>(offset) : static_cast<std::size_t>(offset);
        return offset < 0 ? magnitude <= position : position <= size && magnitude <= size - position;
    }

    /// Whether moving back from `position` by `offset` stays within a walk of `size` positions: the position
    /// reached is at least 0 and at most `size`.
    ///
    /// @param position The position moved from, at most `size`.
    /// @param offset The distance moved back, of either sign.
    /// @param size The number of positions of the walk.
    /// @return `true` where `0 <= position - offset <= size`.
    [[nodiscard]] constexpr bool is_step_back_within(const std::size_t position, const std::ptrdiff_t offset,
                                                     const std::size_t size)
    {
        // The size of a negative offset, taken modulo `2^N`, is exact even for the smallest `std::ptrdiff_t`.
        const std::size_t magnitude =
            offset < 0 ? std::size_t{0} - static_cast<std::size_t>(offset) : static_cast<std::size_t>(offset);
        return offset < 0 ? position <= size && magnitude <= size - position : magnitude <= position;
    }

    /// What reads the element at a position of a walk: a regular value, default-made where its iterator is, whose
    /// `read(position)`, called while `const`, gives the element as a value of an object type.
    ///
    /// @tparam R The type of the reader.
    template<typename R>
    concept PositionReader = std::semiregular<R> && requires(const R& reader, std::size_t position) {
        reader.read(position);
        requires std::is_object_v<decltype(reader.read(position))>;
    };

    /// An iterator over the positions `0` to a size of a collection: it stands at a position, and reading it asks the
    /// reader for the element there.
    ///
    /// It is a random-access iterator whose element is made when it is read, so reading it gives a value and not a
    /// reference. It holds the reader and the position, and moving it is arithmetic of the position modulo `2^N`,
    /// `N` the bits of a `std::size_t`. Two iterators compare and are subtracted by their positions, and are of one
    /// walk where they are compared. A default iterator stands at position 0 of a default reader, which reads
    /// nothing.
    ///
    /// @tparam Reader The reader of the elements.
    template<typename Reader>
        requires(PositionReader<Reader>)
    class PositionIterator
    {
    public:
        /// The concept the iterator models: `std::random_access_iterator`.
        using iterator_concept = std::random_access_iterator_tag;
        /// The category of the iterator to code written before C++20: an input iterator, since reading one gives a
        /// value and not a reference.
        using iterator_category = std::input_iterator_tag;
        /// The type of an element.
        using value_type = decltype(std::declval<const Reader&>().read(std::size_t{}));
        /// The type of the distance between two iterators.
        using difference_type = std::ptrdiff_t;

        /// The iterator at position 0 of a default reader, which reads nothing.
        constexpr PositionIterator() = default;

        /// The iterator at `position` of the walk `reader` reads.
        ///
        /// @param reader The reader of the elements.
        /// @param position The position it stands at.
        constexpr PositionIterator(Reader reader, const std::size_t position)
            : reader_(std::move(reader))
            , position_(position)
        {
        }

        /// The element at the iterator's position.
        ///
        /// @return What the reader reads there.
        /// @pre The position lies within the walk, as the reader checks.
        [[nodiscard]] constexpr value_type operator*() const
        {
            return reader_.read(position_);
        }

        /// The element `offset` past the iterator's position.
        ///
        /// @param offset The distance from this iterator, of either sign.
        /// @return What the reader reads at the position `offset` more.
        /// @pre That position lies within the walk, as the reader checks.
        [[nodiscard]] constexpr value_type operator[](const difference_type offset) const
        {
            return *(*this + offset);
        }

        /// Moves the iterator to the next position.
        ///
        /// @return This iterator.
        constexpr PositionIterator& operator++()
        {
            ++position_;
            return *this;
        }

        /// Moves the iterator to the next position.
        ///
        /// @return The iterator as it stood before.
        constexpr PositionIterator operator++(int)
        {
            PositionIterator before = *this;
            ++*this;
            return before;
        }

        /// Moves the iterator to the position before.
        ///
        /// @return This iterator.
        constexpr PositionIterator& operator--()
        {
            --position_;
            return *this;
        }

        /// Moves the iterator to the position before.
        ///
        /// @return The iterator as it stood before.
        constexpr PositionIterator operator--(int)
        {
            PositionIterator before = *this;
            --*this;
            return before;
        }

        /// Moves the iterator by `offset` positions.
        ///
        /// @param offset The distance to move, of either sign.
        /// @return This iterator.
        constexpr PositionIterator& operator+=(const difference_type offset)
        {
            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            position_ += static_cast<std::size_t>(offset);
            return *this;
        }

        /// Moves the iterator back by `offset` positions.
        ///
        /// @param offset The distance to move back, of either sign.
        /// @return This iterator.
        constexpr PositionIterator& operator-=(const difference_type offset)
        {
            // The conversion and the difference are both modulo `2^N`, so a negative offset adds its size exactly.
            position_ -= static_cast<std::size_t>(offset);
            return *this;
        }

        /// The iterator `offset` positions past `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move, of either sign.
        /// @return The iterator at the position `offset` more.
        [[nodiscard]] friend constexpr PositionIterator operator+(PositionIterator iterator,
                                                                  const difference_type offset)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` positions past `iterator`.
        ///
        /// @param offset The distance to move, of either sign.
        /// @param iterator The iterator moved from.
        /// @return The iterator at the position `offset` more.
        [[nodiscard]] friend constexpr PositionIterator operator+(const difference_type offset,
                                                                  PositionIterator iterator)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` positions before `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move back, of either sign.
        /// @return The iterator at the position `offset` less.
        [[nodiscard]] friend constexpr PositionIterator operator-(PositionIterator iterator,
                                                                  const difference_type offset)
        {
            iterator -= offset;
            return iterator;
        }

        /// The distance from `start` to `stop`.
        ///
        /// @param stop The iterator the distance is measured to.
        /// @param start The iterator the distance is measured from.
        /// @return The position of `stop` less that of `start`, negative where `stop` stands before.
        /// @pre The two positions lie less than `2^(N-1)` apart, so that `difference_type` holds the distance.
        [[nodiscard]] friend constexpr difference_type operator-(const PositionIterator& stop,
                                                                 const PositionIterator& start)
        {
            DCHECK(is_distance_representable(stop.position_, start.position_))
                << "called `PositionIterator::operator-` with iterators at the positions " << stop.position_ << " and "
                << start.position_ << ", whose distance a std::ptrdiff_t does not hold";

            return signed_distance(stop.position_, start.position_);
        }

        /// Whether two iterators of one walk stand at one position.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return `true` where their positions are equal.
        [[nodiscard]] friend constexpr bool operator==(const PositionIterator& first, const PositionIterator& second)
        {
            return first.position_ == second.position_;
        }

        /// The order of two iterators of one walk: the order of their positions.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return The order of the positions.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(const PositionIterator& first,
                                                                        const PositionIterator& second)
        {
            return first.position_ <=> second.position_;
        }

    private:
        /// The reader of the elements; a default one for a default iterator.
        Reader reader_{};
        /// The position the iterator stands at.
        std::size_t position_ = 0;
    };
} // namespace hylix

#endif // HYLIX_COLLECTION_POSITION_ITERATOR_H_6DD501CA_30DD_4FF0_9E92_7210AEEE019C
