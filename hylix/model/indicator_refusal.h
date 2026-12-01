// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Why a model refuses an indicator: the end of an expression's values a row is written at, `ActivityEnd`, the case of
/// the refusal, `IndicatorFailure`, and the refusal itself, `IndicatorRefusal`.
///
/// `Model::add_indicator` writes the constraint it is handed as a row with a big-M per finite bound, the distance from
/// that bound to the least or the greatest value its expression takes within the bounds of its variables. A row is
/// refused where it cannot be written: its end is infinite, so there is no big-M; or its coefficient, or its bound,
/// would be at or beyond what the model takes, which HiGHS would refuse or take as infinite. Each condition is on the
/// bounds of the expression's variables, which the caller does not hold by construction, so each is refused in every
/// build, with the end, the case and a sentence that gives the offending values. Each prints through
/// `AbslStringify`, `std::formatter` and `operator<<`; the refusal hashes by its members.
///
/// The file uses `typed_index.h`, `printing.h` and `attributes.h` of the library, and Abseil's printing and hashing.
/// The model uses it; `hylix.h` names it.

#ifndef HYLIX_MODEL_INDICATOR_REFUSAL_H_AB0712C0_2120_494C_840C_83F137F29BA5
#define HYLIX_MODEL_INDICATOR_REFUSAL_H_AB0712C0_2120_494C_840C_83F137F29BA5

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <ostream>
#include <string>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// One of the two ends of the values an expression takes within the bounds of its variables. It prints as its
    /// word.
    enum class ActivityEnd : std::uint8_t
    {
        /// The least value: `least`.
        kLeast,
        /// The greatest value: `greatest`.
        kGreatest,
    };

    /// Prints the end as its word: `least`, `greatest`; a value that is no enumerator as its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param end The end to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const ActivityEnd end)
    {
        switch (end)
        {
        case ActivityEnd::kLeast:
            sink.Append("least");
            return;
        case ActivityEnd::kGreatest:
            sink.Append("greatest");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(end)));
    }

    /// Writes the text `AbslStringify` writes, `least`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param end The end to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const ActivityEnd end)
    {
        return stream << absl::StrCat(end);
    }

    /// Why a model refuses an indicator. It prints as its words.
    enum class IndicatorFailure : std::uint8_t
    {
        /// A row is needed at an end of the expression's values that is infinite: `infinite end`.
        kInfiniteEnd,
        /// A row would hold a coefficient, the big-M merged with what the expression holds of the literal's variable,
        /// at or beyond the model's large matrix value in size: `coefficient beyond limit`.
        kCoefficientBeyondLimit,
        /// A row would hold a bound, its end of the expression's values less its constant, at or beyond the model's
        /// infinite bound in size: `bound beyond limit`.
        kBoundBeyondLimit,
    };

    /// Prints the failure as its words: `infinite end`; a value that is no enumerator as its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param failure The failure to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const IndicatorFailure failure)
    {
        switch (failure)
        {
        case IndicatorFailure::kInfiniteEnd:
            sink.Append("infinite end");
            return;
        case IndicatorFailure::kCoefficientBeyondLimit:
            sink.Append("coefficient beyond limit");
            return;
        case IndicatorFailure::kBoundBeyondLimit:
            sink.Append("bound beyond limit");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(failure)));
    }

    /// Writes the text `AbslStringify` writes, `infinite end`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param failure The failure to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const IndicatorFailure failure)
    {
        return stream << absl::StrCat(failure);
    }

    /// Why a model refuses an indicator: the case, the end of the expression's values the row at fault is written
    /// at, the greatest for an upper bound of the constraint and the least for a lower one, and a sentence that gives
    /// the offending values. Plain data, made by one of its three makers; it prints as its sentence.
    struct IndicatorRefusal
    {
        /// The case.
        IndicatorFailure failure;
        /// The end of the expression's values the row at fault is written at.
        ActivityEnd end;
        /// What is wrong, with the variable or the number and its limit.
        std::string text;

        /// The refusal of a row needed at `end`, which `variable` leaves infinite: `the expression has no greatest
        /// value within the bounds of its variables: variable 3 makes it grow without end`.
        ///
        /// @param end The end that is infinite.
        /// @param variable The first variable, in the order the expression names them, whose bound makes it so.
        /// @return The refusal.
        [[nodiscard]] HYLIX_NOINLINE static IndicatorRefusal infinite_end(const ActivityEnd end,
                                                                          const VariableId variable)
        {
            IndicatorRefusal refusal{
                .failure = IndicatorFailure::kInfiniteEnd,
                .end = end,
                .text = {},
            };
            TextSink sink(refusal.text);
            absl::Format(&sink, "the expression has no %v value within the bounds of its variables: %v makes it %s",
                         end, variable, end == ActivityEnd::kGreatest ? "grow without end" : "fall without end");
            return refusal;
        }

        /// The refusal of a row at `end` whose coefficient of `variable` would be `coefficient`, not below `limit`,
        /// the model's large matrix value, in size.
        ///
        /// @param end The end the row is written at.
        /// @param variable The variable of the coefficient, the literal's.
        /// @param coefficient The coefficient.
        /// @param limit The large matrix value.
        /// @return The refusal.
        [[nodiscard]] HYLIX_NOINLINE static IndicatorRefusal coefficient_beyond_limit(const ActivityEnd end,
                                                                                      const VariableId variable,
                                                                                      const double coefficient,
                                                                                      const double limit)
        {
            IndicatorRefusal refusal{
                .failure = IndicatorFailure::kCoefficientBeyondLimit,
                .end = end,
                .text = {},
            };
            TextSink sink(refusal.text);
            absl::Format(&sink, "the row at the %v value of the expression needs the coefficient ", end);
            stringify_number(sink, coefficient);
            absl::Format(&sink, " for %v, not below the large matrix value ", variable);
            stringify_number(sink, limit);
            sink.Append(" of the model in size");
            return refusal;
        }

        /// The refusal of a row at `end` whose bound would be `bound`, not below `limit`, the model's infinite bound,
        /// in size.
        ///
        /// @param end The end the row is written at.
        /// @param bound The bound, its end less the constant of its expression.
        /// @param limit The infinite bound.
        /// @return The refusal.
        [[nodiscard]] HYLIX_NOINLINE static IndicatorRefusal bound_beyond_limit(const ActivityEnd end,
                                                                                const double bound, const double limit)
        {
            IndicatorRefusal refusal{
                .failure = IndicatorFailure::kBoundBeyondLimit,
                .end = end,
                .text = {},
            };
            TextSink sink(refusal.text);
            absl::Format(&sink, "the row at the %v value of the expression needs the bound ", end);
            stringify_number(sink, bound);
            sink.Append(", not below the infinite bound ");
            stringify_number(sink, limit);
            sink.Append(" of the model in size");
            return refusal;
        }

        /// Whether two refusals are of one case and end, with one sentence.
        friend bool operator==(const IndicatorRefusal&, const IndicatorRefusal&) = default;

        /// Hashes the members `operator==` compares.
        ///
        /// @tparam State The state of the hash.
        /// @param state The state of the hash.
        /// @param refusal The refusal to hash.
        /// @return The state with the refusal combined into it.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const IndicatorRefusal& refusal)
        {
            return State::combine(std::move(state), refusal.failure, refusal.end, refusal.text);
        }

        /// Prints the refusal as its sentence.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param refusal The refusal to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const IndicatorRefusal& refusal)
        {
            sink.Append(refusal.text);
        }

        /// Writes the sentence `AbslStringify` writes into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param refusal The refusal to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const IndicatorRefusal& refusal)
        {
            return stream << absl::StrCat(refusal);
        }
    };
} // namespace hylix

