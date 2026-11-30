// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Coefficients that carry their shape, for the weighted sum of an array: `dot(table, grid)` of a `std::mdspan` or of
/// ranges nested as deep as the array's rank, the readers that give the coefficient at a tuple of indices,
/// `MdspanCoefficient` and `NestedCoefficient`, the concept of nested coefficients, `NestedCoefficients`, and where a
/// shape differs from the array's, `ShapeMismatch`.
///
/// `dot(cost, flow)` of a flat range takes the coefficients in row-major order and checks only their count, so a table
/// written the other way round, three by two for an array of two by three, passes unseen. Coefficients given with
/// their shape are checked extent by extent: `dot(cost_table, flow)` where `cost_table` is a
/// `std::vector<std::vector<double>>` or a `std::mdspan`. The weighted sum reads the coefficient of each element at
/// its own indices, so an `std::mdspan` of any layout weighs each element by the number at its indices.
///
/// The file uses `grid.h` and `extents.h` of the collections, `weighted_sum.h`, `walk.h` and `linear_expression.h` of
/// the expressions, `number.h` and `attributes.h` of the foundation, and Abseil's checks and printing. The map
/// `hylix.h` lends it.

#ifndef HYLIX_COLLECTION_SHAPED_COEFFICIENTS_H_423D7041_C35C_4145_A26F_3D8F28818663
#define HYLIX_COLLECTION_SHAPED_COEFFICIENTS_H_423D7041_C35C_4145_A26F_3D8F28818663

