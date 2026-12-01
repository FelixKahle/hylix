// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a collection lends per element: the concept `Handle`, the id a handle is made from, `IdOf`, and the function
/// that reads it, `id_of`.
///
/// A collection of variables or constraints stores no handle. It stores the first id of its block, and makes the
/// handle of each element from that element's id when the element is read: a `Variable` or a `BinaryVariable` from
/// a `VariableId`, a `ConstraintId` from itself. `Handle<H>` states what that asks of `H`.
///
/// The file uses `typed_index.h` of the library for the concept of an id. `grid.h`, `keyed.h` and every collection use
/// it.

#ifndef HYLIX_COLLECTION_HANDLE_H_01DAB217_F03D_4295_929A_B5DBAAEC7F70
#define HYLIX_COLLECTION_HANDLE_H_01DAB217_F03D_4295_929A_B5DBAAEC7F70

#include <concepts>
#include <type_traits>
#include <utility>

#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// The id of `id`, which is its own handle: a `ConstraintId`.
    ///
    /// @tparam I The type of the id.
    /// @param id The id.
    /// @return `id`.
    template<typename I>
        requires(Index<I>)
    [[nodiscard]] constexpr I id_of(const I id)
    {
        return id;
    }

    /// The id of `handle`, a handle made from an id that it gives back by `id()`: a `Variable`, a `BinaryVariable`.
    ///
    /// @tparam H The type of the handle.
    /// @param handle The handle.
    /// @return `handle.id()`.
    template<typename H>
        requires(!Index<H> &&
                 requires(const H& handle) {
                     { handle.id() } -> Index;
                 })
    [[nodiscard]] constexpr std::remove_cvref_t<decltype(std::declval<const H&>().id())> id_of(const H& handle)
    {
        return handle.id();
    }

    /// The type of the id a handle of type `H` is made from: `VariableId` for a `Variable` or a `BinaryVariable`,
    /// `ConstraintId` for a `ConstraintId`.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(requires(const H& handle) { id_of(handle); })
    using IdOf = decltype(id_of(std::declval<const H&>()));

    /// What a collection lends per element: a copyable type made from one id of one index space, explicitly, which
    /// gives that id back by `id_of`.
    ///
    /// `Variable` and `BinaryVariable` are handles of `VariableId`, and `ConstraintId` is its own. A collection holds
    /// ids and makes `H(id)` where an element is read, so a handle is the element's identity and nothing more:
    /// `id_of(H(id))` is `id`. A `Literal` is no handle: it is made from a binary variable, not from an id.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
    concept Handle = std::copyable<H> && requires(const H& handle) {
        { id_of(handle) } -> Index;
    } && std::constructible_from<H, IdOf<H>>;
} // namespace hylix

#endif // HYLIX_COLLECTION_HANDLE_H_01DAB217_F03D_4295_929A_B5DBAAEC7F70
