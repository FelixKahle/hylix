// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The shape of an array of variables or constraints and its row-major arithmetic, `Extents<kRank>`; the walk of
/// every index tuple of a shape, `ExtentsIndices` and its `ExtentsIndicesIterator`; and the two arguments of a
/// subscript that are not an index: `kAll`, of the type `All`, and `Slice`.
///
/// `Extents{3, 4}` is the shape of a 3 by 4 array, of rank 2 and of size 12. It prints as `3 x 4` and hashes. The
/// arithmetic of a row-major walk is its own: the stride of each dimension, the index tuple at a place, the place of
/// an index tuple, and the step of an odometer from one tuple to the next. A subscript of an array takes, per
/// dimension, an index, `kAll` for every index of the dimension, or `Slice{first, count}` for `count` indices from
/// `first`.
///
/// The file uses `number.h`, `printing.h` and `attributes.h` of the foundation, `position_iterator.h` of the
/// collections for the checks of a jump, and Abseil's checks, printing and hashing. `grid.h` uses it, and the model's
/// `add_variables`, `add_binaries` and `add_constraints` take an `Extents`.

#ifndef HYLIX_COLLECTION_EXTENTS_H_DD9BAFAD_1283_4389_ACB2_9CBCC3150F46
#define HYLIX_COLLECTION_EXTENTS_H_DD9BAFAD_1283_4389_ACB2_9CBCC3150F46

#include <algorithm>
#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
#include <ostream>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "absl/strings/str_join.h"

