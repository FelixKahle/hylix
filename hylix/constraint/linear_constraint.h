// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A linear constraint, `bounds.lower <= expression <= bounds.upper`: `LinearConstraint<E, kChain>`; whether a chain
/// of comparisons may go on from one, `Chain`; the concept of what is one, `Constraint`; and the writer of a
/// constraint's text with the names a reader gives, `write_constraint`.
///
/// The comparisons of `comparison.h` and the logic helpers of `logic.h` build one, and the model takes it as a row.
/// Only `number <= expression <= number` and `number >= expression >= number` chain: the first comparison of each
/// gives a constraint that is open on the side the second sets, and every other comparison gives a closed one, which
/// is compared with nothing.
/// The expression is held as a node holds an operand, and keeps its constant: the model moves it into the bounds
/// when it takes the row, so that `2 * x + 3 <= 10` becomes the row `2 x <= 7`.
///
/// The file uses `bounds.h`, `linear_expression.h`, `expression_text.h`, `lin_expr.h`, `number.h`, `printing.h` and
/// `attributes.h` of the library, and Abseil's printing. The comparisons, the logic helpers and the model use it.

#ifndef HYLIX_CONSTRAINT_LINEAR_CONSTRAINT_H_8E30A192_8280_4496_94C5_A3EBF5CDF862
#define HYLIX_CONSTRAINT_LINEAR_CONSTRAINT_H_8E30A192_8280_4496_94C5_A3EBF5CDF862

#include <concepts>
#include <format>
#include <ostream>
#include <string>
#include <type_traits>
#include <utility>

