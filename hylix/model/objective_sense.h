// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Whether the objective of a model is minimised or maximised: `ObjectiveSense`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing. The model uses it.

#ifndef HYLIX_MODEL_OBJECTIVE_SENSE_H_3F796D3E_CD98_4A92_AD77_DCA3C647180E
#define HYLIX_MODEL_OBJECTIVE_SENSE_H_3F796D3E_CD98_4A92_AD77_DCA3C647180E

#include <concepts>
#include <format>
#include <ostream>
#include <string>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// Whether the objective is minimised or maximised. A model minimises unless told otherwise, as HiGHS does. It
    /// prints as its word: `minimize`, `maximize`.
    enum class ObjectiveSense
    {
        /// The least value of the objective is sought.
        kMinimize,
        /// The greatest value of the objective is sought.
        kMaximize,
    };

    /// Prints the sense as its word: `minimize`, `maximize`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param sense The sense to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const ObjectiveSense sense)
    {
        switch (sense)
        {
        case ObjectiveSense::kMinimize:
            sink.Append("minimize");
            return;
        case ObjectiveSense::kMaximize:
            sink.Append("maximize");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `minimize`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param sense The sense to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const ObjectiveSense sense)
    {
        return stream << absl::StrCat(sense);
    }
} // namespace hylix

/// `std::format` prints a sense as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::ObjectiveSense>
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

    /// Writes `minimize` or `maximize` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param sense The sense to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::ObjectiveSense sense,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(sense), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<ObjectiveSense, char>);
} // namespace hylix

#endif // HYLIX_MODEL_OBJECTIVE_SENSE_H_3F796D3E_CD98_4A92_AD77_DCA3C647180E
