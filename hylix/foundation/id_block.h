// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A run of consecutive ids, and its iterator: what a model gives where it adds several variables or constraints
/// at once.
///
/// `IdBlock<I>` holds a first id and a count, two words, and is a random-access, sized and borrowed view of the ids
/// from the first on, in order. `IdBlockIterator<I>` holds the value of the one id it stands at, so an iterator stays
/// valid when the block that lent it is gone. It is the first range of the catalogue, and the pattern the other
/// iterators of the library are written after.
///
/// The file uses `typed_index.h` for the concept of an index, and Abseil's checks. The model's `add_variables` and
/// `add_constraints` give a block, and every collection of variables or constraints is a view of one.

#ifndef HYLIX_FOUNDATION_ID_BLOCK_H_35C58E3A_0A74_4D49_A918_E4069B609E5C
#define HYLIX_FOUNDATION_ID_BLOCK_H_35C58E3A_0A74_4D49_A918_E4069B609E5C

#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <ranges>
#include <type_traits>

#include "absl/log/check.h"

#include "hylix/foundation/typed_index.h"

namespace hylix
{
    template<typename I>
        requires(Index<I> && std::same_as<typename I::Value, std::size_t>)
    class IdBlock;

    /// An iterator over consecutive ids: it stands at one id, and moving it by `n` moves it to the id whose value is
    /// `n` more.
    ///
    /// It is a random-access iterator whose element is the id itself, made when it is read, so reading it gives an
    /// `I` and not a reference. It holds the value of the id alone and points into nothing, so it is copyable, and a
    /// copy is an iterator of the same ids. It makes the id only where it is read, so the iterator past the last id
    /// of a block may stand at a value no id is made from, the one a space keeps for none. Moving it is arithmetic of
    /// the values modulo `2^N`, `N` the bits of a `std::size_t`, so moving it never fails; an id it reaches names an
    /// element of its index space only within the block that lent it. A default iterator stands at the value 0.
    ///
    /// @tparam I The type of the ids.
    template<typename I>
        requires(Index<I> && std::same_as<typename I::Value, std::size_t>)
    class IdBlockIterator
    {
    public:
        /// The concept the iterator models: `std::random_access_iterator`.
        using iterator_concept = std::random_access_iterator_tag;
        /// The category of the iterator to code written before C++20: an input iterator, since reading one gives a
        /// value and not a reference.
        using iterator_category = std::input_iterator_tag;
        /// The type of an element.
        using value_type = I;
        /// The type of the distance between two iterators.
        using difference_type = std::ptrdiff_t;

        /// The iterator at the value 0.
        constexpr IdBlockIterator() = default;

        /// The iterator at `id`.
        ///
        /// @param id The id it stands at.
        /// @pre `id` names an element.
        constexpr explicit IdBlockIterator(const I id)
            : value_(id.value())
        {
        }

        /// The id the iterator stands at.
        ///
        /// @return The id.
        /// @pre The iterator stands at a value an id is made from.
        [[nodiscard]] constexpr I operator*() const
        {
            return I{value_};
        }

        /// The id `offset` past the one the iterator stands at.
        ///
        /// @param offset The distance from this iterator, of either sign.
        /// @return The id whose value is `offset` more.
        [[nodiscard]] constexpr I operator[](const difference_type offset) const
        {
            return *(*this + offset);
        }

        /// Moves the iterator to the next id.
        ///
        /// @return This iterator.
        constexpr IdBlockIterator& operator++()
        {
            value_ += 1;
            return *this;
        }

        /// Moves the iterator to the next id.
        ///
        /// @return The iterator as it stood before.
        constexpr IdBlockIterator operator++(int)
        {
            const IdBlockIterator before = *this;
            ++*this;
            return before;
        }

        /// Moves the iterator to the id before.
        ///
        /// @return This iterator.
        constexpr IdBlockIterator& operator--()
        {
            value_ -= 1;
            return *this;
        }

        /// Moves the iterator to the id before.
        ///
        /// @return The iterator as it stood before.
        constexpr IdBlockIterator operator--(int)
        {
            const IdBlockIterator before = *this;
            --*this;
            return before;
        }

        /// Moves the iterator by `offset` ids.
        ///
        /// @param offset The distance to move, of either sign.
        /// @return This iterator.
        constexpr IdBlockIterator& operator+=(const difference_type offset)
        {
            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            value_ += static_cast<std::size_t>(offset);
            return *this;
        }

