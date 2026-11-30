// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A switch HiGHS may also be left to choose: `OnOffChoose`, the value of `RunSettings::kPresolve`, `kParallel` and
/// `kCrossover`.
///
/// HiGHS knows the three by the words `off`, `choose` and `on`, and the table of them is written once, read by the
/// codec of the settings and by the printing. A choice prints as its word, through `AbslStringify`, `std::formatter`
/// and `operator<<`.
///
/// The file uses `setting_words.h`, `printing.h` and `attributes.h` of the library, and Abseil's printing. The run
/// settings use it.

#ifndef HYLIX_SOLVE_ON_OFF_CHOOSE_H_CAC59297_C030_4F46_87E6_5119BA67CFDF
#define HYLIX_SOLVE_ON_OFF_CHOOSE_H_CAC59297_C030_4F46_87E6_5119BA67CFDF

#include <array>
#include <concepts>
#include <format>
#include <ostream>
#include <span>
#include <string>
#include <type_traits>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/setting_words.h"

namespace hylix
{
    /// Off, on, or left to HiGHS. It prints as HiGHS's word.
    enum class OnOffChoose
    {
        /// Not done: `off`.
        kOff,
        /// Done where HiGHS judges it worth doing: `choose`.
        kChoose,
        /// Done: `on`.
        kOn,
    };

    /// The table of the words of `OnOffChoose`, as HiGHS's options take them.
    inline constexpr std::array<SettingWord<OnOffChoose>, 3> kOnOffChooseWords = {{
        {.value = OnOffChoose::kOff, .word = "off"},
        {.value = OnOffChoose::kChoose, .word = "choose"},
        {.value = OnOffChoose::kOn, .word = "on"},
    }};

    /// The table of the words of `OnOffChoose`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingWord<OnOffChoose>>
    setting_words(std::type_identity<OnOffChoose> /*of*/)
    {
        return kOnOffChooseWords;
    }

    /// Prints the choice as HiGHS's word: `off`, `choose`, `on`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param choice The choice to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const OnOffChoose choice)
    {
        stringify_word_enum(sink, choice);
    }

    /// Writes the text `AbslStringify` writes, `on`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param choice The choice to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const OnOffChoose choice)
    {
        return stream << absl::StrCat(choice);
    }
} // namespace hylix

/// `std::format` prints a choice as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::OnOffChoose>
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

    /// Writes HiGHS's word of the choice into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param choice The choice to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::OnOffChoose choice,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(choice), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(WordEnum<OnOffChoose>);
    static_assert(std::formattable<OnOffChoose, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_ON_OFF_CHOOSE_H_CAC59297_C030_4F46_87E6_5119BA67CFDF
