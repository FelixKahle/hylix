// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The one writer of an expression's text: `write_expression`, which writes an expression into a sink as its terms
/// come, each variable by the name a reader gives it, `NameReader`, or as it prints where it has none; and the reader
/// of no names, `NoNames`.
///
/// An expression knows no model, so it prints its variables by their ids: `2 variable 0 - variable 1 + 5`. A model
/// knows names and hands its reader of them to the same writer: `2 x - variable 1 + 5`. The text is in the order the
/// expression appends its terms, nothing merged: a term with a coefficient of 1 is its variable alone, one of -1 a
/// sign and its variable, each after the first joined by its sign; the constant stands last where it is not zero, and
/// alone where there is no term.
///
/// The file uses `linear_expression.h`, `typed_index.h`, `printing.h` and `attributes.h` of the library, and Abseil's
/// printing. `LinExpr`, `LinearConstraint` and the model's `describe` use it.

#ifndef HYLIX_EXPRESSION_EXPRESSION_TEXT_H_1A301298_A5AB_42FC_8606_5B5045C0F385
#define HYLIX_EXPRESSION_EXPRESSION_TEXT_H_1A301298_A5AB_42FC_8606_5B5045C0F385

#include <cmath>
#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>

#include "absl/strings/str_format.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// What reads the name of a variable: invoked with its id, it gives the name, or nothing where it has none.
    ///
    /// @tparam F The type of the reader.
    template<typename F>
    concept NameReader = std::regular_invocable<const F&, VariableId> &&
        std::same_as<std::remove_cvref_t<std::invoke_result_t<const F&, VariableId>>, std::optional<std::string_view>>;

    /// The reader of no names: every variable is written as it prints, by its id. It holds nothing.
    struct NoNames
    {
        /// No name.
        ///
        /// @return Nothing, for every variable.
        [[nodiscard]] constexpr std::optional<std::string_view> operator()(const VariableId /*variable*/) const
        {
            return std::nullopt;
        }
    };

    /// A sink of terms that writes each into a sink of text as it comes, and the constant at the end: what
    /// `write_expression` appends an expression into. It writes through its pointers, so it is movable and not
    /// copyable.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @tparam Names The reader of the names of the variables.
    /// @invariant It points to the sink and the reader its maker was handed, never null, which outlive it; the sink is
    ///     written through nothing else while it is in use.
    template<typename Sink, typename Names>
        requires(StringifySink<Sink> && NameReader<Names>)
    class ExpressionText
    {
    public:
        /// The writer into `sink`, of the names `names` gives.
        ///
        /// @param sink The sink of the text.
        /// @param names The reader of names.
        ExpressionText(Sink& sink HYLIX_LIFETIME_BOUND, const Names& names HYLIX_LIFETIME_BOUND)
            : sink_(std::addressof(sink))
            , names_(std::addressof(names))
        {
        }

        /// Not copyable: it writes through its pointer.
        ExpressionText(const ExpressionText&) = delete;
        /// Not copyable: it writes through its pointer.
        ///
        /// @return This writer.
        ExpressionText& operator=(const ExpressionText&) = delete;
        /// Moves the pointers.
        ExpressionText(ExpressionText&&) noexcept = default;
        /// Moves the pointers.
        ///
        /// @return This writer.
        ExpressionText& operator=(ExpressionText&&) noexcept = default;
        /// Leaves the sink as it is.
        ~ExpressionText() = default;

        /// Writes the term `coefficient` times `variable`: after the first term joined by its sign, `-` where it is
        /// negative and `+` otherwise, a negative zero among those, and then of its size.
        ///
        /// @param variable The id of the variable.
        /// @param coefficient The coefficient, which may be any number.
        HYLIX_NOINLINE void add_term(const VariableId variable, const double coefficient)
        {
            if (has_terms_)
            {
                sink_->Append(coefficient < 0.0 ? " - " : " + ");
                write_term(variable, std::abs(coefficient));
            }
            else
            {
                write_term(variable, coefficient);
            }
            has_terms_ = true;
        }

        /// Adds a part of the constant, written at the end.
        ///
        /// @param value The part, which may be any number.
        void add_constant(const double value)
        {
            constant_ += value;
        }

        /// Writes the constant: alone where there was no term, and else joined by its sign where it is not zero.
        HYLIX_NOINLINE void finish()
        {
            if (!has_terms_)
            {
                stringify_number(*sink_, constant_);
                return;
            }
            if (constant_ != 0.0)
            {
                sink_->Append(constant_ < 0.0 ? " - " : " + ");
                stringify_number(*sink_, std::abs(constant_));
            }
        }

    private:
        /// Writes `coefficient` times `variable` as a term prints: the coefficient left out where it is 1, a lone
        /// sign where it is -1, and otherwise the coefficient, a space and the variable.
        ///
        /// @param variable The id of the variable.
        /// @param coefficient The coefficient.
        HYLIX_NOINLINE void write_term(const VariableId variable, const double coefficient)
        {
            if (coefficient == -1.0)
            {
                sink_->Append("-");
            }
            else if (coefficient != 1.0)
            {
                stringify_number(*sink_, coefficient);
                sink_->Append(" ");
            }
            if (const std::optional<std::string_view> name = std::invoke(*names_, variable))
            {
                sink_->Append(*name);
                return;
            }
            absl::Format(sink_, "%v", variable);
        }

        /// The sink of the text.
        Sink* sink_;
        /// The reader of names.
        const Names* names_;
        /// The sum of the parts of the constant received.
        double constant_ = 0.0;
        /// Whether a term was written.
        bool has_terms_ = false;
    };

    /// Writes `expression` into `sink`, each variable by the name `names` gives it or by its id. `O(terms)`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @tparam E The type of the expression.
    /// @tparam Names The reader of names.
    /// @param sink The sink.
    /// @param expression The expression.
    /// @param names The reader of names.
    template<typename Sink, typename E, typename Names>
        requires(StringifySink<Sink> && LinearExpression<E> && NameReader<Names>)
    HYLIX_NOINLINE void write_expression(Sink& sink, const E& expression, const Names& names)
    {
        ExpressionText<Sink, Names> text(sink, names);
        expression.append_to(text, 1.0);
        text.finish();
    }
} // namespace hylix

#endif // HYLIX_EXPRESSION_EXPRESSION_TEXT_H_1A301298_A5AB_42FC_8606_5B5045C0F385