/// `std::format` prints an end as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::ActivityEnd>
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

    /// Writes the word of the end into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param end The end to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::ActivityEnd end, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(end), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a failure of an indicator as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::IndicatorFailure>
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

    /// Writes the words of the failure into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param failure The failure to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::IndicatorFailure failure,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(failure), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a refusal of an indicator as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::IndicatorRefusal>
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

    /// Writes the sentence of the refusal into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param refusal The refusal to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::IndicatorRefusal& refusal,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(refusal), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a refusal of an indicator as `absl::Hash` does.
template<>
struct std::hash<hylix::IndicatorRefusal>
{
    /// The hash of `refusal`.
    ///
    /// @param refusal The refusal to hash.
    /// @return The hash `absl::Hash` gives the refusal.
    [[nodiscard]] std::size_t operator()(const hylix::IndicatorRefusal& refusal) const
    {
        return absl::Hash<hylix::IndicatorRefusal>{}(refusal);
    }
};

namespace hylix
{
    static_assert(std::formattable<ActivityEnd, char> && std::formattable<IndicatorFailure, char> &&
                  std::formattable<IndicatorRefusal, char>);
} // namespace hylix

#endif // HYLIX_MODEL_INDICATOR_REFUSAL_H_AB0712C0_2120_494C_840C_83F137F29BA5
