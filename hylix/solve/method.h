// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The method that solves a continuous model: `Method`, the value of `RunSettings::kMethod`, HiGHS's option `solver`.
///
/// HiGHS knows each method by a word, and `Method` is that choice typed: its table of words is written once, read by
/// the setting's codec and by its printing. A method prints as HiGHS's word, `simplex` or `ipm`, through
/// `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `setting_words.h`, `printing.h` and `attributes.h` of the library, and Abseil's printing. The run
/// settings use it.

#ifndef HYLIX_SOLVE_METHOD_H_38FB68C1_17C5_4DD1_93C8_0B03AEA235B1
#define HYLIX_SOLVE_METHOD_H_38FB68C1_17C5_4DD1_93C8_0B03AEA235B1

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
    /// The method that solves a continuous model, or the relaxations of a mixed-integer one where HiGHS asks this
    /// option. A mixed-integer model is solved by HiGHS's tree search whatever is chosen. It prints as HiGHS's word.
    ///
    /// HiGHS also knows `hipo`, its own barrier method, which the build of the library leaves out because it needs a
    /// library CMake does not fetch, and `qpasm`, which solves a quadratic objective, which the library leaves out.
    enum class Method
    {
        /// HiGHS chooses, by the model: `choose`, HiGHS's default.
        kChoose,
        /// The simplex method: `simplex`.
        kSimplex,
        /// HiGHS's interior point method, the barrier method: `ipm`. In this build it is IPX.
        kBarrier,
        /// The interior point method IPX by name: `ipx`.
        kBarrierIpx,
        /// The first-order method PDLP, in its cuPDLP-C form: `pdlp`. It never asks whether to stop, so no
        /// condition of a solve ends it; a time limit does.
        kFirstOrder,
        /// HiGHS's own first-order method HiPDLP: `hipdlp`. It never asks whether to stop either, so no condition of a
        /// solve ends it; a time limit does.
        kFirstOrderHiPdlp,
    };

    /// The table of the words of `Method`, each as HiGHS's option `solver` takes it.
    inline constexpr std::array<SettingWord<Method>, 6> kMethodWords = {{
        {.value = Method::kChoose, .word = "choose"},
        {.value = Method::kSimplex, .word = "simplex"},
        {.value = Method::kBarrier, .word = "ipm"},
        {.value = Method::kBarrierIpx, .word = "ipx"},
        {.value = Method::kFirstOrder, .word = "pdlp"},
        {.value = Method::kFirstOrderHiPdlp, .word = "hipdlp"},
    }};

    /// The table of the words of `Method`, for the codec and the printing, found by argument-dependent lookup.
    ///
    /// @return A view of the table, of static storage.
    [[nodiscard]] constexpr std::span<const SettingWord<Method>> setting_words(std::type_identity<Method> /*of*/)
    {
        return kMethodWords;
    }

    /// Prints the method as HiGHS's word: `choose`, `simplex`, `ipm`, `ipx`, `pdlp`, `hipdlp`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param method The method to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const Method method)
    {
        stringify_word_enum(sink, method);
    }

    /// Writes the text `AbslStringify` writes, `simplex`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param method The method to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Method method)
    {
        return stream << absl::StrCat(method);
    }
} // namespace hylix

/// `std::format` prints a method as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Method>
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

    /// Writes HiGHS's word of the method into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param method The method to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Method method, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(method), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(WordEnum<Method>);
    static_assert(std::formattable<Method, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_METHOD_H_38FB68C1_17C5_4DD1_93C8_0B03AEA235B1
