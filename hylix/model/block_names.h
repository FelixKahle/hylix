// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The names the model gives the elements of a named block: `x[3,14]` for an element of an array, `open[north]` and
/// `ship[2,berlin]` for one of a map; and what a key must be to be named, `NameableKey`.
///
/// A block's name is optional and absent unless given. Where it is given it is the base of each element's name: the
/// element at the indices `i, j` of an array is named `base[i,j]`, and the element of the key `k` of a map
/// `base[k]`, `k` written by its `AbslStringify`, then by its `std::formatter`, and only then as `absl::StrCat`
/// writes a type with neither (an enum as its number); a key in parts with no hook of its own is named by its parts,
/// each written in the same order, joined by commas.
/// Each function writes into a string the caller keeps, so that a block of names reuses one buffer.
///
/// The file uses `key_pattern.h` of the collections and `attributes.h`, Abseil's printing and `std::format`. The model
/// uses it.

#ifndef HYLIX_MODEL_BLOCK_NAMES_H_6AE7D1C3_38E9_46AD_B5BD_E0A85869E8C1
#define HYLIX_MODEL_BLOCK_NAMES_H_6AE7D1C3_38E9_46AD_B5BD_E0A85869E8C1

#include <array>
#include <cstddef>
#include <format>
#include <iterator>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "absl/strings/has_absl_stringify.h"
#include "absl/strings/str_cat.h"

#include "hylix/collection/key_pattern.h"
#include "hylix/foundation/attributes.h"

namespace hylix
{
    /// A value `absl::StrCat` prints: a number, a string, or a type with `AbslStringify`.
    ///
    /// @tparam T The type of the value.
    template<typename T>
    concept Printable = requires(const T& value) { absl::StrCat(value); };

    /// A value whose type has a hook of its own that `absl::StrCat` prints it by: `AbslStringify`.
    ///
    /// @tparam T The type of the value.
    template<typename T>
    concept HasStringifyHook = absl::HasAbslStringify<T>::value;

    /// A value a name can hold: one whose type has an `AbslStringify`, one `std::format` writes, or one
    /// `absl::StrCat` prints, as a number, a string, or an enum as its number.
    ///
    /// @tparam T The type of the value.
    template<typename T>
    concept NameText = HasStringifyHook<T> || std::formattable<T, char> || Printable<T>;

    /// Appends `value` to `name`, by what the user wrote for its type, in this order: its `AbslStringify`; its
    /// `std::formatter`; and only then what `absl::StrCat` writes of a type with neither, a number, a string, or an
    /// enum as its number.
    ///
    /// @tparam T The type of the value.
    /// @param name The string appended to.
    /// @param value The value.
    template<typename T>
        requires(NameText<T>)
    HYLIX_NOINLINE void append_name_text(std::string& name, const T& value)
    {
        if constexpr (HasStringifyHook<T> || !std::formattable<T, char>)
        {
            absl::StrAppend(&name, value);
        }
        else
        {
            std::format_to(std::back_inserter(name), "{}", value);
        }
    }

    /// Whether each element of a key in parts can be written into a name.
    ///
    /// @tparam Key The type of the key, tuple-like.
    /// @tparam kElements The places of the elements, `0` to the size less one.
    /// @return `true` where every element prints.
    template<typename Key, std::size_t... kElements>
        requires(TupleLike<Key> && sizeof...(kElements) == std::tuple_size_v<Key>)
    [[nodiscard]] consteval bool prints_each_element(std::index_sequence<kElements...> /*elements*/)
    {
        return (NameText<std::tuple_element_t<kElements, Key>> && ...);
    }

    /// A key a named map can name its elements by, written by what the user wrote for its type, in this order: its
    /// `AbslStringify`; then, for a key in parts, each part in the same order, joined by commas; then its
    /// `std::formatter`; and only then what `absl::StrCat` writes of a type with neither, a number, a string, or an
    /// enum as its number. A key in parts is named by its parts before `std::format` is asked, which writes a tuple
    /// whole, in parentheses.
    ///
    /// @tparam Key The type of the key.
    template<typename Key>
    concept NameableKey = HasStringifyHook<Key> ||
        (TupleLike<Key> && prints_each_element<Key>(std::make_index_sequence<std::tuple_size_v<Key>>{})) ||
        NameText<Key>;

    /// Makes `name` the name of the element at `indices` of an array named `base`: `base[3,14]`.
    ///
    /// @tparam kRank The number of indices.
    /// @param name The string written; what it held is replaced, and its capacity kept.
    /// @param base The name of the array.
    /// @param indices The indices of the element.
    template<std::size_t kRank>
        requires(kRank >= 1)
    HYLIX_NOINLINE void write_element_name(std::string& name, const std::string_view base,
                                           const std::array<std::size_t, kRank>& indices)
    {
        name.clear();
        absl::StrAppend(&name, base, "[", indices[0]);
        for (std::size_t dimension = 1; dimension < kRank; ++dimension)
        {
            absl::StrAppend(&name, ",", indices[dimension]);
        }
        name.push_back(']');
    }

    /// Appends the parts of `key` to `name`, joined by commas.
    ///
    /// @tparam Key The type of the key.
    /// @tparam kElements The places of the elements.
    /// @param name The string appended to.
    /// @param key The key.
    template<typename Key, std::size_t... kElements>
        requires(TupleLike<Key> && sizeof...(kElements) == std::tuple_size_v<Key>)
    HYLIX_NOINLINE void append_key_parts(std::string& name, const Key& key,
                                         std::index_sequence<kElements...> /*elements*/)
    {
        ((name.append(kElements == 0 ? "" : ","), append_name_text(name, std::get<kElements>(key))), ...);
    }

    /// Makes `name` the name of the element of `key` of a map named `base`: `base[k]`, the key written in the order
    /// `NameableKey` gives, its parts joined by commas, `base[2,berlin]`, where it is in parts with no hook of its
    /// own.
    ///
    /// @tparam Key The type of the key.
    /// @param name The string written; what it held is replaced, and its capacity kept.
    /// @param base The name of the map.
    /// @param key The key of the element.
    template<typename Key>
        requires(NameableKey<Key>)
    HYLIX_NOINLINE void write_key_name(std::string& name, const std::string_view base, const Key& key)
    {
        name.clear();
        absl::StrAppend(&name, base, "[");
        if constexpr (HasStringifyHook<Key>)
        {
            absl::StrAppend(&name, key);
        }
        else if constexpr (TupleLike<Key>)
        {
            // Nested, so that the size of a key that is no tuple is never asked.
            if constexpr (prints_each_element<Key>(std::make_index_sequence<std::tuple_size_v<Key>>{}))
            {
                append_key_parts(name, key, std::make_index_sequence<std::tuple_size_v<Key>>{});
            }
            else
            {
                append_name_text(name, key);
            }
        }
        else
        {
            append_name_text(name, key);
        }
        name.push_back(']');
    }
} // namespace hylix

#endif // HYLIX_MODEL_BLOCK_NAMES_H_6AE7D1C3_38E9_46AD_B5BD_E0A85869E8C1
