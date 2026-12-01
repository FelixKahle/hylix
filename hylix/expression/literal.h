// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A variable that is binary, `BinaryVariable`; a binary variable or its negation, `Literal`; and the concept of
/// what is one, `LiteralLike`.
///
/// A binary variable is integer within `[0, 1]`. The type says so, so that what is meant for binaries alone, the
/// negation `!x` and the logic helpers, refuses a continuous variable at compile time. A literal is a binary
/// variable or its negation: as an expression a plain literal is its variable and a negated one is
/// `1 - variable`.
///
/// The file uses `variable.h`, `typed_index.h`, `printing.h`, `attributes.h`, `term_sink.h` and `linear_expression.h`
/// of the library, and Abseil's printing. The logic helpers and the model's binaries use it.

#ifndef HYLIX_EXPRESSION_LITERAL_H_E9D498CF_9675_4BD7_AD01_BB5CB1191129
#define HYLIX_EXPRESSION_LITERAL_H_E9D498CF_9675_4BD7_AD01_BB5CB1191129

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
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    class Literal;

    /// A variable of a model that is integer within `[0, 1]`, as a leaf of an expression.
    ///
    /// It is a `Variable` and a `Literal`, and converts to either without being asked; neither converts back. It
    /// alone of the variables has a negation, `!x`, the literal `1 - x`. The model's `add_binary` and `as_binary` make
    /// one with the fact established; the constructor from an id is its caller's statement that the variable is
    /// binary. A default-made one holds the id that names no variable. It has no `==` that answers `bool`, and does
    /// not hash. It prints as its id, `variable 3`. Trivially copyable, one word.
    class BinaryVariable
    {
    public:
        /// The binary variable that names nothing: it holds the default-made id.
        constexpr BinaryVariable() = default;

        /// The binary variable of id `id`.
        ///
        /// @param id The id of a variable that is integer within `[0, 1]`.
        constexpr explicit BinaryVariable(const VariableId id)
            : id_(id)
        {
        }

        /// The id of the variable.
        ///
        /// @return The id it was made from; the id that names nothing for a default-made one.
        [[nodiscard]] constexpr VariableId id() const
        {
            return id_;
        }

        /// The variable, as a variable of any kind.
        ///
        /// @return The variable of the same id.
        // Implicit: a binary variable is a variable, wherever one is asked for.
        constexpr operator Variable() const // NOLINT(google-explicit-constructor)
        {
            return Variable(id_);
        }

        /// The variable, as the plain literal of itself.
        ///
        /// @return The literal of the same id that is not negated.
        // Implicit: a binary variable is a literal, wherever one is asked for.
        constexpr operator Literal() const; // NOLINT(google-explicit-constructor)

        /// The negation of the variable: the literal `1 - x`.
        ///
        /// @return The negated literal of the same id.
        [[nodiscard]] constexpr Literal operator!() const;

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
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const BinaryVariable variable)
        {
            absl::Format(&sink, "%v", variable.id_);
        }

        /// Writes the text `AbslStringify` writes, `variable 3` or `no variable`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param variable The variable to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const BinaryVariable variable)
        {
            return stream << absl::StrCat(variable);
        }

    private:
        /// The id of the variable; the id that names nothing for a default-made one.
        VariableId id_;
    };

    /// A binary variable or its negation, as a leaf of an expression: a plain literal appends its variable, and a
    /// negated one appends `1 - variable`.
    ///
    /// A binary variable converts to its plain literal, `!x` gives its negation, and `!` of a literal flips it. A
    /// default-made one is the plain literal of the id that names no variable. It has no `==` that answers `bool`,
    /// and does not hash. It prints as `variable 3`, or `not variable 3`. Trivially copyable.
    class Literal
    {
    public:
        /// The plain literal that names nothing: it holds the default-made id.
        constexpr Literal() = default;

        /// The id of the variable.
        ///
        /// @return The id of the binary variable the literal was made from.
        [[nodiscard]] constexpr VariableId variable() const
        {
            return variable_;
        }

        /// Whether the literal is the negation of its variable.
        ///
        /// @return `true` where it stands for `1 - variable`, `false` where it stands for the variable.
        [[nodiscard]] constexpr bool is_negated() const
        {
            return negated_;
        }

        /// The negation of the literal.
        ///
        /// @return The literal of the same variable that is negated where this one is not, and not where it is.
        [[nodiscard]] constexpr Literal operator!() const
        {
            return Literal(variable_, !negated_);
        }

        /// Appends `scale` times the literal to `sink`: the term of its variable with the coefficient `scale` where
        /// it is plain; the constant `scale` and the term with the coefficient `-scale` where it is negated.
        ///
        /// @tparam Sink The sink the literal is appended to.
        /// @param sink The sink the literal is appended to.
        /// @param scale The factor the literal is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            if (!negated_)
            {
                sink.add_term(variable_, scale);
                return;
            }

            sink.add_constant(scale);
            sink.add_term(variable_, -scale);
        }

        /// Prints the literal as `variable 3`, or `not variable 3` where it is negated; a literal of the id that names
        /// no variable prints `no variable`, negated or not.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param literal The literal to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Literal literal)
        {
            const bool names_a_variable = literal.variable_ != VariableId{};
            absl::Format(&sink, "%s%v", literal.negated_ && names_a_variable ? "not " : "", literal.variable_);
        }

        /// Writes the text `AbslStringify` writes, `variable 3` or `not variable 3`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param literal The literal to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Literal literal)
        {
            return stream << absl::StrCat(literal);
        }

    private:
        friend class BinaryVariable;

        /// The literal of `variable`, negated where `negated` is.
        ///
        /// @param variable The id of a binary variable.
        /// @param negated Whether the literal is the negation of the variable.
        constexpr Literal(const VariableId variable, const bool negated)
            : variable_(variable)
            , negated_(negated)
        {
        }

        /// The id of the binary variable; the id that names nothing for a default-made literal.
        VariableId variable_;
        /// Whether the literal stands for `1 - variable`.
        bool negated_ = false;
    };

    constexpr BinaryVariable::operator Literal() const
    {
        return Literal(id_, false);
    }

    constexpr Literal BinaryVariable::operator!() const
    {
        return Literal(id_, true);
    }

    /// What converts to a `Literal`: a binary variable or a literal. It bounds the logic helpers, so that a
    /// continuous variable is refused where a binary one is meant.
    ///
    /// @tparam T The type of the argument.
    template<typename T>
    concept LiteralLike = std::convertible_to<T, Literal>;

    static_assert(LinearExpression<BinaryVariable> && LinearExpression<Literal>);
    static_assert(LiteralLike<BinaryVariable> && LiteralLike<Literal> && !LiteralLike<Variable>);
    static_assert(std::is_trivially_copyable_v<BinaryVariable> && sizeof(BinaryVariable) == sizeof(std::size_t));
    static_assert(std::is_trivially_copyable_v<Literal> && sizeof(Literal) == 2 * sizeof(std::size_t));
} // namespace hylix

/// `std::format` prints a binary variable as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::BinaryVariable>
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
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::BinaryVariable variable,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(variable), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a literal as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Literal>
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

    /// Writes `variable 3`, or `not variable 3`, into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param literal The literal to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Literal literal, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(literal), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<BinaryVariable, char> && std::formattable<Literal, char>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_LITERAL_H_E9D498CF_9675_4BD7_AD01_BB5CB1191129