#include "hylix/collection/position_iterator.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    template<std::size_t kRank>
        requires(kRank >= 1)
    class ExtentsIndices;

    /// The shape of an array of rank `kRank`, the size of each of its dimensions, and the arithmetic of its row-major
    /// walk.
    ///
    /// Made from the sizes and written with its name, `Extents{3, 4}`, which deduces the rank; a bare braced list is
    /// none. A default-made one has every size 0. The places of an array of this shape are numbered `0` to `size()`
    /// in row-major order, the last dimension fastest; the tuple past the last, the end, is the first index one past
    /// its extent and every other 0, and for a shape with no place it is the tuple of zeros, which is also the first.
    /// It prints as the sizes joined by ` x `, `3 x 4`, and hashes by its sizes. Trivially copyable, a `std::size_t`
    /// per dimension.
    ///
    /// @tparam kRank The number of dimensions, at least 1.
    /// @invariant The product of the sizes that are not 0 is at most the largest `std::ptrdiff_t`, so that the
    ///     size of the array, of every part of it, and every distance of a walk of it are a `std::ptrdiff_t`.
    template<std::size_t kRank>
        requires(kRank >= 1)
    class Extents
    {
    public:
        /// The extents of every dimension of size 0: the shape of an array with no element.
        constexpr Extents() = default;

        /// The extents of the sizes `sizes`, one per dimension, the first the slowest of a row-major walk.
        ///
        /// @tparam Sizes The types of the sizes, standard integers of any sign.
        /// @param sizes The size of each dimension, in order.
        /// @pre No size is negative.
        /// @pre The product of the sizes that are not 0 is at most the largest `std::ptrdiff_t`.
        template<typename... Sizes>
            requires(sizeof...(Sizes) == kRank && (StandardInteger<Sizes> && ...))
        constexpr explicit Extents(const Sizes... sizes)
            : sizes_{as_size(sizes)...}
        {
            DCHECK(product_fits(sizes_)) << "called `Extents::Extents` with the sizes " << absl::StrCat(*this)
                                         << ", whose product passes the largest std::ptrdiff_t";
        }

        /// The extents of the sizes `sizes`, one per dimension, the first the slowest of a row-major walk.
        ///
        /// @param sizes The size of each dimension, in order.
        /// @pre The product of the sizes that are not 0 is at most the largest `std::ptrdiff_t`.
        constexpr explicit Extents(const std::array<std::size_t, kRank>& sizes)
            : sizes_(sizes)
        {
            DCHECK(product_fits(sizes_)) << "called `Extents::Extents` with the sizes " << absl::StrCat(*this)
                                         << ", whose product passes the largest std::ptrdiff_t";
        }

        /// The number of dimensions.
        ///
        /// @return `kRank`.
        [[nodiscard]] static constexpr std::size_t rank()
        {
            return kRank;
        }

        /// The size of dimension `dimension`.
        ///
        /// @param dimension The dimension, from 0.
        /// @return The size it was made with.
        /// @pre `dimension < kRank`.
        [[nodiscard]] constexpr std::size_t extent(const std::size_t dimension) const
        {
            DCHECK(dimension < kRank) << "called `Extents::extent` with dimension " << dimension << ", past the rank "
                                      << kRank;

            return sizes_[dimension];
        }

        /// The number of places of an array of this shape: the product of the sizes.
        ///
        /// @return The product of the sizes; 0 where one of them is 0.
        [[nodiscard]] constexpr std::size_t size() const
        {
            std::size_t product = 1;
            for (const std::size_t size : sizes_)
            {
                product *= size;
            }
            return product;
        }

        /// The sizes, one per dimension, in order.
        ///
        /// @return The size of each dimension.
        [[nodiscard]] constexpr const std::array<std::size_t, kRank>& sizes() const
        {
            return sizes_;
        }

        /// The row-major stride of each dimension: the distance of places between two tuples whose index differs by
        /// one in that dimension alone. `O(kRank)`.
        ///
        /// @return 1 for the last dimension, and for each other the product of the sizes after it.
        [[nodiscard]] constexpr std::array<std::size_t, kRank> strides() const
        {
            std::array<std::size_t, kRank> strides{};
            std::size_t stride = 1;
            for (auto&& [dimension_stride, size] : std::views::zip(strides, sizes_) | std::views::reverse)
            {
                dimension_stride = stride;
                // Within `std::size_t`: a product of sizes that are not 0, or 0, by the invariant.
                stride *= size;
            }
            return strides;
        }

        /// The index tuple at `place` of the row-major walk. `O(kRank)` divisions.
        ///
        /// @param place The place, from 0; `size()` for the end.
        /// @return The index of each dimension; the end tuple at `size()`.
        /// @pre `place <= size()`.
        [[nodiscard]] constexpr std::array<std::size_t, kRank> indices_at(const std::size_t place) const
        {
            DCHECK(place <= size()) << "called `Extents::indices_at` with place " << place << ", past the extents "
                                    << absl::StrCat(*this) << " of size " << size();

            if (place == size())
            {
                return end_indices();
            }

            std::array<std::size_t, kRank> indices{};
            std::size_t rest = place;
            for (auto&& [index, size] : std::views::zip(indices, sizes_) | std::views::reverse)
            {
                // No size is 0, since the place lies below their product.
                index = rest % size;
                rest /= size;
            }
            return indices;
        }

        /// The place of the index tuple `indices` in the row-major walk. `O(kRank)`, no division.
        ///
        /// @param indices The index of each dimension.
        /// @return `Σ indices[d] · strides()[d]`; `size()` for the end tuple.
        /// @pre `indices` lies within the extents, or is the end tuple.
        [[nodiscard]] constexpr std::size_t place_of(const std::array<std::size_t, kRank>& indices) const
        {
            DCHECK(holds(indices) || indices == end_indices())
                << "called `Extents::place_of` with the indices " << absl::StrJoin(indices, ", ")
                << ", outside the extents " << absl::StrCat(*this);

            std::size_t place = 0;
            for (const auto [index, stride] : std::views::zip(indices, strides()))
            {
                place += index * stride;
            }
            return place;
        }

        /// The tuple past the last of the row-major walk.
        ///
        /// @return The first index equal to its extent and every other 0; every index 0 where the size is 0.
        [[nodiscard]] constexpr std::array<std::size_t, kRank> end_indices() const
        {
            std::array<std::size_t, kRank> indices{};
            if (size() != 0)
            {
                std::get<0>(indices) = std::get<0>(sizes_);
            }
            return indices;
        }

        /// Steps `indices` to the next tuple of the row-major walk, as an odometer does: the last index grows by one,
        /// and one that reaches its extent returns to 0 and carries into the index before. No division.
        ///
        /// @param indices The tuple, changed to the next; the end tuple after the last.
        /// @return The dimension whose index grew; every later one returned to 0.
        /// @pre `indices` lies within the extents.
        constexpr std::size_t advance(std::array<std::size_t, kRank>& indices) const
        {
            DCHECK(holds(indices)) << "called `Extents::advance` with the indices " << absl::StrJoin(indices, ", ")
                                   << ", outside the extents " << absl::StrCat(*this);

            std::size_t dimension = kRank - 1;
            for (auto&& [index, size] : std::views::zip(indices, sizes_) | std::views::drop(1) | std::views::reverse)
            {
                ++index;
                if (index < size)
                {
                    return dimension;
                }
                index = 0;
                --dimension;
            }
            ++std::get<0>(indices);
            return 0;
        }

        /// Steps `indices` to the tuple before in the row-major walk: the last index shrinks by one, and one at 0
        /// goes to one below its extent and borrows from the index before. No division.
        ///
        /// @param indices The tuple, changed to the one before.
        /// @return The dimension whose index shrank; every later one went to one below its extent.
        /// @pre `indices` lies within the extents, or is the end tuple.
        /// @pre `indices` is not the first tuple: its place is not 0.
        constexpr std::size_t retreat(std::array<std::size_t, kRank>& indices) const
        {
            DCHECK(holds(indices) || indices == end_indices())
                << "called `Extents::retreat` with the indices " << absl::StrJoin(indices, ", ")
                << ", outside the extents " << absl::StrCat(*this);
            DCHECK(place_of(indices) != 0)
                << "called `Extents::retreat` with the first indices of the extents " << absl::StrCat(*this);

            std::size_t dimension = kRank - 1;
            for (auto&& [index, size] : std::views::zip(indices, sizes_) | std::views::drop(1) | std::views::reverse)
            {
                if (index > 0)
                {
                    --index;
                    return dimension;
                }
                // Not 0: a tuple whose place is not 0 has no size 0.
                index = size - 1;
                --dimension;
            }
            --std::get<0>(indices);
            return 0;
        }

        /// Whether `indices` lies within the extents: each index below the size of its dimension.
        ///
        /// @param indices The index of each dimension.
        /// @return `true` where every index is below its size; never for a shape with no place.
        [[nodiscard]] constexpr bool holds(const std::array<std::size_t, kRank>& indices) const
        {
            return std::ranges::equal(indices, sizes_, std::ranges::less{});
        }

        /// The walk of every index tuple, in row-major order.
        ///
        /// @return A random-access, sized and borrowed view that holds a copy of the extents.
        [[nodiscard]] constexpr ExtentsIndices<kRank> indices() const;

        /// Whether two extents have the same size in every dimension.
        [[nodiscard]] friend constexpr bool operator==(const Extents&, const Extents&) = default;

        /// Prints the sizes joined by ` x `: `3 x 4`, and `3` for rank 1.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param extents The extents to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Extents& extents)
        {
            const char* separator = "";
            for (const std::size_t size : extents.sizes_)
            {
                absl::Format(&sink, "%s%v", separator, size);
                separator = " x ";
            }
        }

        /// Writes the text `AbslStringify` writes, `3 x 4`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param extents The extents to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Extents& extents)
        {
            return stream << absl::StrCat(extents);
        }

        /// Hashes the extents by their sizes.
        ///
        /// @tparam State The state the sizes are combined into.
        /// @param state The state the sizes are combined into.
        /// @param extents The extents to hash.
        /// @return The state that has taken the sizes in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const Extents& extents)
        {
            return State::combine(std::move(state), extents.sizes_);
        }

    private:
        /// A size as a `std::size_t`.
        ///
        /// @tparam Size The type of the size.
        /// @param size The size.
        /// @return The same number, as a `std::size_t`.
        /// @pre `size` is not negative.
        template<typename Size>
            requires(StandardInteger<Size>)
        [[nodiscard]] static constexpr std::size_t as_size(const Size size)
        {
            DCHECK(std::cmp_greater_equal(size, 0)) << "called `Extents::Extents` with the negative size " << +size;

            // Exact where the precondition holds: a non-negative integer of a standard type lies within
            // `std::size_t`.
            return static_cast<std::size_t>(size);
        }

        /// Whether the product of the sizes that are not 0 is at most the largest `std::ptrdiff_t`.
        ///
        /// @param sizes The sizes.
        /// @return `true` where the product, the zeros left out, does not pass the largest `std::ptrdiff_t`.
        [[nodiscard]] static constexpr bool product_fits(const std::array<std::size_t, kRank>& sizes)
        {
            // Exact: the largest `std::ptrdiff_t` is positive and below the largest `std::size_t`.
            constexpr std::size_t kLargest = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
            std::size_t product = 1;
            for (const std::size_t size : sizes)
            {
                if (size == 0)
                {
                    continue;
                }
                if (product > kLargest / size)
                {
                    return false;
                }
                product *= size;
            }
            return true;
        }

        /// The size of each dimension, in order.
        std::array<std::size_t, kRank> sizes_{};
    };

    /// The extents of the sizes given, of the rank of their number: `Extents{3, 4}` is an `Extents<2>`.
    ///
    /// @tparam Sizes The types of the sizes.
    template<typename... Sizes>
        requires(sizeof...(Sizes) >= 1 && (StandardInteger<Sizes> && ...))
    Extents(Sizes...) -> Extents<sizeof...(Sizes)>;

    /// An iterator over the index tuples of a shape in row-major order: it holds the shape and the tuple it stands
    /// at, and steps as an odometer, dividing nothing.
    ///
    /// It is a random-access iterator whose element is the `std::array` of indices, read by value. A step is an
    /// addition and, at the end of a dimension, a carry; only a jump (`+=`, `+`, `-=`, `-`, `[]`) works out its tuple
    /// by division. Two iterators compare by their tuples and are of one shape where they are compared. It points
    /// into nothing, so its walk is borrowed. A default iterator is the end of the empty shape.
    ///
    /// @tparam kRank The rank of the shape.
    /// @invariant The tuple lies within the extents, or is their end tuple.
    template<std::size_t kRank>
        requires(kRank >= 1)
    class ExtentsIndicesIterator
    {
    public:
        /// The concept the iterator models: `std::random_access_iterator`.
        using iterator_concept = std::random_access_iterator_tag;
        /// The category of the iterator to code written before C++20: an input iterator, since reading one gives a
        /// value and not a reference.
        using iterator_category = std::input_iterator_tag;
        /// The type of an element: the index of each dimension.
        using value_type = std::array<std::size_t, kRank>;
        /// The type of the distance between two iterators.
        using difference_type = std::ptrdiff_t;

        /// The iterator at the end of the empty shape.
        constexpr ExtentsIndicesIterator() = default;

        /// The index tuple the iterator stands at.
        ///
        /// @return The index of each dimension.
        /// @pre The iterator stands within the walk, not at its end.
        [[nodiscard]] constexpr value_type operator*() const
        {
            DCHECK(extents_.holds(indices_))
                << "called `ExtentsIndicesIterator::operator*` at the end of the extents " << absl::StrCat(extents_);

            return indices_;
        }

        /// The index tuple `offset` places past the iterator's.
        ///
        /// @param offset The distance from this iterator, of either sign.
        /// @return The tuple there.
        /// @pre The place reached lies within the walk, not at its end.
        [[nodiscard]] constexpr value_type operator[](const difference_type offset) const
        {
            const std::size_t place = extents_.place_of(indices_);
            DCHECK(is_step_within(place, offset, extents_.size()) &&
                   place + static_cast<std::size_t>(offset) != extents_.size())
                << "called `ExtentsIndicesIterator::operator[]` with the offset " << offset << " from place " << place
                << ", outside the extents " << absl::StrCat(extents_) << " of size " << extents_.size();

            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            return extents_.indices_at(place + static_cast<std::size_t>(offset));
        }

        /// Moves the iterator to the next tuple, as an odometer.
        ///
        /// @return This iterator.
        /// @pre The iterator stands within the walk, not at its end.
        constexpr ExtentsIndicesIterator& operator++()
        {
            DCHECK(extents_.holds(indices_))
                << "called `ExtentsIndicesIterator::operator++` at the end of the extents " << absl::StrCat(extents_);

            extents_.advance(indices_);
            return *this;
        }

        /// Moves the iterator to the next tuple.
        ///
        /// @return The iterator as it stood before.
        /// @pre The iterator stands within the walk, not at its end.
        constexpr ExtentsIndicesIterator operator++(int)
        {
            ExtentsIndicesIterator before = *this;
            ++*this;
            return before;
        }

        /// Moves the iterator to the tuple before.
        ///
        /// @return This iterator.
        /// @pre The iterator stands past the first tuple.
        constexpr ExtentsIndicesIterator& operator--()
        {
            DCHECK(extents_.place_of(indices_) != 0)
                << "called `ExtentsIndicesIterator::operator--` at the first indices of the extents "
                << absl::StrCat(extents_);

            extents_.retreat(indices_);
            return *this;
        }

        /// Moves the iterator to the tuple before.
        ///
        /// @return The iterator as it stood before.
        /// @pre The iterator stands past the first tuple.
        constexpr ExtentsIndicesIterator operator--(int)
        {
            ExtentsIndicesIterator before = *this;
            --*this;
            return before;
        }

        /// Moves the iterator by `offset` places.
        ///
        /// @param offset The distance to move, of either sign.
        /// @return This iterator.
        /// @pre The place reached lies within the walk or at its end.
        constexpr ExtentsIndicesIterator& operator+=(const difference_type offset)
        {
            const std::size_t place = extents_.place_of(indices_);
            DCHECK(is_step_within(place, offset, extents_.size()))
                << "called `ExtentsIndicesIterator::operator+=` with the offset " << offset << " from place " << place
                << ", outside the extents " << absl::StrCat(extents_) << " of size " << extents_.size();

            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            indices_ = extents_.indices_at(place + static_cast<std::size_t>(offset));
            return *this;
        }

        /// Moves the iterator back by `offset` places.
        ///
        /// @param offset The distance to move back, of either sign.
        /// @return This iterator.
        /// @pre The place reached lies within the walk or at its end.
        constexpr ExtentsIndicesIterator& operator-=(const difference_type offset)
        {
            const std::size_t place = extents_.place_of(indices_);
            DCHECK(is_step_back_within(place, offset, extents_.size()))
                << "called `ExtentsIndicesIterator::operator-=` with the offset " << offset << " from place " << place
                << ", outside the extents " << absl::StrCat(extents_) << " of size " << extents_.size();

            // The conversion and the difference are both modulo `2^N`, so a negative offset adds its size exactly.
            indices_ = extents_.indices_at(place - static_cast<std::size_t>(offset));
            return *this;
        }

        /// The iterator `offset` places past `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move, of either sign.
        /// @return The iterator moved.
        /// @pre The place reached lies within the walk or at its end.
        [[nodiscard]] friend constexpr ExtentsIndicesIterator operator+(ExtentsIndicesIterator iterator,
                                                                        const difference_type offset)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` places past `iterator`.
        ///
        /// @param offset The distance to move, of either sign.
        /// @param iterator The iterator moved from.
        /// @return The iterator moved.
        /// @pre The place reached lies within the walk or at its end.
        [[nodiscard]] friend constexpr ExtentsIndicesIterator operator+(const difference_type offset,
                                                                        ExtentsIndicesIterator iterator)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` places before `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move back, of either sign.
        /// @return The iterator moved.
        /// @pre The place reached lies within the walk or at its end.
        [[nodiscard]] friend constexpr ExtentsIndicesIterator operator-(ExtentsIndicesIterator iterator,
                                                                        const difference_type offset)
        {
            iterator -= offset;
            return iterator;
        }

        /// The distance from `start` to `stop`.
        ///
        /// @param stop The iterator the distance is measured to.
        /// @param start The iterator the distance is measured from.
        /// @return The place of `stop` less that of `start`, negative where `stop` stands before.
        /// @pre The two iterators walk one shape.
        [[nodiscard]] friend constexpr difference_type operator-(const ExtentsIndicesIterator& stop,
                                                                 const ExtentsIndicesIterator& start)
        {
            DCHECK(stop.extents_ == start.extents_)
                << "called `ExtentsIndicesIterator::operator-` with iterators of the extents "
                << absl::StrCat(stop.extents_) << " and " << absl::StrCat(start.extents_);

            // Exact: both places are at most the size, which the invariant of `Extents` bounds by the largest
            // `std::ptrdiff_t`.
            return signed_distance(stop.extents_.place_of(stop.indices_), start.extents_.place_of(start.indices_));
        }

        /// Whether two iterators of one shape stand at one tuple.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return `true` where their tuples are equal.
        [[nodiscard]] friend constexpr bool operator==(const ExtentsIndicesIterator& first,
                                                       const ExtentsIndicesIterator& second)
        {
            return first.indices_ == second.indices_;
        }

        /// The order of two iterators of one shape: the row-major order of their tuples.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return The lexicographic order of the tuples.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(const ExtentsIndicesIterator& first,
                                                                        const ExtentsIndicesIterator& second)
        {
            return first.indices_ <=> second.indices_;
        }

    private:
        friend class ExtentsIndices<kRank>;

        /// The iterator at the tuple `indices` of the shape `extents`.
        ///
        /// @param extents The shape.
        /// @param indices The tuple, within the extents or their end tuple.
        constexpr ExtentsIndicesIterator(const Extents<kRank>& extents, const std::array<std::size_t, kRank>& indices)
            : extents_(extents)
            , indices_(indices)
        {
        }

        /// The shape walked.
        Extents<kRank> extents_;
        /// The tuple the iterator stands at.
        std::array<std::size_t, kRank> indices_{};
    };

    /// The walk of every index tuple of a shape, in row-major order: what `Extents::indices()` gives.
    ///
    /// It holds a copy of the shape, so it is a random-access, sized and borrowed view, of `kRank` words.
    ///
    /// @tparam kRank The rank of the shape.
    template<std::size_t kRank>
        requires(kRank >= 1)
    class ExtentsIndices : public std::ranges::view_interface<ExtentsIndices<kRank>>
    {
    public:
        /// The walk of the empty shape.
        constexpr ExtentsIndices() = default;

        /// The walk of the tuples of `extents`.
        ///
        /// @param extents The shape, held by value.
        constexpr explicit ExtentsIndices(const Extents<kRank>& extents)
            : extents_(extents)
        {
        }

        /// The number of tuples.
        ///
        /// @return The size of the shape.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return extents_.size();
        }

        /// The iterator at the first tuple, every index 0.
        ///
        /// @return The iterator.
        [[nodiscard]] constexpr ExtentsIndicesIterator<kRank> begin() const
        {
            return ExtentsIndicesIterator<kRank>(extents_, std::array<std::size_t, kRank>{});
        }

        /// The iterator at the end tuple.
        ///
        /// @return The iterator.
        [[nodiscard]] constexpr ExtentsIndicesIterator<kRank> end() const
        {
            return ExtentsIndicesIterator<kRank>(extents_, extents_.end_indices());
        }

    private:
        /// The shape walked.
        Extents<kRank> extents_;
    };

    template<std::size_t kRank>
        requires(kRank >= 1)
    constexpr ExtentsIndices<kRank> Extents<kRank>::indices() const
    {
        return ExtentsIndices<kRank>(*this);
    }

    /// The type of `kAll`, the argument of a subscript that takes every index of its dimension. It holds nothing.
    struct All
    {
    };

    /// Every index of a dimension, as an argument of a subscript: `flow[arc, hylix::kAll, period]` is the
    /// commodities of one arc and period.
    inline constexpr All kAll{};

    /// The `count` indices of a dimension from `first` on, as an argument of a subscript:
    /// `flow[hylix::kAll, commodity, hylix::Slice{0, 4}]` is the first four periods of one commodity.
    struct Slice
    {
        /// The first index of the slice.
        std::size_t first = 0;
        /// The number of indices of the slice; 0 for an empty one.
        std::size_t count = 0;
    };

    static_assert(std::is_trivially_copyable_v<Extents<3>> && sizeof(Extents<3>) == 3 * sizeof(std::size_t));
    static_assert(std::is_empty_v<All> && std::is_trivially_copyable_v<Slice>);
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// The walk of the index tuples of a shape is a borrowed range: each of its iterators holds the shape and a tuple.
    template<std::size_t kRank>
        requires(kRank >= 1)
    inline constexpr bool enable_borrowed_range<hylix::ExtentsIndices<kRank>> = true;
} // namespace std::ranges

/// `std::format` prints extents as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam kRank The number of dimensions.
template<std::size_t kRank>
    requires(kRank >= 1)
struct std::formatter<hylix::Extents<kRank>>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes `3 x 4` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param extents The extents to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Extents<kRank>& extents,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(extents), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes extents as `AbslHashValue` does.
///
/// @tparam kRank The number of dimensions.
template<std::size_t kRank>
    requires(kRank >= 1)
struct std::hash<hylix::Extents<kRank>>
{
    /// The hash of `extents`.
    ///
    /// @param extents The extents to hash.
    /// @return The hash `absl::Hash` gives the extents.
    [[nodiscard]] std::size_t operator()(const hylix::Extents<kRank>& extents) const
    {
        return absl::Hash<hylix::Extents<kRank>>{}(extents);
    }
};

namespace hylix
{
    static_assert(std::formattable<Extents<1>, char> && std::formattable<Extents<3>, char>);
    static_assert(std::random_access_iterator<ExtentsIndicesIterator<2>>);
    static_assert(std::ranges::random_access_range<ExtentsIndices<2>> && std::ranges::sized_range<ExtentsIndices<2>>);
    static_assert(std::ranges::borrowed_range<ExtentsIndices<2>> && std::ranges::view<ExtentsIndices<2>>);
} // namespace hylix

#endif // HYLIX_COLLECTION_EXTENTS_H_DD9BAFAD_1283_4389_ACB2_9CBCC3150F46
