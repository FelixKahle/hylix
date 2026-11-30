// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The version of the HiGHS this library was built with and holds.
///
/// It is the smallest thing of the library that has both of its halves: a
/// type a user's compiler reads here, and a function whose body, in
/// `highs_version.cc`, asks HiGHS. It uses `attributes.h`, and the map
/// `hylix.h` lends it.

#ifndef HYLIX_HIGHS_VERSION_H_876B7E60_EB83_4D16_80BD_B8C73975F9A3
#define HYLIX_HIGHS_VERSION_H_876B7E60_EB83_4D16_80BD_B8C73975F9A3

#include <compare>
#include <cstddef>

#include "hylix/foundation/attributes.h"

namespace hylix
{
    /// A version of HiGHS: three numbers, compared as a version is, the major
    /// number first.
    struct HighsVersion
    {
        /// The major number, which HiGHS raises where its interface breaks.
        std::size_t major;
        /// The minor number, which HiGHS raises with new behaviour.
        std::size_t minor;
        /// The patch number, which HiGHS raises with a fix.
        std::size_t patch;

        /// Whether two versions have the same three numbers.
        friend constexpr bool operator==(const HighsVersion&, const HighsVersion&) = default;

        /// The order of two versions: by the major number, then the minor,
        /// then the patch.
        friend constexpr std::strong_ordering operator<=>(const HighsVersion&, const HighsVersion&) = default;
    };

    /// The version of the HiGHS that is linked into this library.
    ///
    /// HiGHS is built with the library and stands behind it, so this is the
    /// one way a user learns which HiGHS solves their models.
    ///
    /// @return The version HiGHS reports of itself.
    [[nodiscard]] HYLIX_API HighsVersion linked_highs_version();
} // namespace hylix

#endif // HYLIX_HIGHS_VERSION_H_876B7E60_EB83_4D16_80BD_B8C73975F9A3
