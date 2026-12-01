// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What an expression appends, as a plain value that compares and prints: `terms_of(expression)`.
///
/// No expression of the library compares for a `bool`, since `==` between two expressions builds a constraint. A
/// test compares two expressions through what they append instead: `terms_of` appends an expression to an
/// `AppendedTerms`, which keeps every term in the order it arrived and adds up the constant, and two of those
/// compare with `==` and print where a test fails.
///
/// The file uses `linear_expression.h`, `term_sink.h`, `typed_index.h`, `printing.h` and `attributes.h` of the library,
/// and Abseil's printing. The tests of the expressions use it.

#ifndef HYLIX_TESTING_TERMS_OF_H_541F32DB_BE38_4376_8F7D_7580EA7C0678
#define HYLIX_TESTING_TERMS_OF_H_541F32DB_BE38_4376_8F7D_7580EA7C0678

#include <ostream>
#include <vector>

#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term_sink.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix::testing
{
    /// One term an expression appended: a variable and its coefficient. Plain data; it prints as `2 variable 3`.
    struct AppendedTerm
    {
        /// The variable of the term.
        VariableId variable;
        /// The coefficient of the term, as appended.
        double coefficient = 0.0;

        /// Two terms are equal where they have one variable and one coefficient, compared exactly.
        [[nodiscard]] friend bool operator==(const AppendedTerm&, const AppendedTerm&) = default;

        /// Prints the term as `2 variable 3`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param term The term to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const AppendedTerm& term)
        {
            stringify_number(sink, term.coefficient);
            absl::Format(&sink, " %v", term.variable);
        }
    };

    /// What an expression appended: every term, in the order it arrived, and the sum of the parts of the constant.
    ///
    /// Plain data, and a sink of terms itself. It prints as `[2 variable 0, -1 variable 1] + 3`, so that GoogleTest
    /// shows it where an expectation fails.
    struct AppendedTerms
    {
        /// The terms, in the order they were appended; a variable may stand in several.
        std::vector<AppendedTerm> terms;
        /// The sum of every part of the constant that was appended; 0 where none was.
        double constant = 0.0;

        /// Two lists are equal where they hold equal terms in one order and equal constants, compared exactly.
        [[nodiscard]] friend bool operator==(const AppendedTerms&, const AppendedTerms&) = default;

        /// Keeps one term after those already kept.
        ///
        /// @param variable The variable of the term.
        /// @param coefficient The coefficient of the term.
        void add_term(const VariableId variable, const double coefficient)
        {
            terms.push_back(AppendedTerm{
                .variable = variable,
                .coefficient = coefficient,
            });
        }

        /// Adds a part of the constant to the constant.
        ///
        /// @param value The part of the constant.
        void add_constant(const double value)
        {
            constant += value;
        }

        /// Prints the list as `[2 variable 0, -1 variable 1] + 3`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param appended The list to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const AppendedTerms& appended)
        {
            sink.Append("[");
            const char* separator = "";
            for (const AppendedTerm& term : appended.terms)
            {
                absl::Format(&sink, "%s%v", separator, term);
                separator = ", ";
            }
            sink.Append("] + ");
            stringify_number(sink, appended.constant);
        }

        /// Writes the text `AbslStringify` writes into `stream`, which is how GoogleTest prints a list.
        ///
        /// @param stream The stream the text is written into.
        /// @param appended The list to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const AppendedTerms& appended)
        {
            return stream << absl::StrCat(appended);
        }
    };

    /// What `expression` appends at the scale 1.
    ///
    /// @tparam E The type of the expression.
    /// @param expression The expression.
    /// @return Every term it appends, in order, and the sum of its constant.
    template<typename E>
        requires(LinearExpression<E>)
    [[nodiscard]] AppendedTerms terms_of(const E& expression)
    {
        AppendedTerms appended;
        expression.append_to(appended, 1.0);
        return appended;
    }
} // namespace hylix::testing

#endif // HYLIX_TESTING_TERMS_OF_H_541F32DB_BE38_4376_8F7D_7580EA7C0678
