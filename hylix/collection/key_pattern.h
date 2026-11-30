// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What `Keyed::select` matches keys with: the concept of a key in parts, `TupleLike`; of a pattern of one element,
/// `ElementPattern`; of the patterns that fit a key, `KeyPatternOf`; and the pattern itself,
/// `KeyPattern<Key, Patterns...>`.
///
/// A key that is tuple-like, a `std::tuple`, a `std::pair` or a `std::array`, is selected element by element: one
/// pattern per element, each a value the element must equal or `kAll`, which every element matches.
/// `open.select(depot, kAll)` is the pattern `KeyPattern<std::tuple<Depot, Customer>, Depot, All>`. An integer
/// pattern is compared with an integer element by value, whatever the signs of their types, so that a `std::size_t`
/// loop variable selects in `int` keys.
///
/// The file uses `extents.h` of the collections for `All`, and `number.h` of the foundation. `keyed.h` uses it.

#ifndef HYLIX_COLLECTION_KEY_PATTERN_H_00E2BC13_48F2_43E4_8525_33BA665F5787
#define HYLIX_COLLECTION_KEY_PATTERN_H_00E2BC13_48F2_43E4_8525_33BA665F5787

#include <concepts>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

#include "hylix/collection/extents.h"
#include "hylix/foundation/number.h"

namespace hylix
{
    /// A key of which `std::get<kElement>` reads the element `kElement` as its `std::tuple_element_t`.
    ///
    /// @tparam Key The type of the key, of which `std::tuple_size` is defined.
    /// @tparam kElement The place of the element.
    template<typename Key, std::size_t kElement>
    concept GetsElement = requires(const Key& key) {
        { std::get<kElement>(key) } -> std::convertible_to<const std::tuple_element_t<kElement, Key>&>;
    };

    /// Whether `std::get<k>` reads each element `k` of a key of type `Key`.
    ///
    /// @tparam Key The type of the key, of which `std::tuple_size` is defined.
    /// @tparam kElements The places of the elements, `0` to the size less one.
    /// @return `true` where every element is read so.
    template<typename Key, std::size_t... kElements>
        requires(sizeof...(kElements) == std::tuple_size_v<Key>)
    [[nodiscard]] consteval bool gets_each_element(std::index_sequence<kElements...> /*elements*/)
    {
        return (GetsElement<Key, kElements> && ...);
    }

    /// A key in parts: `std::tuple_size` gives the number of its elements, and `std::get<k>` reads each:
    /// a `std::tuple`, a `std::pair`, a `std::array`.
    ///
    /// @tparam Key The type of the key.
    template<typename Key>
    concept TupleLike = requires { std::tuple_size<Key>::value; } &&
        gets_each_element<Key>(std::make_index_sequence<std::tuple_size_v<Key>>{});

    /// A pattern of one element of a key, as the pattern is held: `All`, which every element matches; a standard
    /// integer against an element of a standard integer type, compared by value whatever their signs; or, against
    /// an element of any other type, a value `std::equality_comparable_with` it. A `bool`, a character and a number
    /// with a fraction are no pattern for an integer element.
    ///
    /// @tparam Pattern The type of the pattern.
    /// @tparam Element The type of the element of the key.
    template<typename Pattern, typename Element>
    concept ElementPattern = std::same_as<Pattern, All> || (StandardInteger<Element> && StandardInteger<Pattern>) ||
        (!StandardInteger<Element> && std::equality_comparable_with<Element, Pattern>);

    /// Whether each pattern fits the element of `Key` at its place.
    ///
    /// @tparam Key The type of the key.
    /// @tparam Patterns The types of the patterns, one per element.
    /// @tparam kElements The places of the elements, `0` to the number of patterns less one.
    /// @return `true` where every pattern is an `ElementPattern` of its element.
    template<typename Key, typename... Patterns, std::size_t... kElements>
        requires(TupleLike<Key> && sizeof...(Patterns) == sizeof...(kElements) &&
                 sizeof...(Patterns) == std::tuple_size_v<Key>)
    [[nodiscard]] consteval bool patterns_fit(std::index_sequence<kElements...> /*elements*/)
    {
        return (ElementPattern<Patterns, std::tuple_element_t<kElements, Key>> && ...);
    }

    /// Patterns that select keys of the type `Key`, as they are held: the key is tuple-like, there is one pattern per
    /// element, each can be copied, and each fits its element.
    ///
    /// @tparam Key The type of the key.
    /// @tparam Patterns The types of the patterns, as they are held.
    template<typename Key, typename... Patterns>
    concept KeyPatternOf = TupleLike<Key> && sizeof...(Patterns) == std::tuple_size_v<Key> &&
        (std::copyable<Patterns> && ...) && patterns_fit<Key, Patterns...>(std::index_sequence_for<Patterns...>{});

    /// Whether at least one of the patterns is `All`, so that they may select more than one key.
    ///
    /// @tparam Patterns The types of the patterns, as they are held, each copyable.
    template<typename... Patterns>
        requires((std::copyable<Patterns> && ...))
    inline constexpr bool kHasAllPattern = (std::same_as<Patterns, All> || ...);

    /// A pattern of a key in parts: one pattern per element, each a value the element must equal or `All`; a
    /// predicate of keys.
    ///
    /// It holds the patterns by value. Copyable, and as large as the values it holds.
    ///
    /// @tparam Key The type of the keys it matches.
    /// @tparam Patterns The types of the patterns, one per element of the key.
    template<typename Key, typename... Patterns>
        requires(KeyPatternOf<Key, Patterns...>)
    class KeyPattern
    {
    public:
        /// The pattern of the element patterns `patterns`, in the order of the elements.
        ///
        /// @param patterns The pattern of each element, each held by value.
        constexpr explicit KeyPattern(Patterns... patterns)
            : patterns_(std::move(patterns)...)
        {
        }

        /// Whether `key` matches the pattern: every element of it equals its pattern or its pattern is `All`.
        ///
        /// @param key The key.
        /// @return `true` where every element matches.
        [[nodiscard]] constexpr bool operator()(const Key& key) const
        {
            return matches_each(key, std::index_sequence_for<Patterns...>{});
        }

    private:
        /// Whether every element of `key` matches its pattern.
        ///
        /// @tparam kElements The places of the elements.
        /// @param key The key.
        /// @return `true` where every element matches.
        template<std::size_t... kElements>
            requires(sizeof...(kElements) == sizeof...(Patterns))
        [[nodiscard]] constexpr bool matches_each(const Key& key, std::index_sequence<kElements...> /*elements*/) const
        {
            return (matches_element(std::get<kElements>(key), std::get<kElements>(patterns_)) && ...);
        }

        /// Whether `element` matches `pattern`: always for `All`, by value for two integers, by `==` otherwise.
        ///
        /// @tparam Element The type of the element.
        /// @tparam Pattern The type of the pattern.
        /// @param element The element.
        /// @param pattern The pattern.
        /// @return `true` where the element matches.
        template<typename Element, typename Pattern>
            requires(ElementPattern<Pattern, Element>)
        [[nodiscard]] static constexpr bool matches_element(const Element& element, const Pattern& pattern)
        {
            if constexpr (std::same_as<Pattern, All>)
            {
                return true;
            }
            else if constexpr (StandardInteger<Element>)
            {
                return std::cmp_equal(element, pattern);
            }
            else
            {
                return element == pattern;
            }
        }

        /// The pattern of each element, in order.
        std::tuple<Patterns...> patterns_;
    };
} // namespace hylix

#endif // HYLIX_COLLECTION_KEY_PATTERN_H_00E2BC13_48F2_43E4_8525_33BA665F5787
