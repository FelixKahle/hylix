// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A dense array of variables or constraints: `Grid<H, kRank>`, its iterator `GridIterator`, and the walk of its
/// indices and handles, `GridEntries` of `GridEntry`.
///
/// `model.add_variables(Extents{arcs, commodities, periods})` adds a block of consecutive variables and gives a
/// `Grid<Variable, 3>` of it. A grid stores no handle: it is the block's first id, the extents, and a stride per
/// dimension, from which the id of any element is arithmetic. `flow[arc, commodity, period]` is a `Variable`;
/// `flow[arc, kAll, period]` and `flow[kAll, commodity, Slice{0, 4}]` are grids of the rank that is left, with the
/// strides of the grid they were cut from, so a row, a column and a block of an array are all one type. A grid is a
/// random-access, sized and borrowed range of its handles in row-major order, walked as an odometer that divides
/// nothing, a few words passed by value; where its handle is an expression it is summed and weighted by the free
/// functions, `sum(flow[arc, kAll, period])` and `dot(cost, flow)`, as every range is.
///
/// The file uses `handle.h`, `extents.h`, `grid_subscript.h` and `position_iterator.h` of the collections,
/// `id_block.h`, `typed_index.h`, `number.h` and `attributes.h` of the foundation, `variable.h` of the expressions, and
/// Abseil's checks. `collections.h` names its aliases,
/// and the model's `add_variables`, `add_binaries` and `add_constraints` give one.

#ifndef HYLIX_COLLECTION_GRID_H_9C5F537D_9483_4403_9858_821AADC06957
#define HYLIX_COLLECTION_GRID_H_9C5F537D_9483_4403_9858_821AADC06957

