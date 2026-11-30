// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a run tells about itself as it goes: a line of HiGHS's log, `LogLine`, its `LogLevel`, and the handler a
/// model hands each line to, `LogHandler`.
///
/// These are events, not access to a structure: a handler is called during a run, on a thread of the run, and is
/// handed a view and never the model, so that it cannot edit the model or re-enter the solver. A level prints as its
/// word through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing and `AnyInvocable`. The model
/// uses it.

#ifndef HYLIX_SOLVE_EVENTS_H_5D4FEC27_DC6A_4373_9070_50B427A55B73
#define HYLIX_SOLVE_EVENTS_H_5D4FEC27_DC6A_4373_9070_50B427A55B73

#include <concepts>
#include <format>
#include <ostream>
#include <string>
#include <string_view>

#include "absl/functional/any_invocable.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// The kind of a line of HiGHS's log. It prints as its word.
    enum class LogLevel
    {
        /// What a run does and finds: `info`.
        kInfo,
        /// More of it, logged where HiGHS is asked to say more: `detailed`.
        kDetailed,
        /// Still more: `verbose`.
        kVerbose,
        /// Something the caller may want to know of, which does not stop the run: `warning`. Its text starts
        /// `WARNING:`.
        kWarning,
        /// Something HiGHS refused or could not do: `error`. Its text starts `ERROR:`.
        kError,
    };

    /// A line of HiGHS's log: its level and its text. Plain data, viewing HiGHS's text for the length of the
    /// handler's call.
    struct LogLine
    {
        /// The kind of the line.
        LogLevel level;
        /// The text as HiGHS wrote it, its line end included where it wrote one; valid until the handler returns.
        std::string_view text;
    };

    /// The handler of a model's log: called with each line HiGHS logs while its log is on, during a run and during
    /// any other call that logs, on the thread HiGHS logs from: the thread that called the model, or a worker of the
    /// scheduler of a run. The model calls it from one thread at a time. It is kept by the model until replaced.
    using LogHandler = absl::AnyInvocable<void(const LogLine&)>;

    /// Prints the level as its word: `info`, `detailed`, `verbose`, `warning`, `error`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param level The level to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const LogLevel level)
    {
        switch (level)
        {
        case LogLevel::kInfo:
            sink.Append("info");
            return;
        case LogLevel::kDetailed:
            sink.Append("detailed");
            return;
        case LogLevel::kVerbose:
            sink.Append("verbose");
            return;
        case LogLevel::kWarning:
            sink.Append("warning");
            return;
        case LogLevel::kError:
            sink.Append("error");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `info`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param level The level to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const LogLevel level)
    {
        return stream << absl::StrCat(level);
    }
} // namespace hylix

/// `std::format` prints a level as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::LogLevel>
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

    /// Writes the word of the level into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param level The level to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::LogLevel level, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(level), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<LogLevel, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_EVENTS_H_5D4FEC27_DC6A_4373_9070_50B427A55B73
