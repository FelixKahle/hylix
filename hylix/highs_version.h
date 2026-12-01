// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The version of the HiGHS this library was built with and holds.
///
/// It is the smallest thing of the library that has both of its halves: a
/// type a user's compiler reads here, and a function whose body, in
/// `highs_version.cc`, asks HiGHS. A version prints as `1.16.0` and hashes by
/// its three numbers. It uses `attributes.h` and `printing.h`, and Abseil's
/// printing and hashing, and the map `hylix.h` lends it.

#ifndef HYLIX_HIGHS_VERSION_H_876B7E60_EB83_4D16_80BD_B8C73975F9A3
#define HYLIX_HIGHS_VERSION_H_876B7E60_EB83_4D16_80BD_B8C73975F9A3

#include <compare>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <ostream>
#include <string>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/base/attributes.h"
#include "hylix/base/printing.h"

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

        /// Prints the version as its three numbers joined by dots, `1.16.0`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param version The version to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const HighsVersion& version)
        {
            absl::Format(&sink, "%d.%d.%d", version.major, version.minor, version.patch);
        }

        /// Writes the text `AbslStringify` writes, `1.16.0`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param version The version to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const HighsVersion& version)
        {
            return stream << absl::StrCat(version);
        }

        /// Hashes the version by its three numbers, as `==` compares them.
        ///
        /// @tparam State The state the numbers are combined into.
        /// @param state The state the numbers are combined into.
        /// @param version The version to hash.
        /// @return The state that has taken the numbers in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const HighsVersion& version)
        {
            return State::combine(std::move(state), version.major, version.minor, version.patch);
        }
    };

    /// The version of the HiGHS that is linked into this library.
    ///
    /// HiGHS is built with the library and stands behind it, so this is the
    /// one way a user learns which HiGHS solves their models.
    ///
    /// @return The version HiGHS reports of itself.
    [[nodiscard]] HYLIX_API HighsVersion linked_highs_version();
} // namespace hylix

/// `std::format` prints a version as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::HighsVersion>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes `1.16.0` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param version The version to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::HighsVersion& version,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(version), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a version as `AbslHashValue` does.
template<>
struct std::hash<hylix::HighsVersion>
{
    /// The hash of `version`.
    ///
    /// @param version The version to hash.
    /// @return The hash `absl::Hash` gives the version.
    [[nodiscard]] std::size_t operator()(const hylix::HighsVersion& version) const
    {
        return absl::Hash<hylix::HighsVersion>{}(version);
    }
};

namespace hylix
{
    static_assert(std::formattable<HighsVersion, char>);
} // namespace hylix

#endif // HYLIX_HIGHS_VERSION_H_876B7E60_EB83_4D16_80BD_B8C73975F9A3
