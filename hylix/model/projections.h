// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What the model's plural adds take as a projection: `IndicesProjection`, from the indices of an array to a
/// constraint; `ElementProjection`, from an element of a range to a constraint; `SpecProjection`, from a key to a
/// `VariableSpec`; and what a projection of constraints may give, `ConstraintOrBounds`: a constraint, or the bounds
/// of an empty row.
///
/// The model calls a projection once per element, in order, and adds what it gives: a row of HiGHS per constraint,
/// all in one call, or a column per spec. A projection of indices is called with as many `std::size_t` arguments as
/// the array has dimensions, `[&](std::size_t i, std::size_t j) { return … <= … ; }`.
///
/// The file uses `linear_constraint.h`, `bounds.h` and `variable_spec.h` of the library. The model uses it.

#ifndef HYLIX_MODEL_PROJECTIONS_H_82CD8DF0_A31F_413C_8C54_EA8CA98D9526
#define HYLIX_MODEL_PROJECTIONS_H_82CD8DF0_A31F_413C_8C54_EA8CA98D9526

#include <concepts>
#include <cstddef>
#include <functional>
#include <type_traits>
#include <utility>

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/model/variable_spec.h"

namespace hylix
{
    /// The type of the argument a projection of indices takes for the dimension `kDimension` of `kRank`: an index.
    ///
    /// @tparam kDimension The dimension.
    /// @tparam kRank The number of dimensions.
    template<std::size_t kDimension, std::size_t kRank>
        requires(kDimension < kRank)
    using IndexArgument = std::size_t;

    /// Whether a `P` is called with one index per dimension of `kDimensions`.
    ///
    /// @tparam P The type of the projection.
    /// @tparam kDimensions The dimensions, `0` to the rank less one.
    /// @return `true` where `std::invoke(projection, i, j, …)` is well-formed for one `std::size_t` per dimension.
    template<typename P, std::size_t... kDimensions>
        requires(std::is_object_v<P>)
    [[nodiscard]] consteval bool takes_indices(std::index_sequence<kDimensions...> /*dimensions*/)
    {
        return std::invocable<P&, IndexArgument<kDimensions, sizeof...(kDimensions)>...>;
    }

    /// Stands for the call of a projection of indices, in an unevaluated operand alone: its type is what the call
    /// gives.
    ///
    /// @tparam P The type of the projection.
    /// @tparam kDimensions The dimensions.
    /// @return Never: it is declared and not defined.
    template<typename P, std::size_t... kDimensions>
        requires(std::is_object_v<P> && takes_indices<P>(std::index_sequence<kDimensions...>{}))
    auto result_of_indices(std::index_sequence<kDimensions...> /*dimensions*/)
        -> std::invoke_result_t<P&, IndexArgument<kDimensions, sizeof...(kDimensions)>...>;

    /// What a projection of a plural add of constraints may give: a constraint, or a `Bounds`, the bounds of an empty
    /// row for the columns to come.
    ///
    /// @tparam R The type the projection gives, without its reference and its `const`.
    template<typename R>
    concept ConstraintOrBounds = Constraint<R> || std::same_as<R, Bounds>;

    /// A projection from the indices of an array of rank `kRank` to a constraint: called with one `std::size_t` per
    /// dimension, it gives a `LinearConstraint`, or a `Bounds`.
    ///
    /// @tparam P The type of the projection.
    /// @tparam kRank The number of dimensions.
    template<typename P, std::size_t kRank>
    concept IndicesProjection = std::is_object_v<P> && takes_indices<P>(std::make_index_sequence<kRank>{}) &&
        ConstraintOrBounds<std::remove_cvref_t<decltype(result_of_indices<P>(std::make_index_sequence<kRank>{}))>>;

    /// A projection from an element of a range, as the range gives it, to a constraint, or to a `Bounds`.
    ///
    /// @tparam P The type of the projection.
    /// @tparam Element The type the range gives its elements as, `std::ranges::range_reference_t` of it.
    template<typename P, typename Element>
    concept ElementProjection = std::is_object_v<P> && std::invocable<P&, Element> &&
        ConstraintOrBounds<std::remove_cvref_t<std::invoke_result_t<P&, Element>>>;

    /// A projection from a key to the `VariableSpec` of its variable.
    ///
    /// @tparam P The type of the projection.
    /// @tparam Key The type of the key.
    template<typename P, typename Key>
    concept SpecProjection = std::is_object_v<P> && std::invocable<P&, const Key&> &&
        std::same_as<std::remove_cvref_t<std::invoke_result_t<P&, const Key&>>, VariableSpec>;
} // namespace hylix

#endif // HYLIX_MODEL_PROJECTIONS_H_82CD8DF0_A31F_413C_8C54_EA8CA98D9526
