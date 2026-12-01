// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The names a model's collections go by: `VariableArray`, `BinaryArray` and `ConstraintArray`, each a `Grid`, and
/// `VariableMap`, `BinaryMap` and `ConstraintMap`, each a `Keyed`.
///
/// An array and a map differ by their handle alone, so each name is an alias of the one class: a `BinaryArray<2>` is a
/// `Grid<BinaryVariable, 2>`, whose elements the logic helpers take, and a `ConstraintArray<2>` a
/// `Grid<ConstraintId, 2>`, which has no `sum`.
///
/// The file uses `grid.h` and `keyed.h` of the collections, `typed_index.h` of the foundation, and `variable.h` and
/// `literal.h` of the expressions. The model names its collections by it.

#ifndef HYLIX_COLLECTION_COLLECTIONS_H_78C9EFAA_1215_45AD_B78D_A88236D06396
#define HYLIX_COLLECTION_COLLECTIONS_H_78C9EFAA_1215_45AD_B78D_A88236D06396

#include <cstddef>

#include "hylix/collection/grid.h"
#include "hylix/collection/keyed.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// A dense array of variables of rank `kRank`: what `model.add_variables(extents)` gives.
    ///
    /// @tparam kRank The number of dimensions, at least 1.
    template<std::size_t kRank>
        requires(kRank >= 1)
    using VariableArray = Grid<Variable, kRank>;

    /// A dense array of binary variables of rank `kRank`: what `model.add_binaries(extents)` gives.
    ///
    /// @tparam kRank The number of dimensions, at least 1.
    template<std::size_t kRank>
        requires(kRank >= 1)
    using BinaryArray = Grid<BinaryVariable, kRank>;

    /// A dense array of constraints of rank `kRank`: what `model.add_constraints(extents, constraint_of)` gives.
    ///
    /// @tparam kRank The number of dimensions, at least 1.
    template<std::size_t kRank>
        requires(kRank >= 1)
    using ConstraintArray = Grid<ConstraintId, kRank>;

    /// A map from keys to variables: what `model.add_variables(keys)` gives.
    ///
    /// @tparam Key The type of the key.
    template<typename Key>
        requires(MapKey<Key>)
    using VariableMap = Keyed<Variable, Key>;

    /// A map from keys to binary variables: what `model.add_binaries(keys)` gives.
    ///
    /// @tparam Key The type of the key.
    template<typename Key>
        requires(MapKey<Key>)
    using BinaryMap = Keyed<BinaryVariable, Key>;

    /// A map from keys to constraints: what `model.add_constraints_by_key(keys, constraint_of)` gives.
    ///
    /// @tparam Key The type of the key.
    template<typename Key>
        requires(MapKey<Key>)
    using ConstraintMap = Keyed<ConstraintId, Key>;
} // namespace hylix

#endif // HYLIX_COLLECTION_COLLECTIONS_H_78C9EFAA_1215_45AD_B78D_A88236D06396