        /// Moves the iterator back by `offset` ids.
        ///
        /// @param offset The distance to move back, of either sign.
        /// @return This iterator.
        constexpr IdBlockIterator& operator-=(const difference_type offset)
        {
            // The conversion and the difference are both modulo `2^N`, so a negative offset adds its size exactly.
            value_ -= static_cast<std::size_t>(offset);
            return *this;
        }

        /// The iterator `offset` ids past `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move, of either sign.
        /// @return The iterator at the id whose value is `offset` more.
        [[nodiscard]] friend constexpr IdBlockIterator operator+(IdBlockIterator iterator, const difference_type offset)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` ids past `iterator`.
        ///
        /// @param offset The distance to move, of either sign.
        /// @param iterator The iterator moved from.
        /// @return The iterator at the id whose value is `offset` more.
        [[nodiscard]] friend constexpr IdBlockIterator operator+(const difference_type offset, IdBlockIterator iterator)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` ids before `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move back, of either sign.
        /// @return The iterator at the id whose value is `offset` less.
        [[nodiscard]] friend constexpr IdBlockIterator operator-(IdBlockIterator iterator, const difference_type offset)
        {
            iterator -= offset;
            return iterator;
        }

        /// The distance from `start` to `stop`.
        ///
        /// @param stop The iterator the distance is measured to.
        /// @param start The iterator the distance is measured from.
        /// @return The value of the id of `stop` less that of `start`, negative where `stop` stands before.
        /// @pre The two values lie less than `2^(N-1)` apart, so that `difference_type` holds the distance.
        [[nodiscard]] friend constexpr difference_type operator-(const IdBlockIterator stop,
                                                                 const IdBlockIterator start)
        {
            DCHECK(apart(stop.value_, start.value_) <= kLargestDistance)
                << "called `IdBlockIterator::operator-` with iterators at the values " << stop.value_ << " and "
                << start.value_ << ", whose distance a `std::ptrdiff_t` does not hold";

            // The difference is taken modulo `2^N` and converted modulo `2^N`, which gives the signed distance
            // exactly where the precondition holds it within `difference_type`.
            return static_cast<difference_type>(stop.value_ - start.value_);
        }

        /// Whether two iterators stand at one id.
        [[nodiscard]] friend constexpr bool operator==(IdBlockIterator, IdBlockIterator) = default;

        /// The order of two iterators: the order of the ids they stand at.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(IdBlockIterator, IdBlockIterator) = default;

    private:
        friend class IdBlock<I>;

        /// The iterator at the value `value`, which no id need be made from: the end of a block.
        ///
        /// @param value The value it stands at.
        constexpr explicit IdBlockIterator(const std::size_t value)
            : value_(value)
        {
        }

        /// The largest distance `difference_type` holds, as a `std::size_t`.
        static constexpr std::size_t kLargestDistance =
            // Exact: the largest `std::ptrdiff_t` is positive and below the largest `std::size_t`.
            static_cast<std::size_t>(std::numeric_limits<difference_type>::max());

        /// The size of the difference of two values.
        ///
        /// @param first The one value.
        /// @param second The other value.
        /// @return `|first - second|`.
        [[nodiscard]] static constexpr std::size_t apart(const std::size_t first, const std::size_t second)
        {
            return first < second ? second - first : first - second;
        }

        /// The value of the id the iterator stands at.
        std::size_t value_ = 0;
    };

    /// A run of consecutive ids: the ids from `first()` on, `size()` of them, in order.
    ///
    /// A model gives one where it adds several variables or constraints at once. It is a random-access, sized view
    /// that computes each id from the first, and a borrowed range: its iterators hold an id each and point into
    /// nothing. Two words, trivially copyable, passed by value.
    ///
    /// @tparam I The type of the ids.
    /// @invariant `first()` names an element, or the block is empty: an empty block may start at the id that names
    ///     nothing. The value of `first()` and `size()` together do not pass the largest `std::size_t`, so the value
    ///     one past the last id is a value; the iterator past the last id holds it without making an id of it.
    template<typename I>
        requires(Index<I> && std::same_as<typename I::Value, std::size_t>)
    class IdBlock : public std::ranges::view_interface<IdBlock<I>>
    {
    public:
        /// The block of the `size` ids from `first` on.
        ///
        /// @param first The first id of the block; it is the first id even of an empty block.
        /// @param size The number of ids.
        /// @pre `first` names an element, or `size` is 0.
        /// @pre `first.value() + size` does not pass the largest `std::size_t`.
        constexpr IdBlock(const I first, const std::size_t size)
            : first_(first)
            , size_(size)
        {
            DCHECK(size == 0 || !is_none(first))
                << "called `IdBlock::IdBlock` with " << first << " and size " << size << ", which has no first id";
            DCHECK(size <= std::numeric_limits<std::size_t>::max() - first_value())
                << "called `IdBlock::IdBlock` with a first id of value " << first_value() << " and size " << size
                << ", which run past the largest std::size_t";
        }

        /// The first id of the block.
        ///
        /// @return The id the block starts at; for an empty block, the id it was made with.
        [[nodiscard]] constexpr I first() const
        {
            return first_;
        }

        /// The number of ids.
        ///
        /// @return The number of ids of the block.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return size_;
        }

        /// The id at `position` of the block.
        ///
        /// @param position The position of the id, from 0.
        /// @return The id whose value is `position` more than that of `first()`.
        /// @pre `position < size()`.
        [[nodiscard]] constexpr I operator[](const std::size_t position) const
        {
            DCHECK(position < size_) << "called `IdBlock::operator[]` with position " << position
                                     << ", past a block of size " << size_;

            return I{first_value() + position};
        }

        /// The first id of the block, as the first element of the range.
        ///
        /// @return `first()`.
        /// @pre `size() > 0`.
        [[nodiscard]] constexpr I front() const
        {
            DCHECK(size_ > 0) << "called `IdBlock::front` on an empty block, which starts at " << first_;

            return first_;
        }

        /// The last id of the block.
        ///
        /// @return The id whose value is `size() - 1` more than that of `first()`.
        /// @pre `size() > 0`.
        [[nodiscard]] constexpr I back() const
        {
            DCHECK(size_ > 0) << "called `IdBlock::back` on an empty block, which starts at " << first_;

            return I{first_value() + (size_ - 1)};
        }

        /// Whether `id` is one of the ids of the block.
        ///
        /// @param id The id asked for.
        /// @return `true` where `id` names an element and `first().value() <= id.value() < first().value() + size()`.
        [[nodiscard]] constexpr bool contains(const I id) const
        {
            return !is_none(id) && first_value() <= id.value() && id.value() - first_value() < size_;
        }

        /// The iterator at the first id.
        ///
        /// @return The iterator at `first()`.
        [[nodiscard]] constexpr IdBlockIterator<I> begin() const
        {
            return IdBlockIterator<I>(first_value());
        }

        /// The iterator past the last id.
        ///
        /// @return The iterator at the id whose value is `size()` more than that of `first()`.
        [[nodiscard]] constexpr IdBlockIterator<I> end() const
        {
            // A value, by the invariant.
            return IdBlockIterator<I>(first_value() + size_);
        }

    private:
        /// The value the ids of the block are counted from: that of `first()`, or 0 for an empty block that starts at
        /// the id that names nothing.
        ///
        /// @return The value of the first id, where it names one.
        [[nodiscard]] constexpr std::size_t first_value() const
        {
            return is_none(first_) ? 0 : first_.value();
        }

        /// The first id.
        I first_;
        /// The number of ids.
        std::size_t size_;
    };
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A block of ids is a borrowed range: each of its iterators holds the id it stands at and points into nothing.
    template<typename I>
        requires(hylix::Index<I> && std::same_as<typename I::Value, std::size_t>)
    inline constexpr bool enable_borrowed_range<hylix::IdBlock<I>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::random_access_iterator<IdBlockIterator<VariableId>>);
    static_assert(std::ranges::random_access_range<IdBlock<VariableId>> &&
                  std::ranges::sized_range<IdBlock<VariableId>>);
    static_assert(std::ranges::borrowed_range<IdBlock<VariableId>> && std::ranges::view<IdBlock<VariableId>>);
    static_assert(std::is_trivially_copyable_v<IdBlock<VariableId>> &&
                  sizeof(IdBlock<VariableId>) == 2 * sizeof(std::size_t));
} // namespace hylix

#endif // HYLIX_FOUNDATION_ID_BLOCK_H_35C58E3A_0A74_4D49_A918_E4069B609E5C