#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/constraint/bounds.h"
#include "hylix/expression/expression_text.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// Whether a chain of comparisons may go on from a constraint, and on which side: the typestate that lets
    /// `0 <= x <= 5` and `5 >= x >= 0` compile and nothing else chain.
    ///
    /// It prints as the enumerator's words: `closed`, `open above`, `open below`.
    enum class Chain
    {
        /// Compared with nothing: every constraint but the first step of a chain.
        kClosed,
        /// Made by `number <= expression`; its upper end is infinite, and `<=` with a number sets it.
        kOpenAbove,
        /// Made by `number >= expression`; its lower end is infinite, and `>=` with a number sets it.
        kOpenBelow,
    };

    /// Prints the state as the enumerator's words: `closed`, `open above`, `open below`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param chain The state to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const Chain chain)
    {
        switch (chain)
        {
        case Chain::kClosed:
            sink.Append("closed");
            return;
        case Chain::kOpenAbove:
            sink.Append("open above");
            return;
        case Chain::kOpenBelow:
            sink.Append("open below");
            return;
        }
        HYLIX_UNREACHABLE();
    }

    /// Writes the text `AbslStringify` writes, `closed`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param chain The state to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const Chain chain)
    {
        return stream << absl::StrCat(chain);
    }

    /// Writes the constraint that `expression` lies within `bounds` into `sink`, each variable by the name `names`
    /// gives it or by its id, in the form its bounds have: `x + 3 <= 10`, `x + 3 >= 0`, `1 <= x + 3 <= 4`,
    /// `x + 3 == 2`, or `x + 3 free` where neither end is finite. `O(terms)`.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @tparam E The type of the expression.
    /// @tparam Names The reader of names.
    /// @param sink The sink.
    /// @param expression The expression, its constant written with it and not moved into the bounds.
    /// @param bounds The bounds the expression lies within.
    /// @param names The reader of names.
    template<typename Sink, typename E, typename Names>
        requires(StringifySink<Sink> && LinearExpression<E> && NameReader<Names>)
    HYLIX_NOINLINE void write_constraint(Sink& sink, const E& expression, const Bounds bounds, const Names& names)
    {
        const bool has_lower = bounds.lower() != -kInfinity;
        const bool has_upper = bounds.upper() != kInfinity;
        if (has_lower && has_upper && !bounds.is_fixed())
        {
            stringify_number(sink, bounds.lower());
            sink.Append(" <= ");
        }
        write_expression(sink, expression, names);
        if (bounds.is_fixed())
        {
            sink.Append(" == ");
            stringify_number(sink, bounds.upper());
        }
        else if (has_upper)
        {
            sink.Append(" <= ");
            stringify_number(sink, bounds.upper());
        }
        else if (has_lower)
        {
            sink.Append(" >= ");
            stringify_number(sink, bounds.lower());
        }
        else
        {
            sink.Append(" free");
        }
    }

    /// The linear constraint `bounds.lower <= expression <= bounds.upper`: an expression and the interval its value
    /// is held within.
    ///
    /// The comparisons and the logic helpers build one, and `Model::add_constraint` takes it, whatever its chain
    /// state: `0 <= x` alone is a whole constraint. The expression keeps its constant. It has no `==`, and is no
    /// expression, so no operator of the expressions takes one. A closed constraint is compared with nothing; one
    /// open above is compared by `<=` with a number alone, and one open below by `>=` with a number alone, each giving
    /// a closed one. It is copyable where its expression is, and holds no pointer of its own: what it borrows, its
    /// expression borrows. Making, moving and copying one allocates only where its expression does: one that owns a
    /// `LinExpr` or a container is as dear to copy as that is. It prints through `write_constraint`, in the form its
    /// bounds have, whatever its chain state: `2 variable 0 + 3 <= 10`, `variable 0 >= 2`,
    /// `variable 0 == 4`, `0 <= variable 0 + variable 1 <= 10`, an empty one as `5 <= variable 0 <= 2`, and where
    /// both ends are infinite `variable 0 free`.
    ///
    /// @tparam E The type of the expression, as a node holds it.
    /// @tparam kChain Whether a chain of comparisons may go on from the constraint, and on which side.
    template<typename E, Chain kChain = Chain::kClosed>
        requires(LinearExpression<E>)
    class LinearConstraint
    {
    public:
        /// The type of the expression.
        using Expression = E;

        /// Whether a chain of comparisons may go on from the constraint, and on which side.
        static constexpr Chain kChainState = kChain;

        /// The constraint that `expression` lies within `bounds`.
        ///
        /// @param expression The expression, held as it is given.
        /// @param bounds The interval its value is held within.
        constexpr LinearConstraint(E expression, const Bounds bounds)
            : expression_(std::move(expression))
            , bounds_(bounds)
        {
        }

        /// The expression.
        ///
        /// @return The expression the constraint holds, with its constant.
        [[nodiscard]] constexpr const E& expression() const&
        {
            return expression_;
        }

        /// The expression, moved out of a constraint that is about to end.
        ///
        /// @return The expression the constraint holds, as an rvalue.
        [[nodiscard]] constexpr E&& expression() &&
        {
            return std::move(expression_);
        }

        /// The bounds.
        ///
        /// @return The interval the value of the expression is held within.
        [[nodiscard]] constexpr Bounds bounds() const
        {
            return bounds_;
        }

        /// Prints the constraint in the form its bounds have, its expression as an expression prints:
        /// `2 variable 0 + 3 <= 10`, `variable 0 >= 2`, `variable 0 == 4`, `0 <= variable 0 <= 10`, or
        /// `variable 0 free`: `write_constraint` with no names.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param constraint The constraint to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const LinearConstraint& constraint)
        {
            write_constraint(sink, constraint.expression_, constraint.bounds_, NoNames{});
        }

        /// Writes the text `AbslStringify` writes, `2 variable 0 + 3 <= 10`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param constraint The constraint to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const LinearConstraint& constraint)
        {
            return stream << absl::StrCat(constraint);
        }

    private:
        /// The expression, with its constant.
        E expression_;
        /// The interval the value of the expression is held within.
        Bounds bounds_;
    };

    /// A linear constraint of some expression, in any chain state: a `LinearConstraint<E, kChain>`, and not a
    /// reference to one.
    ///
    /// It bounds `Model::add_constraint` and the projections of `add_constraints`, which read every chain state alike.
    ///
    /// @tparam C The type asked about.
    template<typename C>
    concept Constraint =
        requires {
            typename C::Expression;
            { C::kChainState } -> std::same_as<const Chain&>;
        } && LinearExpression<typename C::Expression> &&
        std::same_as<C, LinearConstraint<typename C::Expression, C::kChainState>>;

    static_assert(Constraint<LinearConstraint<Variable>> && !LinearExpression<LinearConstraint<Variable>>);
    static_assert(Constraint<LinearConstraint<Variable, Chain::kOpenAbove>> &&
                  Constraint<LinearConstraint<Variable, Chain::kOpenBelow>>);
    static_assert(std::is_trivially_copyable_v<LinearConstraint<Variable>>);
} // namespace hylix

/// `std::format` prints a chain state as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Chain>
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

    /// Writes `closed`, `open above` or `open below` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param chain The state to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Chain chain, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(chain), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a constraint as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam E The type of the expression of the constraint.
/// @tparam kChain The chain state of the constraint.
template<typename E, hylix::Chain kChain>
    requires(hylix::LinearExpression<E>)
struct std::formatter<hylix::LinearConstraint<E, kChain>>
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

    /// Writes `2 variable 0 + 3 <= 10` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param constraint The constraint to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::LinearConstraint<E, kChain>& constraint,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(constraint), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<Chain, char> && std::formattable<LinearConstraint<Variable>, char>);
} // namespace hylix

#endif // HYLIX_CONSTRAINT_LINEAR_CONSTRAINT_H_8E30A192_8280_4496_94C5_A3EBF5CDF862
