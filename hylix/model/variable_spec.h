// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a variable is made with: its kind, `VariableType`, and the plain struct of what `Model::add_variable` takes,
/// `VariableSpec`.
///
/// A variable is continuous or integer. Binary is no third kind: it is an integer variable within `[0, 1]`, which
/// has a type of its own, `BinaryVariable`, and makers of its own on the model. A spec is plain data for designated
/// initialisers, `{.bounds = Bounds::between(0, 10), .type = VariableType::kInteger}`, whose every member has the
/// default HiGHS gives a variable untold. A spec holds no name: a name is the last argument of whatever adds, so that
/// no spec a projection makes can hold a view of text that dies with it.
///
/// The file uses `bounds.h`, `printing.h` and `attributes.h` of the library, and Abseil's printing. The model uses
/// it.

#ifndef HYLIX_MODEL_VARIABLE_SPEC_H_370D4D9B_DCF8_4F7D_B4C4_F9FB209E6B94
#define HYLIX_MODEL_VARIABLE_SPEC_H_370D4D9B_DCF8_4F7D_B4C4_F9FB209E6B94

#include <concepts>
#include <format>
#include <ostream>
#include <string>

#include "absl/strings/str_cat.h"

#include "hylix/constraint/bounds.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// The kind of the values a variable takes. It prints as its word: `continuous`, `integer`.
    enum class VariableType
    {
        /// Any number within its bounds.
        kContinuous,
        /// An integer within its bounds.
        kInteger,
    };

    /// Prints the kind as its word: `continuous`, `integer`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param type The kind to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const VariableType type)
    {
        switch (type)
        {
        case VariableType::kContinuous:
            sink.Append("continuous");
            return;
        case VariableType::kInteger:
            sink.Append("integer");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `integer`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param type The kind to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const VariableType type)
    {
        return stream << absl::StrCat(type);
    }

    /// What a variable is made with: its bounds, its kind and its coefficient in the objective.
    ///
    /// Plain data, made with designated initialisers. Each member has the value HiGHS gives a variable untold, so
    /// `{}` is a continuous, non-negative variable that costs nothing.
    struct VariableSpec
    {
        /// The interval the variable's value is held within; `[0, inf)` unless given. An empty one makes the model
        /// infeasible.
        Bounds bounds = Bounds::non_negative();
        /// The kind of the variable's values; continuous unless given.
        VariableType type = VariableType::kContinuous;
        /// The coefficient of the variable in the objective; 0 unless given.
        double objective = 0.0;
    };
} // namespace hylix

/// `std::format` prints a kind as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::VariableType>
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

    /// Writes `continuous` or `integer` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param type The kind to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::VariableType type, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(type), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<VariableType, char>);
} // namespace hylix

#endif // HYLIX_MODEL_VARIABLE_SPEC_H_370D4D9B_DCF8_4F7D_B4C4_F9FB209E6B94
