// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A variable as a leaf of an expression: `Variable`.
///
/// `VariableId` is a variable's identity, which compares, orders and hashes; `Variable` is the variable as it
/// stands in an expression, `x` in `x + 2 * y`. The two are separate types because `x == y` between two variables is
/// a constraint, not a `bool`: `Variable` has no `==` that answers one, and asks whether two variables are one by
/// `x.id() == y.id()`.
///
/// The file uses `typed_index.h`, `printing.h`, `attributes.h`, `term_sink.h` and `linear_expression.h` of the library,
/// and Abseil's printing. Every header that builds expressions uses it.

#ifndef HYLIX_EXPRESSION_VARIABLE_H_88FD43F4_61EC_4DE5_8EB9_B27BB3394D10
#define HYLIX_EXPRESSION_VARIABLE_H_88FD43F4_61EC_4DE5_8EB9_B27BB3394D10

#include <concepts>
#include <cstddef>
#include <format>
#include <ostream>
#include <string>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term_sink.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// A variable of a model, as a leaf of an expression: it appends one term, its variable with the coefficient it
    /// is scaled by.
    ///
    /// A model gives one where it adds a variable. It is made from an id only when asked to, and a default-made one
    /// holds the id that names no variable, so that it can be a member of a class before its variable exists. It has
    /// no `==` that answers `bool`, and does not hash: compare the ids. It prints as its id, `variable 3`.
    /// Trivially copyable, one word.
    class Variable
    {
    public:
        /// The variable that names nothing: it holds the default-made id.
        constexpr Variable() = default;

        /// The variable of id `id`.
        ///
        /// @param id The id of the variable.
        constexpr explicit Variable(const VariableId id)
            : id_(id)
        {
        }

        /// The id of the variable.
        ///
        /// @return The id it was made from; the id that names nothing for a default-made variable.
        [[nodiscard]] constexpr VariableId id() const
        {
            return id_;
        }

        /// Appends `scale` times the variable to `sink`: the one term of the variable and the coefficient `scale`.
        ///
        /// @tparam Sink The sink the term is appended to.
        /// @param sink The sink the term is appended to.
        /// @param scale The coefficient of the term.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            sink.add_term(id_, scale);
        }

        /// Prints the variable as its id: `variable 3`, or `no variable`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param variable The variable to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Variable variable)
        {
            absl::Format(&sink, "%v", variable.id_);
        }

        /// Writes the text `AbslStringify` writes, `variable 3` or `no variable`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param variable The variable to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Variable variable)
        {
            return stream << absl::StrCat(variable);
        }

    private:
        /// The id of the variable; the id that names nothing for a default-made variable.
        VariableId id_;
    };

    static_assert(LinearExpression<Variable>);
    static_assert(std::is_trivially_copyable_v<Variable> && sizeof(Variable) == sizeof(std::size_t));
} // namespace hylix

/// `std::format` prints a variable as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Variable>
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

    /// Writes `variable 3`, or `no variable`, into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param variable The variable to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Variable variable, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(variable), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<Variable, char>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_VARIABLE_H_88FD43F4_61EC_4DE5_8EB9_B27BB3394D10
