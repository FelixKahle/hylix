// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A coefficient and a variable: `Term`.
///
/// A term is the smallest piece of a linear expression with a coefficient of its own: `2 * x` is one, and so is
/// every element of a `LinExpr`. Its coefficient is finite, held by its one constructor, so whatever is made of
/// terms needs no second check.
///
/// The file uses `typed_index.h`, `number.h`, `printing.h`, `attributes.h`, `term_sink.h` and `linear_expression.h` of
/// the library, and Abseil's checks and printing. The operators, `LinExpr` and the model's rows use it.

#ifndef HYLIX_EXPRESSION_TERM_H_C4237D7D_AB55_4FBA_A211_5A7E38069FD2
#define HYLIX_EXPRESSION_TERM_H_C4237D7D_AB55_4FBA_A211_5A7E38069FD2

#include <concepts>
#include <format>
#include <ostream>
#include <string>
#include <type_traits>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term_sink.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// A coefficient and a variable, as a leaf of an expression: it appends its variable with its coefficient times
    /// the scale.
    ///
    /// `2 * x` and `x * 2` give one, and so does each element of a `LinExpr`. It has no default value, since none
    /// would mean "no term"; no `==` that answers `bool`; and does not hash. It prints as `2.5 variable 3`, the
    /// coefficient as `stringify_number` writes it, with every digit it needs; a coefficient of 1 is not written,
    /// `variable 3`, and one of -1 is a sign, `-variable 3`. Trivially copyable, 16 bytes.
    ///
    /// @invariant The coefficient is finite.
    class Term
    {
    public:
        /// The term of `coefficient` times `variable`.
        ///
        /// @param variable The id of the variable.
        /// @param coefficient The coefficient.
        /// @pre `coefficient` is finite.
        constexpr Term(const VariableId variable, const double coefficient)
            : variable_(variable)
            , coefficient_(coefficient)
        {
            DCHECK(is_finite(coefficient))
                << "called `Term::Term` with coefficient " << coefficient << " for " << variable;
        }

        /// The id of the variable.
        ///
        /// @return The id the term was made with.
        [[nodiscard]] constexpr VariableId variable() const
        {
            return variable_;
        }

        /// The coefficient.
        ///
        /// @return The coefficient the term was made with, which is finite.
        [[nodiscard]] constexpr double coefficient() const
        {
            return coefficient_;
        }

        /// Appends `scale` times the term to `sink`: its variable with the coefficient `scale * coefficient()`.
        ///
        /// @tparam Sink The sink the term is appended to.
        /// @param sink The sink the term is appended to.
        /// @param scale The factor the term is scaled by.
        template<typename Sink>
            requires(TermSink<Sink>)
        constexpr void append_to(Sink& sink, const double scale) const
        {
            sink.add_term(variable_, scale * coefficient_);
        }

        /// Prints the term as `2.5 variable 3`: its coefficient, with its sign, and its variable; a coefficient of 1
        /// is not written, `variable 3`, and one of -1 is a sign, `-variable 3`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param term The term to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Term term)
        {
            if (term.coefficient_ == 1.0)
            {
                absl::Format(&sink, "%v", term.variable_);
                return;
            }
            if (term.coefficient_ == -1.0)
            {
                absl::Format(&sink, "-%v", term.variable_);
                return;
            }

            stringify_number(sink, term.coefficient_);
            absl::Format(&sink, " %v", term.variable_);
        }

        /// Writes the text `AbslStringify` writes, `2.5 variable 3`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param term The term to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Term term)
        {
            return stream << absl::StrCat(term);
        }

    private:
        // The one place a lower header names a higher one: `LinExpr` appends a whole expression through the unchecked
        // constructor and then checks every coefficient it appended at once, with its own name in the message.
        friend class LinExpr;

        /// Marks the constructor that does not check its coefficient.
        struct Unchecked
        {
        };

        /// The term of `coefficient` times `variable`, unchecked: for `LinExpr`, which appends a whole expression and
        /// then checks every coefficient it appended at once, with its own name in the message.
        ///
        /// @param variable The id of the variable.
        /// @param coefficient The coefficient; the term holds its invariant only once `LinExpr` has checked it.
        constexpr Term(const VariableId variable, const double coefficient, [[maybe_unused]] const Unchecked unchecked)
            : variable_(variable)
            , coefficient_(coefficient)
        {
        }

        /// The id of the variable.
        VariableId variable_;
        /// The coefficient, which is finite.
        double coefficient_;
    };

    static_assert(LinearExpression<Term>);
    static_assert(std::is_trivially_copyable_v<Term> && sizeof(Term) == 16);
} // namespace hylix

/// `std::format` prints a term as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Term>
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

    /// Writes `2.5 variable 3` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param term The term to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Term term, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(term), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<Term, char>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_TERM_H_C4237D7D_AB55_4FBA_A211_5A7E38069FD2
