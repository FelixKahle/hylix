// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a product of ranges is made of: the concept of the views it combines, `ProductParts`; of the ranges
/// `product` takes, `ProductRanges`; and whether a product of views is a random-access range,
/// `kIsRandomAccessProduct`.
///
/// The file uses nothing of the library. `product.h` uses it.

#ifndef HYLIX_COLLECTION_PRODUCT_PARTS_H_D8FF2327_B538_482E_B798_F69E35486F1D
#define HYLIX_COLLECTION_PRODUCT_PARTS_H_D8FF2327_B538_482E_B798_F69E35486F1D

#include <iterator>
#include <ranges>

namespace hylix
{
    /// The views a product combines: one or more forward views, each walked while `const`.
    ///
    /// @tparam Views The types of the views.
    template<typename... Views>
    concept ProductParts =
        sizeof...(Views) >= 1 && ((std::ranges::view<Views> && std::ranges::forward_range<const Views>) && ...);

    /// Whether a product of the views `Views` is a random-access range: each part is a random-access range whose
    /// size is the distance from its start to its end.
    ///
    /// @tparam Views The types of the views.
    template<typename... Views>
        requires(ProductParts<Views...>)
    inline constexpr bool kIsRandomAccessProduct =
        ((std::ranges::random_access_range<const Views> &&
          std::sized_sentinel_for<std::ranges::sentinel_t<const Views>, std::ranges::iterator_t<const Views>>) &&
         ...);

    /// Ranges a product takes: one or more ranges, each viewable, whose views are forward and walked while `const`.
    ///
    /// @tparam Ranges The types of the ranges, as forwarding references deduce them.
    template<typename... Ranges>
    concept ProductRanges =
        ((std::ranges::viewable_range<Ranges>) && ...) && ProductParts<std::views::all_t<Ranges>...>;
} // namespace hylix

#endif // HYLIX_COLLECTION_PRODUCT_PARTS_H_D8FF2327_B538_482E_B798_F69E35486F1D