#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/grid_subscript.h"
#include "hylix/collection/handle.h"
#include "hylix/collection/position_iterator.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    template<typename H, std::size_t kRank>
        requires(Handle<H> && kRank >= 1)
    class Grid;

    template<typename H, std::size_t kRank>
        requires(Handle<H> && kRank >= 1)
    class GridEntries;

    /// The indices of an element of a grid and its handle: what a walk of `entries()` gives, for the loop that needs
    /// both.
    ///
    /// @tparam H The type of the handle.
    /// @tparam kRank The rank of the grid.
    template<typename H, std::size_t kRank>
        requires(Handle<H> && kRank >= 1)
    struct GridEntry
    {
        /// The index of the element in each dimension, in order.
        std::array<std::size_t, kRank> indices{};
        /// The handle of the element.
        H handle;
    };

    /// An iterator over the elements of a grid in row-major order, which steps as an odometer: it keeps the indices
    /// it stands at and the id there, and a step is an addition and, at the end of a dimension, a carry.
    ///
    /// Only a jump (`+=`, `+`, `-=`, `-`, `[]`) works out its indices by division. Reading it gives the handle of the
    /// element, or with `Element` a `GridEntry` its indices and handle too, by value. It holds the grid's first id,
    /// extents and strides, and points into nothing, so its walk is borrowed; trivially copyable. Two iterators
    /// compare by their indices and are of one grid where they are compared. The end is the end tuple of the
    /// extents. A default iterator is the end of an empty grid.
    ///
    /// @tparam H The type of the handle.
    /// @tparam kRank The rank of the grid.
    /// @tparam Element What reading gives: `H`, or `GridEntry<H, kRank>`.
    /// @invariant The indices lie within the extents or are their end tuple, and the id is that of the indices.
    template<typename H, std::size_t kRank, typename Element = H>
        requires(Handle<H> && kRank >= 1 && (std::same_as<Element, H> || std::same_as<Element, GridEntry<H, kRank>>))
    class GridIterator
    {
    public:
        /// The concept the iterator models: `std::random_access_iterator`.
        using iterator_concept = std::random_access_iterator_tag;
        /// The category of the iterator to code written before C++20: an input iterator, since reading one gives a
        /// value and not a reference.
        using iterator_category = std::input_iterator_tag;
        /// The type of an element.
        using value_type = Element;
        /// The type of the distance between two iterators.
        using difference_type = std::ptrdiff_t;

        /// The iterator at the end of an empty grid.
        constexpr GridIterator() = default;

        /// The element the iterator stands at.
        ///
        /// @return Its handle, or its indices and handle.
        /// @pre The iterator stands within the grid, not at its end.
        [[nodiscard]] constexpr value_type operator*() const
        {
            DCHECK(extents_.holds(indices_))
                << "called `GridIterator::operator*` at the end of a grid of size " << extents_.size();

            return read(indices_, id_);
        }

        /// The element `offset` places past the iterator's.
        ///
        /// @param offset The distance from this iterator, of either sign.
        /// @return Its handle, or its indices and handle.
        /// @pre The place reached lies within the grid, not at its end.
        [[nodiscard]] constexpr value_type operator[](const difference_type offset) const
        {
            const std::size_t place = extents_.place_of(indices_);
            DCHECK(is_step_within(place, offset, extents_.size()) &&
                   place + static_cast<std::size_t>(offset) != extents_.size())
                << "called `GridIterator::operator[]` with the offset " << offset << " from place " << place
                << ", outside a grid of size " << extents_.size();

            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            const std::array<std::size_t, kRank> indices =
                extents_.indices_at(place + static_cast<std::size_t>(offset));
            return read(indices, id_at(indices));
        }

        /// Moves the iterator to the next element: an addition, and a carry at the end of a dimension.
        ///
        /// @return This iterator.
        /// @pre The iterator stands within the grid, not at its end.
        constexpr GridIterator& operator++()
        {
            DCHECK(extents_.holds(indices_))
                << "called `GridIterator::operator++` at the end of a grid of size " << extents_.size();

            const std::size_t dimension = extents_.advance(indices_);
            id_ += stride_of(dimension);
            // Each later index went from one below its size to 0.
            for (const auto [size, stride] :
                 std::views::zip(extents_.sizes(), strides_) | std::views::drop(dimension + 1))
            {
                id_ -= (size - 1) * stride;
            }
            return *this;
        }

        /// Moves the iterator to the next element.
        ///
        /// @return The iterator as it stood before.
        /// @pre The iterator stands within the grid, not at its end.
        constexpr GridIterator operator++(int)
        {
            GridIterator before = *this;
            ++*this;
            return before;
        }

        /// Moves the iterator to the element before: a subtraction, and a borrow at the start of a dimension.
        ///
        /// @return This iterator.
        /// @pre The iterator stands past the first element.
        constexpr GridIterator& operator--()
        {
            DCHECK(extents_.place_of(indices_) != 0)
                << "called `GridIterator::operator--` at the first element of a grid of size " << extents_.size();

            const std::size_t dimension = extents_.retreat(indices_);
            id_ -= stride_of(dimension);
            // Each later index went from 0 to one below its size.
            for (const auto [size, stride] :
                 std::views::zip(extents_.sizes(), strides_) | std::views::drop(dimension + 1))
            {
                id_ += (size - 1) * stride;
            }
            return *this;
        }

        /// Moves the iterator to the element before.
        ///
        /// @return The iterator as it stood before.
        /// @pre The iterator stands past the first element.
        constexpr GridIterator operator--(int)
        {
            GridIterator before = *this;
            --*this;
            return before;
        }

        /// Moves the iterator by `offset` places.
        ///
        /// @param offset The distance to move, of either sign.
        /// @return This iterator.
        /// @pre The place reached lies within the grid or at its end.
        constexpr GridIterator& operator+=(const difference_type offset)
        {
            const std::size_t place = extents_.place_of(indices_);
            DCHECK(is_step_within(place, offset, extents_.size()))
                << "called `GridIterator::operator+=` with the offset " << offset << " from place " << place
                << ", outside a grid of size " << extents_.size();

            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            jump_to(place + static_cast<std::size_t>(offset));
            return *this;
        }

        /// Moves the iterator back by `offset` places.
        ///
        /// @param offset The distance to move back, of either sign.
        /// @return This iterator.
        /// @pre The place reached lies within the grid or at its end.
        constexpr GridIterator& operator-=(const difference_type offset)
        {
            const std::size_t place = extents_.place_of(indices_);
            DCHECK(is_step_back_within(place, offset, extents_.size()))
                << "called `GridIterator::operator-=` with the offset " << offset << " from place " << place
                << ", outside a grid of size " << extents_.size();

            // The conversion and the difference are both modulo `2^N`, so a negative offset adds its size exactly.
            jump_to(place - static_cast<std::size_t>(offset));
            return *this;
        }

        /// The iterator `offset` places past `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move, of either sign.
        /// @return The iterator moved.
        /// @pre The place reached lies within the grid or at its end.
        [[nodiscard]] friend constexpr GridIterator operator+(GridIterator iterator, const difference_type offset)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` places past `iterator`.
        ///
        /// @param offset The distance to move, of either sign.
        /// @param iterator The iterator moved from.
        /// @return The iterator moved.
        /// @pre The place reached lies within the grid or at its end.
        [[nodiscard]] friend constexpr GridIterator operator+(const difference_type offset, GridIterator iterator)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` places before `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move back, of either sign.
        /// @return The iterator moved.
        /// @pre The place reached lies within the grid or at its end.
        [[nodiscard]] friend constexpr GridIterator operator-(GridIterator iterator, const difference_type offset)
        {
            iterator -= offset;
            return iterator;
        }

        /// The distance from `start` to `stop`.
        ///
        /// @param stop The iterator the distance is measured to.
        /// @param start The iterator the distance is measured from.
        /// @return The place of `stop` less that of `start`, negative where `stop` stands before.
        /// @pre The two iterators walk one grid.
        [[nodiscard]] friend constexpr difference_type operator-(const GridIterator& stop, const GridIterator& start)
        {
            DCHECK(stop.first_ == start.first_ && stop.extents_ == start.extents_ && stop.strides_ == start.strides_)
                << "called `GridIterator::operator-` with iterators of two grids, from " << stop.first_ << " of "
                << absl::StrCat(stop.extents_) << " and from " << start.first_ << " of "
                << absl::StrCat(start.extents_);

            // Exact: both places are at most the size, which the invariant of `Extents` bounds by the largest
            // `std::ptrdiff_t`.
            return signed_distance(stop.extents_.place_of(stop.indices_), start.extents_.place_of(start.indices_));
        }

        /// Whether two iterators of one grid stand at one element.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return `true` where their indices are equal.
        [[nodiscard]] friend constexpr bool operator==(const GridIterator& first, const GridIterator& second)
        {
            return first.indices_ == second.indices_;
        }

        /// The order of two iterators of one grid: the row-major order of their indices.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return The lexicographic order of the indices.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(const GridIterator& first,
                                                                        const GridIterator& second)
        {
            return first.indices_ <=> second.indices_;
        }

    private:
        friend class Grid<H, kRank>;
        friend class GridEntries<H, kRank>;

        /// The iterator at `indices` of the grid of the first id `first`, the shape `extents` and the strides
        /// `strides`.
        ///
        /// @param first The id of the element at the indices all 0.
        /// @param extents The shape of the grid.
        /// @param strides The stride of each dimension of the grid.
        /// @param indices The indices, within the extents or their end tuple.
        constexpr GridIterator(const IdOf<H> first, const Extents<kRank>& extents,
                               const std::array<std::size_t, kRank>& strides,
                               const std::array<std::size_t, kRank>& indices)
            : first_(first)
            , extents_(extents)
            , strides_(strides)
            , indices_(indices)
            , id_(id_at(indices))
        {
        }

        /// The value of the id of the element at `indices`.
        ///
        /// @param indices The indices, within the extents or their end tuple.
        /// @return `first + Σ indices[d] · strides[d]`.
        [[nodiscard]] constexpr std::size_t id_at(const std::array<std::size_t, kRank>& indices) const
        {
            // A default grid is empty and starts at the id that names nothing; its walk is counted from 0.
            std::size_t id = is_none(first_) ? 0 : first_.value();
            for (const auto [index, stride] : std::views::zip(indices, strides_))
            {
                id += index * stride;
            }
            return id;
        }

        /// The stride of dimension `dimension`.
        ///
        /// @param dimension The dimension, from 0.
        /// @return Its stride.
        /// @pre `dimension < kRank`.
        [[nodiscard]] constexpr std::size_t stride_of(const std::size_t dimension) const
        {
            DCHECK(dimension < kRank) << "called `GridIterator::stride_of` with dimension " << dimension
                                      << ", past the rank " << kRank;

            return strides_[dimension];
        }

        /// Moves the iterator to `place`: the one step that divides.
        ///
        /// @param place The place, at most the size.
        constexpr void jump_to(const std::size_t place)
        {
            indices_ = extents_.indices_at(place);
            id_ = id_at(indices_);
        }

        /// What reading gives at `indices`, whose id has the value `id`.
        ///
        /// @param indices The indices of the element.
        /// @param id The value of its id.
        /// @return Its handle, or its indices and handle.
        [[nodiscard]] static constexpr value_type read(const std::array<std::size_t, kRank>& indices,
                                                       const std::size_t id)
        {
            if constexpr (std::same_as<Element, H>)
            {
                return H(IdOf<H>{id});
            }
            else
            {
                return GridEntry<H, kRank>{
                    .indices = indices,
                    .handle = H(IdOf<H>{id}),
                };
            }
        }

        /// The id of the element at the indices all 0; the default id for a default iterator.
        IdOf<H> first_;
        /// The shape of the grid.
        Extents<kRank> extents_;
        /// The stride of each dimension of the grid.
        std::array<std::size_t, kRank> strides_{};
        /// The indices the iterator stands at.
        std::array<std::size_t, kRank> indices_{};
        /// The value of the id at the indices.
        std::size_t id_ = 0;
    };

    /// The iterator of the entries of a grid: the odometer of `GridIterator`, read as indices and handle.
    ///
    /// @tparam H The type of the handle.
    /// @tparam kRank The rank of the grid.
    template<typename H, std::size_t kRank>
        requires(Handle<H> && kRank >= 1)
    using GridEntriesIterator = GridIterator<H, kRank, GridEntry<H, kRank>>;

    /// A dense array of rank `kRank` of handles of consecutive ids: the variables `model.add_variables(extents)` adds,
    /// a row, a column or a block of them.
    ///
    /// A grid stores no handle. It is a first id, the extents and a stride per dimension, and the element at the
    /// indices `i` is the handle of the id `first + Σ i[d] · stride[d]`. A grid made from a block has the row-major
    /// strides of its extents; a grid cut from it by a subscript keeps its strides, so a row, a column and a block
    /// are grids alike. It is a random-access, sized and borrowed range of its handles in row-major order, and a view,
    /// walked by an odometer that divides nothing. A default-made grid is empty. Trivially copyable,
    /// `8 + 16 · kRank` bytes, passed by value.
    ///
    /// Where the handle is an expression, a `Variable` or a `BinaryVariable`, a grid is summed and weighted by the
    /// free functions `sum` and `dot`, and by `dot` of coefficients that carry their shape (`shaped_coefficients.h`);
    /// a grid of constraints is neither.
    ///
    /// @tparam H The type of the handle: `Variable`, `BinaryVariable`, `ConstraintId`.
    /// @tparam kRank The number of dimensions, at least 1.
    /// @invariant The id of every element is that of one of the elements of the block the grid was made from or cut
    ///     from, so that its arithmetic does not pass the largest `std::size_t`.
    template<typename H, std::size_t kRank>
        requires(Handle<H> && kRank >= 1)
    class Grid : public std::ranges::view_interface<Grid<H, kRank>>
    {
    public:
        /// The empty grid: every extent 0.
        constexpr Grid() = default;

        /// The grid of the ids of `block`, in row-major order of `extents`: the first id of the block at the indices
        /// all 0, the last at the indices each one below its extent.
        ///
        /// @param block The block of ids, one per element.
        /// @param extents The size of each dimension.
        /// @pre `block.size() == extents.size()`.
        constexpr Grid(const IdBlock<IdOf<H>> block, const Extents<kRank> extents)
            : first_(block.first())
            , extents_(extents)
            , strides_(extents.strides())
        {
            DCHECK(block.size() == extents.size())
                << "called `Grid::Grid` with a block of " << block.size() << " ids and the extents "
                << absl::StrCat(extents) << " of " << extents.size() << " places";
        }

        /// The element at the indices given, or the part of the grid they cut: one argument per dimension, each an
        /// index, `kAll` or a `Slice`.
        ///
        /// With every argument an index, `flow[arc, commodity, period]`, it is the handle of the element there.
        /// Otherwise it is the grid of the dimensions whose argument is `kAll` or a `Slice`, in their order:
        /// `flow[arc, kAll, period]` is a `Grid<H, 1>`, `flow[kAll, commodity, Slice{0, 4}]` a `Grid<H, 2>`.
        /// `O(kRank)`, no allocation.
        ///
        /// @tparam Arguments The types of the arguments: standard integers, `All`, `Slice`.
        /// @param arguments The argument of each dimension, in order.
        /// @return An `H` where every argument is an index; a `Grid<H, kKeptDimensions<Arguments...>>` otherwise.
        /// @pre Each index is not negative and is below the extent of its dimension.
        /// @pre Each slice lies within its dimension: `first + count` is at most the extent.
        template<typename... Arguments>
            requires(sizeof...(Arguments) == kRank && (GridSubscript<Arguments> && ...))
        [[nodiscard]] constexpr auto operator[](const Arguments... arguments) const
        {
            return cut(std::index_sequence_for<Arguments...>{}, arguments...);
        }

        /// The shape of the grid.
        ///
        /// @return The size of each dimension.
        [[nodiscard]] constexpr Extents<kRank> extents() const
        {
            return extents_;
        }

        /// The size of dimension `dimension`.
        ///
        /// @param dimension The dimension, from 0.
        /// @return The number of indices of the dimension.
        /// @pre `dimension < kRank`.
        [[nodiscard]] constexpr std::size_t extent(const std::size_t dimension) const
        {
            DCHECK(dimension < kRank) << "called `Grid::extent` with dimension " << dimension << ", past the rank "
                                      << kRank;

            return extents_.sizes()[dimension];
        }

        /// The number of elements.
        ///
        /// @return The product of the extents.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return extents_.size();
        }

        /// Whether the grid has no element.
        ///
        /// @return `true` where an extent is 0.
        [[nodiscard]] constexpr bool empty() const
        {
            return size() == 0;
        }

        /// The iterator at the first element of the row-major walk.
        ///
        /// @return The iterator at the indices all 0.
        [[nodiscard]] constexpr GridIterator<H, kRank> begin() const
        {
            return GridIterator<H, kRank>(first_, extents_, strides_, std::array<std::size_t, kRank>{});
        }

        /// The iterator past the last element of the row-major walk.
        ///
        /// @return The iterator at the end tuple of the extents.
        [[nodiscard]] constexpr GridIterator<H, kRank> end() const
        {
            return GridIterator<H, kRank>(first_, extents_, strides_, extents_.end_indices());
        }

        /// The walk of the indices and the handle of each element, in row-major order.
        ///
        /// @return The entries, a random-access, sized and borrowed view that holds a copy of the grid.
        [[nodiscard]] constexpr GridEntries<H, kRank> entries() const;

    private:
        template<typename OtherH, std::size_t kOtherRank>
            requires(Handle<OtherH> && kOtherRank >= 1)
        friend class Grid;
        friend class GridEntries<H, kRank>;

        /// The grid of the ids from `first`, of the shape `extents` and the strides `strides`: a part of another.
        ///
        /// @param first The id of the element at the indices all 0.
        /// @param extents The size of each dimension.
        /// @param strides The distance of ids between two elements whose index differs by one in each dimension.
        constexpr Grid(const IdOf<H> first, const Extents<kRank> extents, const std::array<std::size_t, kRank>& strides)
            : first_(first)
            , extents_(extents)
            , strides_(strides)
        {
        }

        /// The handle or the part the arguments of a subscript give, the dimension of each argument known.
        ///
        /// @tparam kDimensions The dimensions, `0` to `kRank - 1`.
        /// @tparam Arguments The types of the arguments.
        /// @param arguments The argument of each dimension, in order.
        /// @return An `H` where every argument is an index; a `Grid<H, kKeptDimensions<Arguments...>>` otherwise.
        /// @pre Each index is not negative and is below the extent of its dimension.
        /// @pre Each slice lies within its dimension: `first + count` is at most the extent.
        template<std::size_t... kDimensions, typename... Arguments>
            requires(sizeof...(kDimensions) == kRank && sizeof...(Arguments) == kRank &&
                     (GridSubscript<Arguments> && ...))
        [[nodiscard]] constexpr auto cut(std::index_sequence<kDimensions...> /*dimensions*/,
                                         const Arguments... arguments) const
        {
            const std::array<DimensionCut, kRank> cuts{
                cut_dimension(arguments, kDimensions, std::get<kDimensions>(extents_.sizes()),
                              std::get<kDimensions>(strides_))...,
            };
            return assemble<kKeptDimensions<Arguments...>>(cuts);
        }

        /// The handle, or the grid of the dimensions kept, that the cuts of every dimension give.
        ///
        /// @tparam kLeft The number of dimensions kept.
        /// @param cuts What the argument of each dimension made of it, in order.
        /// @return An `H` where `kLeft` is 0; a `Grid<H, kLeft>` otherwise.
        template<std::size_t kLeft>
            requires(kLeft <= kRank)
        [[nodiscard]] constexpr auto assemble(const std::array<DimensionCut, kRank>& cuts) const
        {
            std::size_t offset = 0;
            std::array<std::size_t, kLeft> extents{};
            std::array<std::size_t, kLeft> strides{};
            auto next_extent = extents.begin();
            auto next_stride = strides.begin();
            for (const DimensionCut& dimension_cut : cuts)
            {
                offset += dimension_cut.offset;
                if (dimension_cut.kept.has_value())
                {
                    DCHECK(next_extent != extents.end())
                        << "a subscript should keep no more than its " << kLeft << " dimensions that are no index";
                    *next_extent++ = dimension_cut.kept->extent;
                    *next_stride++ = dimension_cut.kept->stride;
                }
            }

            const IdOf<H> first{first_.value() + offset};
            if constexpr (kLeft == 0)
            {
                return H(first);
            }
            else
            {
                return Grid<H, kLeft>(first, Extents<kLeft>(extents), strides);
            }
        }

        /// What an index makes of its dimension: it fixes it, and moves the first element by its stride times.
        ///
        /// @tparam Index The type of the index.
        /// @param index The index.
        /// @param dimension The dimension.
        /// @param extent The extent of the dimension.
        /// @param stride The stride of the dimension.
        /// @return The cut that keeps nothing and moves by `index · stride`.
        /// @pre `index` is not negative and is below `extent`.
        template<typename Index>
            requires(StandardInteger<Index>)
        [[nodiscard]] static constexpr DimensionCut cut_dimension(const Index index, const std::size_t dimension,
                                                                  const std::size_t extent, const std::size_t stride)
        {
            DCHECK(std::cmp_greater_equal(index, 0) && std::cmp_less(index, extent))
                << "called `Grid::operator[]` with the index " << +index << " of dimension " << dimension
                << ", outside its extent " << extent;

            return DimensionCut{
                // Exact: the index was checked not to be negative.
                .offset = static_cast<std::size_t>(index) * stride,
                .kept = std::nullopt,
            };
        }

        /// What `kAll` makes of its dimension: it keeps it whole, and moves nothing.
        ///
        /// @param dimension The dimension.
        /// @param extent The extent of the dimension.
        /// @param stride The stride of the dimension.
        /// @return The cut that keeps the dimension as it is.
        [[nodiscard]] static constexpr DimensionCut cut_dimension(All /*all*/, std::size_t /*dimension*/,
                                                                  const std::size_t extent, const std::size_t stride)
        {
            return DimensionCut{
                .offset = 0,
                .kept =
                    KeptDimension{
                        .extent = extent,
                        .stride = stride,
                    },
            };
        }

        /// What a slice makes of its dimension: it keeps its indices, and moves the first element to the first of
        /// them.
        ///
        /// @param slice The slice.
        /// @param dimension The dimension.
        /// @param extent The extent of the dimension.
        /// @param stride The stride of the dimension.
        /// @return The cut that keeps `slice.count` indices and moves by `slice.first · stride`.
        /// @pre `slice.first + slice.count` is at most `extent`.
        [[nodiscard]] static constexpr DimensionCut cut_dimension(const Slice slice, const std::size_t dimension,
                                                                  const std::size_t extent, const std::size_t stride)
        {
            DCHECK(slice.count <= extent && slice.first <= extent - slice.count)
                << "called `Grid::operator[]` with the slice of " << slice.count << " indices from " << slice.first
                << " of dimension " << dimension << ", past its extent " << extent;

            return DimensionCut{
                .offset = slice.first * stride,
                .kept =
                    KeptDimension{
                        .extent = slice.count,
                        .stride = stride,
                    },
            };
        }

        /// The id of the element at the indices all 0; the default id for a default-made grid.
        IdOf<H> first_;
        /// The size of each dimension.
        Extents<kRank> extents_;
        /// The distance of ids between two elements whose index differs by one in each dimension.
        std::array<std::size_t, kRank> strides_{};
    };

    /// The walk of the indices and the handle of each element of a grid, in row-major order.
    ///
    /// It holds a copy of the grid, so it is a random-access, sized and borrowed view, and a few words.
    ///
    /// @tparam H The type of the handle.
    /// @tparam kRank The rank of the grid.
    template<typename H, std::size_t kRank>
        requires(Handle<H> && kRank >= 1)
    class GridEntries : public std::ranges::view_interface<GridEntries<H, kRank>>
    {
    public:
        /// The entries of an empty grid.
        constexpr GridEntries() = default;

        /// The entries of `grid`.
        ///
        /// @param grid The grid, held by value.
        constexpr explicit GridEntries(const Grid<H, kRank>& grid)
            : grid_(grid)
        {
        }

        /// The number of elements.
        ///
        /// @return The size of the grid.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return grid_.size();
        }

        /// The iterator at the first entry.
        ///
        /// @return The iterator at the indices all 0.
        [[nodiscard]] constexpr GridEntriesIterator<H, kRank> begin() const
        {
            return GridEntriesIterator<H, kRank>(grid_.first_, grid_.extents_, grid_.strides_,
                                                 std::array<std::size_t, kRank>{});
        }

        /// The iterator past the last entry.
        ///
        /// @return The iterator at the end tuple of the extents.
        [[nodiscard]] constexpr GridEntriesIterator<H, kRank> end() const
        {
            return GridEntriesIterator<H, kRank>(grid_.first_, grid_.extents_, grid_.strides_,
                                                 grid_.extents_.end_indices());
        }

    private:
        /// The grid walked.
        Grid<H, kRank> grid_;
    };

    template<typename H, std::size_t kRank>
        requires(Handle<H> && kRank >= 1)
    constexpr GridEntries<H, kRank> Grid<H, kRank>::entries() const
    {
        return GridEntries<H, kRank>(*this);
    }
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A grid is a borrowed range: each of its iterators holds the grid's first id, extents and strides.
    template<typename H, std::size_t kRank>
        requires(hylix::Handle<H> && kRank >= 1)
    inline constexpr bool enable_borrowed_range<hylix::Grid<H, kRank>> = true;

    /// The entries of a grid are a borrowed range: each of their iterators holds the grid's first id, extents and
    /// strides.
    template<typename H, std::size_t kRank>
        requires(hylix::Handle<H> && kRank >= 1)
    inline constexpr bool enable_borrowed_range<hylix::GridEntries<H, kRank>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::random_access_iterator<GridIterator<Variable, 2>>);
    static_assert(std::random_access_iterator<GridEntriesIterator<Variable, 2>>);
    static_assert(std::is_trivially_copyable_v<GridIterator<Variable, 3>> &&
                  std::is_trivially_copyable_v<GridEntriesIterator<Variable, 3>>);
    static_assert(std::ranges::random_access_range<Grid<Variable, 3>> && std::ranges::sized_range<Grid<Variable, 3>>);
    static_assert(std::ranges::borrowed_range<Grid<Variable, 3>> && std::ranges::view<Grid<Variable, 3>>);
    static_assert(std::ranges::random_access_range<GridEntries<Variable, 3>> &&
                  std::ranges::sized_range<GridEntries<Variable, 3>>);
    static_assert(std::ranges::borrowed_range<GridEntries<Variable, 3>> && std::ranges::view<GridEntries<Variable, 3>>);
    static_assert(std::is_trivially_copyable_v<Grid<Variable, 3>> &&
                  sizeof(Grid<Variable, 3>) == (1 + 2 * 3) * sizeof(std::size_t));
    static_assert(std::is_trivially_copyable_v<Grid<ConstraintId, 1>> &&
                  sizeof(Grid<ConstraintId, 1>) == 3 * sizeof(std::size_t));
} // namespace hylix

#endif // HYLIX_COLLECTION_GRID_H_9C5F537D_9483_4403_9858_821AADC06957