#include <array>
#include <cstddef>
#include <iterator>
#include <mdspan>
#include <optional>
#include <ranges>
#include <string>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/grid.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/walk.h"
#include "hylix/expression/weighted_sum.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// Where coefficients that carry their shape differ from an array's: the first dimension, in the order a walk of
    /// the coefficients reaches it, whose extent differs, and both extents. Plain data.
    struct ShapeMismatch
    {
        /// The dimension, from 0.
        std::size_t dimension;
        /// The extent of the coefficients in it.
        std::size_t given;
        /// The extent of the array in it.
        std::size_t expected;
    };

    /// The text of a failed check of a shape: what `dot` was called with.
    ///
    /// @param mismatch Where the shapes differ.
    /// @return The message, naming the dimension and both extents.
    [[nodiscard]] HYLIX_COLD inline std::string shape_refusal(const ShapeMismatch& mismatch)
    {
        return absl::StrCat("called `dot` with coefficients of extent ", mismatch.given, " in dimension ",
                            mismatch.dimension, ", where the array's extent is ", mismatch.expected);
    }

    /// Whether `C` is ranges of numbers nested `kDepth` deep, as `NestedCoefficients` asks.
    ///
    /// @tparam C The type of the outermost range.
    /// @tparam kDepth The depth, at least 1.
    /// @return `true` where each level is a random-access and sized range and the innermost holds numbers.
    template<typename C, std::size_t kDepth>
        requires(kDepth >= 1)
    [[nodiscard]] consteval bool is_nested_coefficients()
    {
        using Range = std::remove_cvref_t<C>;
        if constexpr (!std::ranges::random_access_range<const Range> || !std::ranges::sized_range<const Range>)
        {
            return false;
        }
        else if constexpr (kDepth == 1)
        {
            return Scalar<std::remove_cvref_t<std::ranges::range_reference_t<const Range>>>;
        }
        else
        {
            return is_nested_coefficients<std::ranges::range_reference_t<const Range>, kDepth - 1>();
        }
    }

    /// Ranges of numbers nested `kDepth` deep: each level a random-access and sized range, the innermost of numbers.
    /// An array of arrays and a vector of vectors are nested two deep.
    ///
    /// @tparam C The type of the outermost range.
    /// @tparam kDepth The depth, at least 1.
    template<typename C, std::size_t kDepth>
    concept NestedCoefficients = kDepth >= 1 && is_nested_coefficients<C, kDepth>();

    /// The element of nested ranges at `indices`, from the dimension `kDimension` inward.
    ///
    /// @tparam kDimension The dimension `ranges` stands at, from 0.
    /// @tparam R The type of the ranges at that dimension.
    /// @tparam kRank The depth of the outermost ranges.
    /// @param ranges The ranges at that dimension.
    /// @param indices The index in each dimension.
    /// @return The number at the indices.
    /// @pre Each index from `kDimension` on lies below the size of its range.
    template<std::size_t kDimension, typename R, std::size_t kRank>
        requires(kDimension < kRank && NestedCoefficients<R, kRank - kDimension>)
    [[nodiscard]] constexpr decltype(auto) nested_element(const R& ranges,
                                                          const std::array<std::size_t, kRank>& indices)
    {
        const std::size_t index = indices[kDimension];
        DCHECK(index < std::ranges::size(ranges))
            << "called `nested_element` with the index " << index << " of dimension " << kDimension
            << ", past the size " << std::ranges::size(ranges);

        // Exact: below the size of the range, by the check above, which a difference of the range holds.
        decltype(auto) element =
            std::ranges::begin(ranges)[static_cast<std::ranges::range_difference_t<const R>>(index)];
        if constexpr (kDimension + 1 == kRank)
        {
            return element;
        }
        else
        {
            return nested_element<kDimension + 1>(element, indices);
        }
    }

    /// The first place, in the order of a walk, where nested ranges differ from `extents`: the size of the outermost
    /// range against the first extent, then each range within it against the next, and so on inward.
    ///
    /// @tparam kDimension The dimension `ranges` stands at, from 0.
    /// @tparam R The type of the ranges at that dimension.
    /// @tparam kRank The rank of the array.
    /// @param ranges The ranges at that dimension.
    /// @param extents The extents of the array.
    /// @return The mismatch; absent where the shapes agree.
    template<std::size_t kDimension, typename R, std::size_t kRank>
        requires(kDimension < kRank && NestedCoefficients<R, kRank - kDimension>)
    [[nodiscard]] constexpr std::optional<ShapeMismatch> nested_shape_mismatch(const R& ranges,
                                                                               const Extents<kRank>& extents)
    {
        const std::size_t size = std::ranges::size(ranges);
        if (size != extents.extent(kDimension))
        {
            return ShapeMismatch{
                .dimension = kDimension,
                .given = size,
                .expected = extents.extent(kDimension),
            };
        }
        if constexpr (kDimension + 1 < kRank)
        {
            for (const auto& inner : ranges)
            {
                if (std::optional<ShapeMismatch> mismatch = nested_shape_mismatch<kDimension + 1>(inner, extents))
                {
                    return mismatch;
                }
            }
        }
        return std::nullopt;
    }

    /// The first dimension where `table` differs from `extents`.
    ///
    /// @tparam M The type of the `std::mdspan`.
    /// @tparam kRank The rank of the array.
    /// @param table The table.
    /// @param extents The extents of the array.
    /// @return The mismatch; absent where the shapes agree.
    template<typename M, std::size_t kRank>
        requires(M::rank() == kRank)
    [[nodiscard]] constexpr std::optional<ShapeMismatch> mdspan_shape_mismatch(const M& table,
                                                                               const Extents<kRank>& extents)
    {
        for (std::size_t dimension = 0; dimension < kRank; ++dimension)
        {
            // Exact: an extent of an `std::mdspan` is not negative, and is a size of its storage.
            const auto given = static_cast<std::size_t>(table.extent(dimension));
            if (given != extents.extent(dimension))
            {
                return ShapeMismatch{
                    .dimension = dimension,
                    .given = given,
                    .expected = extents.extent(dimension),
                };
            }
        }
        return std::nullopt;
    }

    /// The coefficient at a tuple of indices of nested ranges the caller keeps, held as `std::views::all` holds them:
    /// a view of an lvalue, or a copy of a borrowed view, as a `std::span` of rows.
    ///
    /// @tparam C The type of the outermost range.
    /// @tparam kRank The depth of the ranges, the rank of the array.
    /// @invariant The ranges the view reaches outlive every use of the reader and keep the shape the reader was made
    ///     with.
    template<typename C, std::size_t kRank>
        requires(NestedCoefficients<C, kRank>)
    class NestedCoefficient
    {
    public:
        /// The reader of `ranges`.
        ///
        /// @param ranges The ranges, which must outlive the reader.
        constexpr explicit NestedCoefficient(const C& ranges HYLIX_LIFETIME_BOUND)
            : ranges_(std::views::all(ranges))
        {
        }

        /// The coefficient at `indices`.
        ///
        /// @param indices The index in each dimension.
        /// @return The number there.
        /// @pre Each index lies below the size of its range.
        [[nodiscard]] constexpr double operator()(const std::array<std::size_t, kRank>& indices) const
        {
            return to_double(nested_element<0>(ranges_, indices));
        }

    private:
        /// The caller's ranges: a view of them, or a copy of their borrowed view.
        std::views::all_t<const C&> ranges_;
    };

    /// The coefficient at a tuple of indices of a `std::mdspan`.
    ///
    /// @tparam M The type of the `std::mdspan`.
    /// @invariant What the table views outlives every use of the reader.
    template<typename M>
        requires(Scalar<std::remove_cvref_t<typename M::reference>>)
    class MdspanCoefficient
    {
    public:
        /// The reader of `table`.
        ///
        /// @param table The table, whose storage must outlive the reader.
        constexpr explicit MdspanCoefficient(M table)
            : table_(std::move(table))
        {
        }

        /// The coefficient at `indices`.
        ///
        /// @param indices The index in each dimension.
        /// @return The number there.
        /// @pre Each index lies below the extent of its dimension.
        [[nodiscard]] constexpr double operator()(const std::array<std::size_t, M::rank()>& indices) const
        {
            return to_double(table_[indices]);
        }

    private:
        /// The table.
        M table_;
    };

    /// The lazy sum of each handle of an array times the number at its indices in a `std::mdspan` of the array's
    /// shape: `dot(cost_table, flow)`.
    ///
    /// The table is read at each element's own indices, whatever its layout. The sum holds the table and the array by
    /// value; what the table views must outlive the sum. Both preconditions are checked at the making, the second
    /// `O(n)`.
    ///
    /// @tparam T The type of an element of the table.
    /// @tparam TableExtents The extents of the table.
    /// @tparam Layout The layout of the table.
    /// @tparam Accessor The accessor of the table.
    /// @tparam H The type of the handle: an expression.
    /// @tparam kRank The rank of the array and of the table.
    /// @param coefficients The table, one number per element of the array.
    /// @param grid The array.
    /// @return The weighted sum.
    /// @pre Each extent of the table equals the array's.
    /// @pre Every coefficient is finite.
    template<typename T, typename TableExtents, typename Layout, typename Accessor, typename H, std::size_t kRank>
        requires(LinearExpression<H> && TableExtents::rank() == kRank &&
                 Scalar<std::remove_cvref_t<typename std::mdspan<T, TableExtents, Layout, Accessor>::reference>>)
    [[nodiscard]] constexpr auto dot(const std::mdspan<T, TableExtents, Layout, Accessor> coefficients,
                                     const Grid<H, kRank> grid)
    {
        using Table = std::mdspan<T, TableExtents, Layout, Accessor>;
        DCHECK(!mdspan_shape_mismatch(coefficients, grid.extents()).has_value())
            << shape_refusal(mdspan_shape_mismatch(coefficients, grid.extents()).value_or(ShapeMismatch{}));

        return dot_of_views(grid.extents().indices() | std::views::transform(MdspanCoefficient<Table>(coefficients)),
                            grid);
    }

    /// The lazy sum of each handle of an array times the number at its indices in ranges the caller keeps, nested
    /// as deep as the array's rank: `dot(cost_table, flow)` of a vector of vectors or an array of arrays.
    ///
    /// The sum views the ranges, which must outlive it and keep their shape, and holds the array by value. Both
    /// preconditions are checked at the making, `O(n)`.
    ///
    /// @tparam C The type of the outermost range, an lvalue reference.
    /// @tparam H The type of the handle: an expression.
    /// @tparam kRank The rank of the array, at least 2; a flat range is weighed by the `dot` of two ranges.
    /// @param coefficients The ranges, one number per element of the array, which must outlive the sum.
    /// @param grid The array.
    /// @return The weighted sum.
    /// @pre The outermost range has as many elements as the array's first extent, and each range within it as many
    ///     as the next.
    /// @pre Every coefficient is finite.
    template<typename C, typename H, std::size_t kRank>
        requires(LinearExpression<H> && kRank >= 2 && BorrowedRange<C> && NestedCoefficients<C, kRank>)
    [[nodiscard]] constexpr auto dot(C&& coefficients HYLIX_LIFETIME_BOUND, const Grid<H, kRank> grid)
    {
        using Ranges = std::remove_cvref_t<C>;
        DCHECK(!nested_shape_mismatch<0>(coefficients, grid.extents()).has_value())
            << shape_refusal(nested_shape_mismatch<0>(coefficients, grid.extents()).value_or(ShapeMismatch{}));

        return dot_of_views(
            grid.extents().indices() | std::views::transform(NestedCoefficient<Ranges, kRank>(coefficients)), grid);
    }

    /// The lazy sum of each handle of an array times the number at its indices in a borrowed view of rows nested as
    /// deep as the array's rank: `dot(std::span(cost_rows), flow)`, a `std::span` of vectors.
    ///
    /// The sum copies the view, whose rows must outlive it and keep their shape, and holds the array by value. Both
    /// preconditions are checked at the making, `O(n)`.
    ///
    /// @tparam V The type of the view.
    /// @tparam H The type of the handle: an expression.
    /// @tparam kRank The rank of the array, at least 2.
    /// @param coefficients The view of the rows, one number per element of the array.
    /// @param grid The array.
    /// @return The weighted sum.
    /// @pre The view has as many elements as the array's first extent, and each range within it as many as the next.
    /// @pre Every coefficient is finite.
    template<typename V, typename H, std::size_t kRank>
        requires(LinearExpression<H> && kRank >= 2 && std::ranges::view<V> && std::ranges::borrowed_range<V> &&
                 NestedCoefficients<V, kRank>)
    [[nodiscard]] constexpr auto dot(const V coefficients, const Grid<H, kRank> grid)
    {
        DCHECK(!nested_shape_mismatch<0>(coefficients, grid.extents()).has_value())
            << shape_refusal(nested_shape_mismatch<0>(coefficients, grid.extents()).value_or(ShapeMismatch{}));

        return dot_of_views(grid.extents().indices() | std::views::transform(NestedCoefficient<V, kRank>(coefficients)),
                            grid);
    }
} // namespace hylix

#endif // HYLIX_COLLECTION_SHAPED_COEFFICIENTS_H_423D7041_C35C_4145_A26F_3D8F28818663
