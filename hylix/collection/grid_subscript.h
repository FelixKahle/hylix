// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What the subscript of a grid is made of: the concept of one of its arguments, `GridSubscript`; the number of
/// dimensions a subscript keeps, `kKeptDimensions`; and what each argument makes of its dimension, `DimensionCut`
/// with its `KeptDimension`.
///
/// A subscript takes one argument per dimension: an index, which fixes the dimension and moves the first id; `kAll`,
/// which keeps the dimension whole; or a `Slice`, which keeps part of it and moves the first id. Each argument is
/// made a `DimensionCut`, and the cuts are folded once into the handle or the grid the subscript gives.
///
/// The file uses `extents.h` of the collections for `All` and `Slice`, and `number.h` of the foundation. `grid.h`
/// uses it.

#ifndef HYLIX_COLLECTION_GRID_SUBSCRIPT_H_8AEB5B8C_6D66_48E3_8C8B_4A36EA48FC8A
#define HYLIX_COLLECTION_GRID_SUBSCRIPT_H_8AEB5B8C_6D66_48E3_8C8B_4A36EA48FC8A

#include <concepts>
#include <cstddef>
#include <optional>

#include "hylix/collection/extents.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// An argument of the subscript of a grid: an index of its dimension, `kAll` for every index of it, or a `Slice`
    /// of it.
    ///
    /// @tparam T The type of the argument.
    template<typename T>
    concept GridSubscript = StandardInteger<T> || std::same_as<T, All> || std::same_as<T, Slice>;

    /// The number of dimensions a subscript of the arguments `Arguments` keeps: those whose argument is `kAll` or a
    /// `Slice`, which is the rank of the grid it gives; 0 where every argument is an index and it gives a handle.
    ///
    /// @tparam Arguments The types of the arguments of the subscript.
    template<typename... Arguments>
        requires((GridSubscript<Arguments> && ...))
    inline constexpr std::size_t kKeptDimensions = (std::size_t{0} + ... + (StandardInteger<Arguments> ? 0U : 1U));

    /// A dimension a subscript keeps, as the dimension of the grid it gives.
    struct KeptDimension
    {
        /// The number of indices kept.
        std::size_t extent = 0;
        /// The distance of ids between two elements whose index in this dimension differs by one.
        std::size_t stride = 0;
    };

    /// What one argument of a subscript makes of its dimension.
    struct DimensionCut
    {
        /// The distance of ids the argument moves the first element by.
        std::size_t offset = 0;
        /// The dimension as the grid given keeps it; absent where the argument is an index, which keeps none.
        std::optional<KeptDimension> kept;
    };
} // namespace hylix

#endif // HYLIX_COLLECTION_GRID_SUBSCRIPT_H_8AEB5B8C_6D66_48E3_8C8B_4A36EA48FC8A
